// QuickJS WebAssembly engine
//
// Copyright (c) 2026 Ben Noordhuis
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
// THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

#ifdef QJS_ENABLE_WASM

#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cutils.h"
#include "quickjs-wasm.h"

#define WASM_TYPE_UNKNOWN   0x00 // operand of unknown type in unreachable code

// Implementation limits from the JS API specification.
#define WASM_MAX_MODULE_SIZE    1073741824
#define WASM_MAX_TYPES          1000000
#define WASM_MAX_FUNCS          1000000
#define WASM_MAX_IMPORTS        100000
#define WASM_MAX_EXPORTS        100000
#define WASM_MAX_GLOBALS        1000000
#define WASM_MAX_DATA_SEGMENTS  100000
#define WASM_MAX_ELEM_SEGMENTS  10000000
#define WASM_MAX_FUNC_SIZE      7654321
#define WASM_MAX_LOCALS         50000
#define WASM_MAX_PARAMS         1000
#define WASM_MAX_RESULTS        1000
#define WASM_MAX_TABLES         100000

// Frame slots are 16-bit operands in the register bytecode.
#define WASM_MAX_SLOTS          65535
// Constants that get a frame slot. A slot saves an instruction per use
// and costs a copy per call.
#define WASM_MAX_CONSTS         32

typedef struct WasmFuncType {
    uint32_t types;         // offset in WasmModule.type_pool, params first
    uint16_t nparams;
    uint16_t nresults;
} WasmFuncType;

typedef struct WasmLimits {
    uint64_t max;           // UINT64_MAX when there is no maximum
    uint32_t min;
} WasmLimits;

typedef struct WasmGlobalType {
    uint8_t type;
    bool mut;
} WasmGlobalType;

typedef struct WasmTableType {
    WasmLimits limits;
    uint8_t type;
} WasmTableType;

typedef struct WasmConstExpr {
    uint64_t value;         // constant bits, or a global or function index
    uint8_t opcode;         // *.const, global.get, ref.null or ref.func
} WasmConstExpr;

// Names are offsets in WasmModule.buf.
typedef struct WasmImport {
    uint32_t module;
    uint32_t module_len;
    uint32_t name;
    uint32_t name_len;
    uint32_t index;         // in the function, table, memory or global space
    uint8_t kind;
} WasmImport;

typedef struct WasmExport {
    uint32_t name;
    uint32_t name_len;
    uint32_t index;
    uint8_t kind;
} WasmExport;

typedef struct WasmFunc {
    uint32_t code;          // offset of the body, starting with the locals
    uint32_t code_len;
    uint32_t max_height;    // operand stack
} WasmFunc;

typedef struct WasmCode WasmCode;

// Passive and declarative segments have no offset expression. Their
// opcode is one of these.
#define WASM_SEG_PASSIVE        0x00
#define WASM_SEG_DECLARATIVE    0x01

// Elements and data. Elements are function indices (LEB128), or
// constant expressions when |exprs| is set.
typedef struct WasmSegment {
    uint32_t offset;        // an i32 constant or a global index
    uint32_t pos;           // offset in WasmModule.buf
    uint32_t len;           // in elements or bytes
    uint32_t table;         // active element segments
    uint8_t opcode;         // of the offset expression, or WASM_SEG_*
    uint8_t type;           // element segments
    bool exprs;
} WasmSegment;

struct WasmModule {
    void *opaque;
    uint8_t *buf;
    uint32_t len;
    int ref_count;          // instances hold a reference
    uint8_t *type_pool;
    WasmFuncType *types;
    uint32_t ntypes;
    uint32_t nimports;
    WasmImport *imports;
    uint32_t *func_types;   // type index of every function, imports first
    uint32_t nfuncs;
    uint32_t nfunc_imports;
    WasmFunc *funcs;        // defined functions only
    WasmCode **codes;       // compiled on first call
    WasmGlobalType *globals; // every global, imports first
    uint32_t nglobals;
    uint32_t nglobal_imports;
    WasmConstExpr *global_inits;
    WasmExport *exports;
    uint32_t nexports;
    uint32_t nelems;
    WasmSegment *elems;
    WasmSegment *datas;
    uint32_t ndatas;
    uint32_t data_count;    // from the data count section
    WasmTableType *tables;  // imports first
    uint32_t ntables;
    uint32_t ntable_imports;
    WasmLimits memory;
    uint32_t start;
    bool has_start;
    bool has_data_count;
    bool has_memory;        // there is at most one memory
    bool memory_imported;
};

typedef struct WasmCtrl {
    const uint8_t *params;
    const uint8_t *results;
    uint32_t nparams;
    uint32_t nresults;
    uint32_t height;
    uint8_t opcode;
    bool unreachable;
} WasmCtrl;

typedef struct WasmParser {
    WasmModule *m;
    const uint8_t *p;
    const uint8_t *end;
    char (*errmsg)[WASM_ERRMSG_SIZE];
    // functions that ref.func may refer to, one bit each
    uint8_t *declared;
    int ret;
    uint32_t ncodes;
    // validator state, reused for every function
    uint8_t *vals;
    uint32_t nvals;
    uint32_t vals_size;
    WasmCtrl *ctrls;
    uint32_t nctrls;
    uint32_t ctrls_size;
    uint8_t *locals;
    uint32_t nlocals;
    uint32_t locals_size;
    uint32_t max_height;
} WasmParser;

// Indexed by type - WASM_TYPE_EXTERNREF, for block types.
static const uint8_t wasm_valtypes[] = {
    0x6F, // externref
    0x70, // funcref
    0x71, // unused
    0x72, // unused
    0x73, // unused
    0x74, // unused
    0x75, // unused
    0x76, // unused
    0x77, // unused
    0x78, // unused
    0x79, // unused
    0x7A, // unused
    0x7B, // v128, not supported
    0x7C, // f64
    0x7D, // f32
    0x7E, // i64
    0x7F, // i32
};

static bool wasm_is_valtype(uint8_t t)
{
    return (t >= WASM_TYPE_F64 && t <= WASM_TYPE_I32) || wasm_is_reftype(t);
}

static void wasm_free(void *opaque, void *ptr)
{
    wasm_realloc(opaque, ptr, 0);
}

// |msg| is for the errors that have no message of their own.
static int wasm_errmsg(char (*errmsg)[WASM_ERRMSG_SIZE], int ret,
                       const char *msg)
{
    switch (ret) {
    case WASM_ERR_OOM:
        msg = "out of memory";
        break;
    case WASM_ERR_EXHAUSTED:
        msg = "call stack exhausted";
        break;
    case WASM_ERR_HOST:
        msg = "host function failed";
        break;
    case WASM_ERR_INTERRUPTED:
        msg = "interrupted";
        break;
    }
    snprintf(*errmsg, sizeof(*errmsg), "%s", msg);
    return ret;
}

static void *wasm_mallocz(void *opaque, size_t size)
{
    void *ptr;

    ptr = wasm_realloc(opaque, NULL, size);
    if (ptr)
        memset(ptr, 0, size);
    return ptr;
}

static void JS_PRINTF_FORMAT_ATTR(2, 3)
wasm_error(WasmParser *s, JS_PRINTF_FORMAT const char *fmt, ...)
{
    va_list ap;
    int n;

    if (s->ret != WASM_OK)
        return;
    s->ret = WASM_ERR_COMPILE;
    n = snprintf(*s->errmsg, sizeof(*s->errmsg), "at offset %u: ",
                 (unsigned)(s->p - s->m->buf));
    if (n >= 0 && (size_t)n < sizeof(*s->errmsg)) {
        va_start(ap, fmt);
        vsnprintf(*s->errmsg + n, sizeof(*s->errmsg) - n, fmt, ap);
        va_end(ap);
    }
    // stops every loop that reads from the module
    s->p = s->end;
}

static void wasm_oom(WasmParser *s)
{
    if (s->ret != WASM_OK)
        return;
    s->ret = wasm_errmsg(s->errmsg, WASM_ERR_OOM, NULL);
    s->p = s->end;
}

static void *wasm_resize(WasmParser *s, void *ptr, size_t count, size_t size)
{
    void *new_ptr;

    if (count > SIZE_MAX / size) {
        wasm_oom(s);
        return NULL;
    }
    new_ptr = wasm_realloc(s->m->opaque, ptr, count * size);
    if (!new_ptr)
        wasm_oom(s);
    return new_ptr;
}

static void *wasm_alloc(WasmParser *s, size_t count, size_t size)
{
    void *ptr;

    if (count == 0)
        return NULL;
    ptr = wasm_resize(s, NULL, count, size);
    if (ptr)
        memset(ptr, 0, count * size);
    return ptr;
}

static bool wasm_grow(void *opaque, void **pbuf, uint32_t *psize,
                      uint32_t need, size_t elem_size)
{
    uint32_t size;
    void *buf;

    if (need <= *psize)
        return true;
    size = *psize + *psize / 2 + 16;
    if (size < need || size > UINT32_MAX / 2)
        size = need;
    if (size > SIZE_MAX / elem_size)
        return false;
    buf = wasm_realloc(opaque, *pbuf, size * elem_size);
    if (!buf)
        return false;
    *pbuf = buf;
    *psize = size;
    return true;
}

static bool wasm_reserve(WasmParser *s, void **pbuf, uint32_t *psize,
                         uint32_t need, size_t elem_size)
{
    if (wasm_grow(s->m->opaque, pbuf, psize, need, elem_size))
        return true;
    wasm_oom(s);
    return false;
}

static uint8_t wasm_read_u8(WasmParser *s)
{
    if (s->p >= s->end) {
        wasm_error(s, "unexpected end");
        return 0;
    }
    return *s->p++;
}

static uint32_t wasm_read_u32(WasmParser *s)
{
    uint32_t v;
    uint8_t b;
    int shift;

    v = 0;
    for (shift = 0; shift < 35; shift += 7) {
        b = wasm_read_u8(s);
        if (s->ret != WASM_OK)
            return 0;
        if (shift == 28) {
            if (b & 0x80) {
                wasm_error(s, "integer representation too long");
                return 0;
            }
            if (b & 0x70) {
                wasm_error(s, "integer too large");
                return 0;
            }
        }
        v |= (uint32_t)(b & 0x7F) << shift;
        if (!(b & 0x80))
            break;
    }
    return v;
}

static int64_t wasm_read_sleb(WasmParser *s, int bits)
{
    uint64_t v;
    uint8_t b, mask;
    int shift;

    v = 0;
    shift = 0;
    for (;;) {
        b = wasm_read_u8(s);
        if (s->ret != WASM_OK)
            return 0;
        if (shift + 7 >= bits) {
            // the sign bit and the unused bits above it must all be equal
            mask = (0x7F << (bits - shift - 1)) & 0x7F;
            if (b & 0x80) {
                wasm_error(s, "integer representation too long");
                return 0;
            }
            if ((b & mask) != 0 && (b & mask) != mask) {
                wasm_error(s, "integer too large");
                return 0;
            }
            v |= (uint64_t)b << shift;
            break;
        }
        v |= (uint64_t)(b & 0x7F) << shift;
        shift += 7;
        if (!(b & 0x80)) {
            if (b & 0x40)
                v |= ~(uint64_t)0 << shift;
            break;
        }
    }
    if (bits < 64)
        v = (uint64_t)((int64_t)(v << (64 - bits)) >> (64 - bits));
    return (int64_t)v;
}

static uint64_t wasm_read_fixed(WasmParser *s, int n)
{
    uint64_t v;
    int i;

    if (s->end - s->p < n) {
        wasm_error(s, "unexpected end");
        return 0;
    }
    v = 0;
    for (i = 0; i < n; i++)
        v |= (uint64_t)s->p[i] << (8 * i);
    s->p += n;
    return v;
}

// Every item takes at least one byte, which bounds the allocations
// that a small, malicious module can cause.
static uint32_t wasm_read_count(WasmParser *s, uint32_t limit, const char *what)
{
    uint32_t n;

    n = wasm_read_u32(s);
    if (s->ret != WASM_OK)
        return 0;
    if (n > limit) {
        wasm_error(s, "too many %s", what);
        return 0;
    }
    if (n > (size_t)(s->end - s->p)) {
        wasm_error(s, "unexpected end");
        return 0;
    }
    return n;
}

static bool wasm_is_utf8(const uint8_t *p, size_t len)
{
    static const uint32_t min[] = { 0, 0x80, 0x800, 0x10000 };
    const uint8_t *end;
    uint32_t c;
    int i, n;

    end = p + len;
    while (p < end) {
        c = *p++;
        if (c < 0x80)
            continue;
        if (c < 0xC0)
            return false;
        if (c < 0xE0) {
            n = 1;
            c &= 0x1F;
        } else if (c < 0xF0) {
            n = 2;
            c &= 0x0F;
        } else if (c < 0xF8) {
            n = 3;
            c &= 0x07;
        } else {
            return false;
        }
        if (end - p < n)
            return false;
        for (i = 0; i < n; i++) {
            if ((p[i] & 0xC0) != 0x80)
                return false;
            c = (c << 6) | (p[i] & 0x3F);
        }
        p += n;
        if (c < min[n] || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF))
            return false;
    }
    return true;
}

static void wasm_read_name(WasmParser *s, uint32_t *poff, uint32_t *plen)
{
    uint32_t len;

    *poff = 0;
    *plen = 0;
    len = wasm_read_u32(s);
    if (s->ret != WASM_OK)
        return;
    if (len > (size_t)(s->end - s->p)) {
        wasm_error(s, "unexpected end");
        return;
    }
    if (!wasm_is_utf8(s->p, len)) {
        wasm_error(s, "malformed UTF-8 encoding");
        return;
    }
    *poff = s->p - s->m->buf;
    *plen = len;
    s->p += len;
}

static uint8_t wasm_read_valtype(WasmParser *s)
{
    uint8_t t;

    t = wasm_read_u8(s);
    if (!wasm_is_valtype(t)) {
        wasm_error(s, "malformed value type");
        return WASM_TYPE_UNKNOWN;
    }
    return t;
}

static uint8_t wasm_read_reftype(WasmParser *s)
{
    uint8_t t;

    t = wasm_read_u8(s);
    if (!wasm_is_reftype(t)) {
        wasm_error(s, "malformed reference type");
        return WASM_TYPE_UNKNOWN;
    }
    return t;
}

static void wasm_declare(WasmParser *s, uint32_t idx)
{
    uint32_t n;

    if (!s->declared) {
        n = (s->m->nfuncs + 7) / 8;
        if (n == 0)
            return;
        s->declared = wasm_alloc(s, n, 1);
        if (!s->declared)
            return;
    }
    if (idx < s->m->nfuncs)
        s->declared[idx >> 3] |= 1 << (idx & 7);
}

static bool wasm_is_declared(WasmParser *s, uint32_t idx)
{
    return s->declared && (s->declared[idx >> 3] & (1 << (idx & 7)));
}

static uint32_t wasm_read_idx(WasmParser *s, uint32_t n, const char *what)
{
    uint32_t idx;

    idx = wasm_read_u32(s);
    if (s->ret == WASM_OK && idx >= n)
        wasm_error(s, "unknown %s %u", what, idx);
    return idx;
}

static const WasmTableType *wasm_read_table_idx(WasmParser *s)
{
    uint32_t idx;

    idx = wasm_read_idx(s, s->m->ntables, "table");
    if (s->ret != WASM_OK)
        return NULL;
    return &s->m->tables[idx];
}

static void wasm_read_limits(WasmParser *s, WasmLimits *lim, uint32_t limit,
                             const char *what)
{
    uint8_t flags;

    flags = wasm_read_u8(s);
    if (flags > 1) {
        wasm_error(s, "malformed limits flags");
        return;
    }
    lim->min = wasm_read_u32(s);
    lim->max = UINT64_MAX;
    if (flags)
        lim->max = wasm_read_u32(s);
    if (s->ret != WASM_OK)
        return;
    if (lim->min > limit || (flags && lim->max > limit)) {
        wasm_error(s, "%s size must be at most %u", what, limit);
        return;
    }
    if (lim->max < lim->min)
        wasm_error(s, "size minimum must not be greater than maximum");
}

static void wasm_read_table_type(WasmParser *s)
{
    WasmTableType *tt;
    WasmModule *m;

    m = s->m;
    if (m->ntables >= WASM_MAX_TABLES) {
        wasm_error(s, "too many tables");
        return;
    }
    tt = wasm_resize(s, m->tables, m->ntables + 1, sizeof(*m->tables));
    if (!tt)
        return;
    m->tables = tt;
    tt = &m->tables[m->ntables];
    tt->type = wasm_read_reftype(s);
    wasm_read_limits(s, &tt->limits, UINT32_MAX, "table");
    if (s->ret == WASM_OK && tt->limits.min > WASM_MAX_TABLE_SIZE)
        wasm_error(s, "table size must be at most %u", WASM_MAX_TABLE_SIZE);
    m->ntables++;
}

static void wasm_read_memory_type(WasmParser *s)
{
    WasmModule *m;

    m = s->m;
    if (m->has_memory) {
        wasm_error(s, "multiple memories");
        return;
    }
    wasm_read_limits(s, &m->memory, WASM_MAX_PAGES, "memory");
    m->has_memory = true;
}

static void wasm_read_global_type(WasmParser *s, WasmGlobalType *g)
{
    uint8_t mut;

    g->type = wasm_read_valtype(s);
    mut = wasm_read_u8(s);
    if (mut > 1)
        wasm_error(s, "malformed mutability");
    g->mut = mut;
}

static void wasm_read_const_expr(WasmParser *s, WasmConstExpr *e, uint8_t type)
{
    WasmModule *m;
    uint32_t idx;
    uint8_t t;

    m = s->m;
    e->opcode = wasm_read_u8(s);
    switch (e->opcode) {
    case 0x41: // i32.const
        e->value = (uint32_t)wasm_read_sleb(s, 32);
        t = WASM_TYPE_I32;
        break;
    case 0x42: // i64.const
        e->value = wasm_read_sleb(s, 64);
        t = WASM_TYPE_I64;
        break;
    case 0x43: // f32.const
        e->value = wasm_read_fixed(s, 4);
        t = WASM_TYPE_F32;
        break;
    case 0x44: // f64.const
        e->value = wasm_read_fixed(s, 8);
        t = WASM_TYPE_F64;
        break;
    case 0x23: // global.get
        // only imported, immutable globals
        idx = wasm_read_idx(s, m->nglobal_imports, "global");
        if (s->ret != WASM_OK)
            return;
        if (m->globals[idx].mut) {
            wasm_error(s, "constant expression required");
            return;
        }
        e->value = idx;
        t = m->globals[idx].type;
        break;
    case 0xD0: // ref.null
        t = wasm_read_reftype(s);
        break;
    case 0xD2: // ref.func
        idx = wasm_read_idx(s, m->nfuncs, "function");
        wasm_declare(s, idx);
        e->value = idx;
        t = WASM_TYPE_FUNCREF;
        break;
    default:
        wasm_error(s, "constant expression required");
        return;
    }
    if (wasm_read_u8(s) != 0x0B)
        wasm_error(s, "constant expression required");
    if (t != type)
        wasm_error(s, "type mismatch");
}

static void wasm_push_val(WasmParser *s, uint8_t type)
{
    if (wasm_reserve(s, (void **)&s->vals, &s->vals_size, s->nvals + 1, 1))
        s->vals[s->nvals++] = type;
    if (s->max_height < s->nvals)
        s->max_height = s->nvals;
}

static void wasm_push_vals(WasmParser *s, const uint8_t *types, uint32_t n)
{
    uint32_t i;

    for (i = 0; i < n; i++)
        wasm_push_val(s, types[i]);
}

static uint8_t wasm_pop_val(WasmParser *s)
{
    const WasmCtrl *c;

    c = &s->ctrls[s->nctrls - 1];
    if (s->nvals == c->height) {
        if (!c->unreachable)
            wasm_error(s, "type mismatch");
        return WASM_TYPE_UNKNOWN;
    }
    return s->vals[--s->nvals];
}

static uint8_t wasm_pop_expect(WasmParser *s, uint8_t expect)
{
    uint8_t t;

    t = wasm_pop_val(s);
    if (t != expect && t != WASM_TYPE_UNKNOWN && expect != WASM_TYPE_UNKNOWN)
        wasm_error(s, "type mismatch");
    return t;
}

static void wasm_pop_vals(WasmParser *s, const uint8_t *types, uint32_t n)
{
    while (n-- > 0)
        wasm_pop_expect(s, types[n]);
}

static void wasm_peek_vals(WasmParser *s, const uint8_t *types, uint32_t n)
{
    const WasmCtrl *c;
    uint32_t i, avail;
    uint8_t t;

    c = &s->ctrls[s->nctrls - 1];
    avail = s->nvals - c->height;
    for (i = 0; i < n; i++) {
        if (i >= avail) {
            if (!c->unreachable)
                wasm_error(s, "type mismatch");
            return;
        }
        t = s->vals[s->nvals - 1 - i];
        if (t != WASM_TYPE_UNKNOWN && t != types[n - 1 - i]) {
            wasm_error(s, "type mismatch");
            return;
        }
    }
}

static void wasm_push_ctrl(WasmParser *s, uint8_t opcode,
                           const uint8_t *params, uint32_t nparams,
                           const uint8_t *results, uint32_t nresults)
{
    WasmCtrl *c;

    if (!wasm_reserve(s, (void **)&s->ctrls, &s->ctrls_size, s->nctrls + 1,
                      sizeof(*s->ctrls))) {
        return;
    }
    c = &s->ctrls[s->nctrls++];
    c->opcode = opcode;
    c->params = params;
    c->nparams = nparams;
    c->results = results;
    c->nresults = nresults;
    c->height = s->nvals;
    c->unreachable = false;
    wasm_push_vals(s, params, nparams);
}

static void wasm_pop_ctrl(WasmParser *s, WasmCtrl *out)
{
    const WasmCtrl *c;

    c = &s->ctrls[s->nctrls - 1];
    wasm_pop_vals(s, c->results, c->nresults);
    if (s->nvals != c->height)
        wasm_error(s, "type mismatch");
    *out = *c;
    s->nctrls--;
}

static void wasm_set_unreachable(WasmParser *s)
{
    WasmCtrl *c;

    c = &s->ctrls[s->nctrls - 1];
    s->nvals = c->height;
    c->unreachable = true;
}

static const WasmCtrl *wasm_read_label(WasmParser *s, const uint8_t **ptypes,
                                       uint32_t *pn)
{
    const WasmCtrl *c;
    uint32_t idx;

    *ptypes = NULL;
    *pn = 0;
    idx = wasm_read_u32(s);
    if (s->ret != WASM_OK)
        return NULL;
    if (idx >= s->nctrls) {
        wasm_error(s, "unknown label %u", idx);
        return NULL;
    }
    c = &s->ctrls[s->nctrls - 1 - idx];
    if (c->opcode == 0x03) { // loop
        *ptypes = c->params;
        *pn = c->nparams;
    } else {
        *ptypes = c->results;
        *pn = c->nresults;
    }
    return c;
}

// A block type is 0x40 (empty), a value type, or a type index encoded
// as a positive 33-bit signed integer.
static void wasm_read_block_type(WasmParser *s, WasmCtrl *c)
{
    const WasmFuncType *ft;
    WasmModule *m;
    int64_t idx;
    uint8_t b;

    m = s->m;
    c->params = NULL;
    c->nparams = 0;
    c->results = NULL;
    c->nresults = 0;
    if (s->p < s->end) {
        b = *s->p;
        if (b == 0x40) {
            s->p++;
            return;
        }
        if (wasm_is_valtype(b)) {
            s->p++;
            c->results = &wasm_valtypes[b - WASM_TYPE_EXTERNREF];
            c->nresults = 1;
            return;
        }
    }
    idx = wasm_read_sleb(s, 33);
    if (s->ret != WASM_OK)
        return;
    if (idx < 0) {
        wasm_error(s, "malformed block type");
        return;
    }
    if (idx >= m->ntypes) {
        wasm_error(s, "unknown type %u", (uint32_t)idx);
        return;
    }
    ft = &m->types[idx];
    c->params = &m->type_pool[ft->types];
    c->nparams = ft->nparams;
    c->results = c->params + ft->nparams;
    c->nresults = ft->nresults;
}

static void wasm_read_memarg(WasmParser *s, uint32_t max_align)
{
    uint32_t align;

    align = wasm_read_u32(s);
    wasm_read_u32(s); // offset
    if (s->ret != WASM_OK)
        return;
    if (!s->m->has_memory) {
        wasm_error(s, "unknown memory");
    } else if (align > max_align) {
        wasm_error(s, "alignment must not be larger than natural");
    }
}

static void wasm_read_zero_byte(WasmParser *s)
{
    if (wasm_read_u8(s) != 0)
        wasm_error(s, "zero byte expected");
}

static void wasm_read_memory_idx(WasmParser *s)
{
    wasm_read_zero_byte(s);
    if (s->ret == WASM_OK && !s->m->has_memory)
        wasm_error(s, "unknown memory 0");
}

// Loads and stores, 0x28 to 0x3E.
static const struct {
    uint8_t type;
    uint8_t max_align;
} wasm_memory_ops[] = {
    { WASM_TYPE_I32, 2 }, { WASM_TYPE_I64, 3 },
    { WASM_TYPE_F32, 2 }, { WASM_TYPE_F64, 3 },
    { WASM_TYPE_I32, 0 }, { WASM_TYPE_I32, 0 },
    { WASM_TYPE_I32, 1 }, { WASM_TYPE_I32, 1 },
    { WASM_TYPE_I64, 0 }, { WASM_TYPE_I64, 0 },
    { WASM_TYPE_I64, 1 }, { WASM_TYPE_I64, 1 },
    { WASM_TYPE_I64, 2 }, { WASM_TYPE_I64, 2 },
    { WASM_TYPE_I32, 2 }, { WASM_TYPE_I64, 3 },
    { WASM_TYPE_F32, 2 }, { WASM_TYPE_F64, 3 },
    { WASM_TYPE_I32, 0 }, { WASM_TYPE_I32, 1 },
    { WASM_TYPE_I64, 0 }, { WASM_TYPE_I64, 1 },
    { WASM_TYPE_I64, 2 },
};

// Numeric instructions, 0x45 to 0xC4. |b| is zero for unary operators.
static const struct {
    uint8_t first;
    uint8_t last;
    uint8_t a;
    uint8_t b;
    uint8_t r;
} wasm_numeric_ops[] = {
    { 0x45, 0x45, WASM_TYPE_I32, 0,             WASM_TYPE_I32 },
    { 0x46, 0x4F, WASM_TYPE_I32, WASM_TYPE_I32, WASM_TYPE_I32 },
    { 0x50, 0x50, WASM_TYPE_I64, 0,             WASM_TYPE_I32 },
    { 0x51, 0x5A, WASM_TYPE_I64, WASM_TYPE_I64, WASM_TYPE_I32 },
    { 0x5B, 0x60, WASM_TYPE_F32, WASM_TYPE_F32, WASM_TYPE_I32 },
    { 0x61, 0x66, WASM_TYPE_F64, WASM_TYPE_F64, WASM_TYPE_I32 },
    { 0x67, 0x69, WASM_TYPE_I32, 0,             WASM_TYPE_I32 },
    { 0x6A, 0x78, WASM_TYPE_I32, WASM_TYPE_I32, WASM_TYPE_I32 },
    { 0x79, 0x7B, WASM_TYPE_I64, 0,             WASM_TYPE_I64 },
    { 0x7C, 0x8A, WASM_TYPE_I64, WASM_TYPE_I64, WASM_TYPE_I64 },
    { 0x8B, 0x91, WASM_TYPE_F32, 0,             WASM_TYPE_F32 },
    { 0x92, 0x98, WASM_TYPE_F32, WASM_TYPE_F32, WASM_TYPE_F32 },
    { 0x99, 0x9F, WASM_TYPE_F64, 0,             WASM_TYPE_F64 },
    { 0xA0, 0xA6, WASM_TYPE_F64, WASM_TYPE_F64, WASM_TYPE_F64 },
    { 0xA7, 0xA7, WASM_TYPE_I64, 0,             WASM_TYPE_I32 },
    { 0xA8, 0xA9, WASM_TYPE_F32, 0,             WASM_TYPE_I32 },
    { 0xAA, 0xAB, WASM_TYPE_F64, 0,             WASM_TYPE_I32 },
    { 0xAC, 0xAD, WASM_TYPE_I32, 0,             WASM_TYPE_I64 },
    { 0xAE, 0xAF, WASM_TYPE_F32, 0,             WASM_TYPE_I64 },
    { 0xB0, 0xB1, WASM_TYPE_F64, 0,             WASM_TYPE_I64 },
    { 0xB2, 0xB3, WASM_TYPE_I32, 0,             WASM_TYPE_F32 },
    { 0xB4, 0xB5, WASM_TYPE_I64, 0,             WASM_TYPE_F32 },
    { 0xB6, 0xB6, WASM_TYPE_F64, 0,             WASM_TYPE_F32 },
    { 0xB7, 0xB8, WASM_TYPE_I32, 0,             WASM_TYPE_F64 },
    { 0xB9, 0xBA, WASM_TYPE_I64, 0,             WASM_TYPE_F64 },
    { 0xBB, 0xBB, WASM_TYPE_F32, 0,             WASM_TYPE_F64 },
    { 0xBC, 0xBC, WASM_TYPE_F32, 0,             WASM_TYPE_I32 },
    { 0xBD, 0xBD, WASM_TYPE_F64, 0,             WASM_TYPE_I64 },
    { 0xBE, 0xBE, WASM_TYPE_I32, 0,             WASM_TYPE_F32 },
    { 0xBF, 0xBF, WASM_TYPE_I64, 0,             WASM_TYPE_F64 },
    { 0xC0, 0xC1, WASM_TYPE_I32, 0,             WASM_TYPE_I32 }, // sign-ext
    { 0xC2, 0xC4, WASM_TYPE_I64, 0,             WASM_TYPE_I64 }, // sign-ext
};

// Saturating float-to-int conversions, 0xFC 0x00 to 0xFC 0x07.
static const uint8_t wasm_sat_ops[][2] = {
    { WASM_TYPE_F32, WASM_TYPE_I32 }, { WASM_TYPE_F32, WASM_TYPE_I32 },
    { WASM_TYPE_F64, WASM_TYPE_I32 }, { WASM_TYPE_F64, WASM_TYPE_I32 },
    { WASM_TYPE_F32, WASM_TYPE_I64 }, { WASM_TYPE_F32, WASM_TYPE_I64 },
    { WASM_TYPE_F64, WASM_TYPE_I64 }, { WASM_TYPE_F64, WASM_TYPE_I64 },
};

static void wasm_read_locals(WasmParser *s, const WasmFuncType *ft)
{
    WasmModule *m;
    uint32_t i, n, count;
    uint64_t total;
    uint8_t t;

    m = s->m;
    total = ft->nparams;
    s->nlocals = 0;
    if (!wasm_reserve(s, (void **)&s->locals, &s->locals_size, total, 1))
        return;
    if (ft->nparams)
        memcpy(s->locals, &m->type_pool[ft->types], ft->nparams);
    s->nlocals = ft->nparams;
    n = wasm_read_count(s, UINT32_MAX, "locals");
    for (i = 0; i < n && s->ret == WASM_OK; i++) {
        count = wasm_read_u32(s);
        t = wasm_read_valtype(s);
        if (s->ret != WASM_OK)
            return;
        total += count;
        if (total > WASM_MAX_LOCALS) {
            wasm_error(s, "too many locals");
            return;
        }
        if (!wasm_reserve(s, (void **)&s->locals, &s->locals_size, total, 1))
            return;
        if (count)
            memset(&s->locals[s->nlocals], t, count);
        s->nlocals += count;
    }
}

// memory.init to table.fill, 0xFC 0x08 to 0xFC 0x11.
static void wasm_validate_fc(WasmParser *s, uint32_t op)
{
    const WasmTableType *dst, *src;
    WasmModule *m;
    uint32_t idx;

    m = s->m;
    switch (op) {
    case 8: // memory.init
    case 9: // data.drop
        idx = wasm_read_u32(s);
        if (op == 8)
            wasm_read_memory_idx(s);
        if (s->ret != WASM_OK)
            return;
        if (!m->has_data_count) {
            wasm_error(s, "data count section required");
            return;
        }
        if (idx >= m->data_count) {
            wasm_error(s, "unknown data segment %u", idx);
            return;
        }
        break;
    case 10: // memory.copy
        wasm_read_zero_byte(s);
        // fall through
    case 11: // memory.fill
        wasm_read_memory_idx(s);
        break;
    case 12: // table.init
    case 13: // elem.drop
        idx = wasm_read_u32(s);
        dst = NULL;
        if (op == 12)
            dst = wasm_read_table_idx(s);
        if (s->ret != WASM_OK)
            return;
        if (idx >= m->nelems) {
            wasm_error(s, "unknown elem segment %u", idx);
            return;
        }
        if (dst && m->elems[idx].type != dst->type)
            wasm_error(s, "type mismatch");
        break;
    case 14: // table.copy
        dst = wasm_read_table_idx(s);
        src = wasm_read_table_idx(s);
        if (dst && src && dst->type != src->type)
            wasm_error(s, "type mismatch");
        break;
    default: // table.grow, table.size, table.fill
        dst = wasm_read_table_idx(s);
        if (!dst)
            return;
        if (op != 16) {
            wasm_pop_expect(s, WASM_TYPE_I32);
            wasm_pop_expect(s, dst->type);
        }
        if (op == 17) {
            wasm_pop_expect(s, WASM_TYPE_I32);
        } else {
            wasm_push_val(s, WASM_TYPE_I32);
        }
        return;
    }
    if (op != 9 && op != 13) {
        wasm_pop_expect(s, WASM_TYPE_I32);
        wasm_pop_expect(s, WASM_TYPE_I32);
        wasm_pop_expect(s, WASM_TYPE_I32);
    }
}

static const uint8_t *wasm_skip_immediates(uint8_t op, const uint8_t *p);

static void wasm_validate_func(WasmParser *s, uint32_t func_idx)
{
    const WasmTableType *tt;
    const WasmFuncType *ft;
    const uint8_t *ftypes, *types;
    const WasmCtrl *target;
    const uint8_t *start;
    WasmModule *m;
    WasmCtrl c;
    uint32_t i, n, idx, arity;
    uint8_t op, t, t2;

    m = s->m;
    ft = &m->types[m->func_types[func_idx]];
    ftypes = &m->type_pool[ft->types];
    wasm_read_locals(s, ft);
    s->nvals = 0;
    s->nctrls = 0;
    s->max_height = 0;
    // the function body is an implicit block
    wasm_push_ctrl(s, 0x02, NULL, 0, ftypes + ft->nparams, ft->nresults);
    while (s->ret == WASM_OK && s->nctrls > 0) {
        op = wasm_read_u8(s);
        if (s->ret != WASM_OK)
            break;
        start = s->p;
        switch (op) {
        case 0x00: // unreachable
            wasm_set_unreachable(s);
            break;
        case 0x01: // nop
            break;
        case 0x02: // block
        case 0x03: // loop
        case 0x04: // if
            wasm_read_block_type(s, &c);
            if (op == 0x04)
                wasm_pop_expect(s, WASM_TYPE_I32);
            wasm_pop_vals(s, c.params, c.nparams);
            wasm_push_ctrl(s, op, c.params, c.nparams, c.results, c.nresults);
            break;
        case 0x05: // else
            if (s->ctrls[s->nctrls - 1].opcode != 0x04) {
                wasm_error(s, "else without if");
                break;
            }
            wasm_pop_ctrl(s, &c);
            wasm_push_ctrl(s, op, c.params, c.nparams, c.results, c.nresults);
            break;
        case 0x0B: // end
            wasm_pop_ctrl(s, &c);
            if (c.opcode == 0x04) {
                // if without else: the implicit else passes the params through
                if (c.nparams != c.nresults ||
                    (c.nparams && memcmp(c.params, c.results, c.nparams))) {
                    wasm_error(s, "type mismatch");
                }
            }
            wasm_push_vals(s, c.results, c.nresults);
            break;
        case 0x0C: // br
            wasm_read_label(s, &types, &n);
            wasm_pop_vals(s, types, n);
            wasm_set_unreachable(s);
            break;
        case 0x0D: // br_if
            wasm_read_label(s, &types, &n);
            wasm_pop_expect(s, WASM_TYPE_I32);
            wasm_pop_vals(s, types, n);
            wasm_push_vals(s, types, n);
            break;
        case 0x0E: // br_table
            n = wasm_read_count(s, UINT32_MAX, "br_table targets");
            wasm_pop_expect(s, WASM_TYPE_I32);
            arity = 0;
            for (i = 0; i <= n && s->ret == WASM_OK; i++) {
                // the last label is the default
                target = wasm_read_label(s, &types, &idx);
                if (!target)
                    break;
                if (i == 0) {
                    arity = idx;
                } else if (idx != arity) {
                    wasm_error(s, "type mismatch");
                }
                wasm_peek_vals(s, types, idx);
            }
            wasm_set_unreachable(s);
            break;
        case 0x0F: // return
            wasm_pop_vals(s, ftypes + ft->nparams, ft->nresults);
            wasm_set_unreachable(s);
            break;
        case 0x10: // call
            idx = wasm_read_idx(s, m->nfuncs, "function");
            if (s->ret != WASM_OK)
                break;
            idx = m->func_types[idx];
            goto call;
        case 0x11: // call_indirect
            idx = wasm_read_idx(s, m->ntypes, "type");
            tt = wasm_read_table_idx(s);
            if (s->ret != WASM_OK)
                break;
            if (tt->type != WASM_TYPE_FUNCREF) {
                wasm_error(s, "type mismatch");
                break;
            }
            wasm_pop_expect(s, WASM_TYPE_I32);
        call:
            types = &m->type_pool[m->types[idx].types];
            wasm_pop_vals(s, types, m->types[idx].nparams);
            wasm_push_vals(s, types + m->types[idx].nparams,
                           m->types[idx].nresults);
            break;
        case 0x1A: // drop
            wasm_pop_val(s);
            break;
        case 0x1B: // select
            wasm_pop_expect(s, WASM_TYPE_I32);
            t = wasm_pop_val(s);
            t2 = wasm_pop_val(s);
            // untyped select only takes numeric operands
            if (wasm_is_reftype(t) || wasm_is_reftype(t2) ||
                (t != t2 && t != WASM_TYPE_UNKNOWN &&
                 t2 != WASM_TYPE_UNKNOWN)) {
                wasm_error(s, "type mismatch");
            }
            wasm_push_val(s, t == WASM_TYPE_UNKNOWN ? t2 : t);
            break;
        case 0x1C: // select t
            if (wasm_read_u32(s) != 1) {
                if (s->ret == WASM_OK)
                    wasm_error(s, "invalid result arity");
                break;
            }
            t = wasm_read_valtype(s);
            wasm_pop_expect(s, WASM_TYPE_I32);
            wasm_pop_expect(s, t);
            wasm_pop_expect(s, t);
            wasm_push_val(s, t);
            break;
        case 0x25: // table.get
        case 0x26: // table.set
            tt = wasm_read_table_idx(s);
            if (!tt)
                break;
            if (op == 0x26)
                wasm_pop_expect(s, tt->type);
            wasm_pop_expect(s, WASM_TYPE_I32);
            if (op == 0x25)
                wasm_push_val(s, tt->type);
            break;
        case 0xD0: // ref.null
            wasm_push_val(s, wasm_read_reftype(s));
            break;
        case 0xD1: // ref.is_null
            t = wasm_pop_val(s);
            if (t != WASM_TYPE_UNKNOWN && !wasm_is_reftype(t))
                wasm_error(s, "type mismatch");
            wasm_push_val(s, WASM_TYPE_I32);
            break;
        case 0xD2: // ref.func
            idx = wasm_read_idx(s, m->nfuncs, "function");
            if (s->ret != WASM_OK)
                break;
            if (!wasm_is_declared(s, idx)) {
                wasm_error(s, "undeclared function reference");
                break;
            }
            wasm_push_val(s, WASM_TYPE_FUNCREF);
            break;
        case 0x20: // local.get
        case 0x21: // local.set
        case 0x22: // local.tee
            idx = wasm_read_u32(s);
            if (s->ret != WASM_OK)
                break;
            if (idx >= s->nlocals) {
                wasm_error(s, "unknown local %u", idx);
                break;
            }
            t = s->locals[idx];
            if (op != 0x20)
                wasm_pop_expect(s, t);
            if (op != 0x21)
                wasm_push_val(s, t);
            break;
        case 0x23: // global.get
        case 0x24: // global.set
            idx = wasm_read_idx(s, m->nglobals, "global");
            if (s->ret != WASM_OK)
                break;
            t = m->globals[idx].type;
            if (op == 0x23) {
                wasm_push_val(s, t);
            } else if (!m->globals[idx].mut) {
                wasm_error(s, "global is immutable");
            } else {
                wasm_pop_expect(s, t);
            }
            break;
        case 0x3F: // memory.size
        case 0x40: // memory.grow
            wasm_read_memory_idx(s);
            if (s->ret != WASM_OK)
                break;
            if (op == 0x40)
                wasm_pop_expect(s, WASM_TYPE_I32);
            wasm_push_val(s, WASM_TYPE_I32);
            break;
        case 0x41: // i32.const
            wasm_read_sleb(s, 32);
            wasm_push_val(s, WASM_TYPE_I32);
            break;
        case 0x42: // i64.const
            wasm_read_sleb(s, 64);
            wasm_push_val(s, WASM_TYPE_I64);
            break;
        case 0x43: // f32.const
            wasm_read_fixed(s, 4);
            wasm_push_val(s, WASM_TYPE_F32);
            break;
        case 0x44: // f64.const
            wasm_read_fixed(s, 8);
            wasm_push_val(s, WASM_TYPE_F64);
            break;
        case 0xFC: // prefix: trunc_sat, memory.init to table.fill
            idx = wasm_read_u32(s);
            if (s->ret != WASM_OK)
                break;
            if (idx <= 7) {
                wasm_pop_expect(s, wasm_sat_ops[idx][0]);
                wasm_push_val(s, wasm_sat_ops[idx][1]);
                break;
            }
            if (idx > 17) {
                wasm_error(s, "illegal opcode 0xFC 0x%02X", idx);
                break;
            }
            wasm_validate_fc(s, idx);
            break;
        default:
            if (op >= 0x28 && op <= 0x35) { // loads
                wasm_read_memarg(s, wasm_memory_ops[op - 0x28].max_align);
                wasm_pop_expect(s, WASM_TYPE_I32);
                wasm_push_val(s, wasm_memory_ops[op - 0x28].type);
            } else if (op >= 0x36 && op <= 0x3E) { // stores
                wasm_read_memarg(s, wasm_memory_ops[op - 0x28].max_align);
                wasm_pop_expect(s, wasm_memory_ops[op - 0x28].type);
                wasm_pop_expect(s, WASM_TYPE_I32);
            } else if (op >= 0x45 && op <= 0xC4) {
                for (i = 0; op > wasm_numeric_ops[i].last; i++)
                    continue;
                if (wasm_numeric_ops[i].b)
                    wasm_pop_expect(s, wasm_numeric_ops[i].b);
                wasm_pop_expect(s, wasm_numeric_ops[i].a);
                wasm_push_val(s, wasm_numeric_ops[i].r);
            } else {
                wasm_error(s, "illegal opcode 0x%02X", op);
            }
            break;
        }
        // the translator steps over instructions with wasm_imms
        assert(WASM_OK != s->ret || s->p == wasm_skip_immediates(op, start));
    }
    if (s->ret == WASM_OK && s->p != s->end)
        wasm_error(s, "operators remaining after end of function");
    if (s->ret == WASM_OK &&
        s->nlocals + s->max_height > WASM_MAX_SLOTS - WASM_MAX_CONSTS) {
        wasm_error(s, "too many locals and operands");
    }
    m->funcs[func_idx - m->nfunc_imports].max_height = s->max_height;
}

static void wasm_parse_type_section(WasmParser *s)
{
    WasmFuncType *ft;
    WasmModule *m;
    uint32_t i, j, n, len;

    m = s->m;
    n = wasm_read_count(s, WASM_MAX_TYPES, "types");
    m->types = wasm_alloc(s, n, sizeof(*m->types));
    // every value type takes one byte of the section
    m->type_pool = wasm_alloc(s, s->end - s->p, 1);
    m->ntypes = n;
    len = 0;
    for (i = 0; i < n && s->ret == WASM_OK; i++) {
        ft = &m->types[i];
        if (wasm_read_u8(s) != 0x60) {
            wasm_error(s, "malformed function type");
            break;
        }
        ft->types = len;
        ft->nparams = wasm_read_count(s, WASM_MAX_PARAMS, "parameters");
        for (j = 0; j < ft->nparams && s->ret == WASM_OK; j++)
            m->type_pool[len++] = wasm_read_valtype(s);
        ft->nresults = wasm_read_count(s, WASM_MAX_RESULTS, "results");
        for (j = 0; j < ft->nresults && s->ret == WASM_OK; j++)
            m->type_pool[len++] = wasm_read_valtype(s);
    }
}

static void wasm_parse_import_section(WasmParser *s)
{
    WasmImport *imp;
    WasmModule *m;
    uint32_t i, n, idx;

    m = s->m;
    n = wasm_read_count(s, WASM_MAX_IMPORTS, "imports");
    m->imports = wasm_alloc(s, n, sizeof(*m->imports));
    m->func_types = wasm_alloc(s, n, sizeof(*m->func_types));
    m->globals = wasm_alloc(s, n, sizeof(*m->globals));
    m->nimports = n;
    for (i = 0; i < n && s->ret == WASM_OK; i++) {
        imp = &m->imports[i];
        wasm_read_name(s, &imp->module, &imp->module_len);
        wasm_read_name(s, &imp->name, &imp->name_len);
        imp->kind = wasm_read_u8(s);
        if (s->ret != WASM_OK)
            break;
        switch (imp->kind) {
        case WASM_EXTERN_FUNC:
            idx = wasm_read_idx(s, m->ntypes, "type");
            if (s->ret != WASM_OK)
                break;
            imp->index = m->nfunc_imports++;
            m->func_types[imp->index] = idx;
            break;
        case WASM_EXTERN_TABLE:
            imp->index = m->ntables;
            wasm_read_table_type(s);
            m->ntable_imports = m->ntables;
            break;
        case WASM_EXTERN_MEMORY:
            wasm_read_memory_type(s);
            m->memory_imported = true;
            break;
        case WASM_EXTERN_GLOBAL:
            imp->index = m->nglobal_imports++;
            wasm_read_global_type(s, &m->globals[imp->index]);
            break;
        default:
            wasm_error(s, "malformed import kind");
            break;
        }
    }
    m->nfuncs = m->nfunc_imports;
    m->nglobals = m->nglobal_imports;
}

static void wasm_parse_function_section(WasmParser *s)
{
    uint32_t i, n, *func_types;
    WasmModule *m;

    m = s->m;
    n = wasm_read_count(s, WASM_MAX_FUNCS - m->nfunc_imports, "functions");
    if (n == 0)
        return;
    func_types = wasm_resize(s, m->func_types, m->nfunc_imports + n,
                             sizeof(*m->func_types));
    if (!func_types)
        return;
    m->func_types = func_types;
    m->funcs = wasm_alloc(s, n, sizeof(*m->funcs));
    if (!m->funcs)
        return;
    for (i = 0; i < n && s->ret == WASM_OK; i++)
        m->func_types[m->nfuncs++] = wasm_read_idx(s, m->ntypes, "type");
}

static void wasm_parse_table_section(WasmParser *s)
{
    uint32_t i, n;

    n = wasm_read_count(s, UINT32_MAX, "tables");
    for (i = 0; i < n && s->ret == WASM_OK; i++)
        wasm_read_table_type(s);
}

static void wasm_parse_memory_section(WasmParser *s)
{
    uint32_t i, n;

    n = wasm_read_count(s, UINT32_MAX, "memories");
    for (i = 0; i < n && s->ret == WASM_OK; i++)
        wasm_read_memory_type(s);
}

static void wasm_parse_global_section(WasmParser *s)
{
    WasmGlobalType *globals, *g;
    WasmModule *m;
    uint32_t i, n;

    m = s->m;
    n = wasm_read_count(s, WASM_MAX_GLOBALS - m->nglobal_imports, "globals");
    if (n == 0)
        return;
    globals = wasm_resize(s, m->globals, m->nglobal_imports + n,
                          sizeof(*m->globals));
    if (!globals)
        return;
    m->globals = globals;
    m->global_inits = wasm_alloc(s, n, sizeof(*m->global_inits));
    if (!m->global_inits)
        return;
    for (i = 0; i < n && s->ret == WASM_OK; i++) {
        g = &m->globals[m->nglobals++];
        wasm_read_global_type(s, g);
        wasm_read_const_expr(s, &m->global_inits[i], g->type);
    }
}

typedef struct WasmName {
    const uint8_t *p;
    uint32_t len;
} WasmName;

static int wasm_cmp_names(const void *a, const void *b, void *opaque)
{
    const WasmName *x, *y;
    int r;

    x = a;
    y = b;
    r = memcmp(x->p, y->p, x->len < y->len ? x->len : y->len);
    if (r)
        return r;
    return (x->len > y->len) - (x->len < y->len);
}

static void wasm_check_export_names(WasmParser *s)
{
    WasmModule *m;
    WasmName *names;
    uint32_t i;

    m = s->m;
    if (m->nexports < 2)
        return;
    names = wasm_alloc(s, m->nexports, sizeof(*names));
    if (!names)
        return;
    for (i = 0; i < m->nexports; i++) {
        names[i].p = &m->buf[m->exports[i].name];
        names[i].len = m->exports[i].name_len;
    }
    rqsort(names, m->nexports, sizeof(*names), wasm_cmp_names, NULL);
    for (i = 1; i < m->nexports; i++) {
        if (!wasm_cmp_names(&names[i - 1], &names[i], NULL)) {
            wasm_error(s, "duplicate export name");
            break;
        }
    }
    wasm_free(m->opaque, names);
}

static void wasm_parse_export_section(WasmParser *s)
{
    WasmExport *exp;
    WasmModule *m;
    uint32_t i, n;

    m = s->m;
    n = wasm_read_count(s, WASM_MAX_EXPORTS, "exports");
    m->exports = wasm_alloc(s, n, sizeof(*m->exports));
    m->nexports = n;
    for (i = 0; i < n && s->ret == WASM_OK; i++) {
        exp = &m->exports[i];
        wasm_read_name(s, &exp->name, &exp->name_len);
        exp->kind = wasm_read_u8(s);
        exp->index = wasm_read_u32(s);
        if (s->ret != WASM_OK)
            break;
        switch (exp->kind) {
        case WASM_EXTERN_FUNC:
            if (exp->index >= m->nfuncs)
                wasm_error(s, "unknown function %u", exp->index);
            wasm_declare(s, exp->index);
            break;
        case WASM_EXTERN_TABLE:
            if (exp->index >= m->ntables)
                wasm_error(s, "unknown table %u", exp->index);
            break;
        case WASM_EXTERN_MEMORY:
            if (exp->index > 0 || !m->has_memory)
                wasm_error(s, "unknown memory %u", exp->index);
            break;
        case WASM_EXTERN_GLOBAL:
            if (exp->index >= m->nglobals)
                wasm_error(s, "unknown global %u", exp->index);
            break;
        default:
            wasm_error(s, "malformed export kind");
            break;
        }
    }
    if (s->ret == WASM_OK)
        wasm_check_export_names(s);
}

static void wasm_parse_start_section(WasmParser *s)
{
    const WasmFuncType *ft;
    WasmModule *m;

    m = s->m;
    m->start = wasm_read_idx(s, m->nfuncs, "function");
    if (s->ret != WASM_OK)
        return;
    ft = &m->types[m->func_types[m->start]];
    if (ft->nparams || ft->nresults)
        wasm_error(s, "start function must not have parameters or results");
    m->has_start = true;
}

static void wasm_read_offset(WasmParser *s, WasmSegment *seg)
{
    WasmConstExpr e;

    wasm_read_const_expr(s, &e, WASM_TYPE_I32);
    seg->offset = (uint32_t)e.value;
    seg->opcode = e.opcode;
}

// Bit 0 of the flags means passive or declarative, bit 1 an explicit
// table index (active) or declarative, bit 2 expressions instead of
// indices.
static void wasm_parse_elem_section(WasmParser *s)
{
    WasmConstExpr expr;
    WasmSegment *e;
    WasmModule *m;
    uint32_t i, j, n, idx, flags;

    m = s->m;
    n = wasm_read_count(s, WASM_MAX_ELEM_SEGMENTS, "element segments");
    m->elems = wasm_alloc(s, n, sizeof(*m->elems));
    m->nelems = n;
    for (i = 0; i < n && s->ret == WASM_OK; i++) {
        e = &m->elems[i];
        flags = wasm_read_u32(s);
        if (s->ret != WASM_OK)
            break;
        if (flags > 7) {
            wasm_error(s, "malformed elements segment kind");
            break;
        }
        e->exprs = flags & 4;
        e->type = WASM_TYPE_FUNCREF;
        if (flags & 1) {
            e->opcode = flags & 2 ? WASM_SEG_DECLARATIVE : WASM_SEG_PASSIVE;
        } else {
            idx = 0;
            if (flags & 2)
                idx = wasm_read_u32(s);
            if (s->ret == WASM_OK && idx >= m->ntables) {
                wasm_error(s, "unknown table %u", idx);
                break;
            }
            e->table = idx;
            wasm_read_offset(s, e);
        }
        if (flags & 3) {
            // element kind 0x00 is funcref
            if (flags & 4) {
                e->type = wasm_read_reftype(s);
            } else if (wasm_read_u8(s) != 0x00) {
                wasm_error(s, "malformed element kind");
                break;
            }
        }
        if (s->ret == WASM_OK && !(flags & 1) &&
            m->tables[e->table].type != e->type) {
            wasm_error(s, "type mismatch");
            break;
        }
        e->len = wasm_read_count(s, UINT32_MAX, "elements");
        e->pos = s->p - m->buf;
        for (j = 0; j < e->len && s->ret == WASM_OK; j++) {
            if (e->exprs) {
                wasm_read_const_expr(s, &expr, e->type);
                continue;
            }
            wasm_declare(s, wasm_read_idx(s, m->nfuncs, "function"));
        }
    }
}

static void wasm_parse_code_section(WasmParser *s)
{
    const uint8_t *end;
    WasmModule *m;
    WasmFunc *f;
    uint32_t i, n, len;

    m = s->m;
    n = wasm_read_count(s, UINT32_MAX, "functions");
    if (s->ret != WASM_OK)
        return;
    if (n != m->nfuncs - m->nfunc_imports) {
        wasm_error(s, "function and code section have inconsistent lengths");
        return;
    }
    s->ncodes = n;
    end = s->end;
    for (i = 0; i < n && s->ret == WASM_OK; i++) {
        f = &m->funcs[i];
        len = wasm_read_u32(s);
        if (s->ret != WASM_OK)
            break;
        if (len > (size_t)(end - s->p)) {
            wasm_error(s, "unexpected end");
            break;
        }
        if (len > WASM_MAX_FUNC_SIZE) {
            wasm_error(s, "function body too large");
            break;
        }
        f->code = s->p - m->buf;
        f->code_len = len;
        s->end = s->p + len;
        wasm_validate_func(s, m->nfunc_imports + i);
        s->end = end;
    }
}

static void wasm_parse_data_section(WasmParser *s)
{
    WasmSegment *d;
    WasmModule *m;
    uint32_t i, n, idx, flags;

    m = s->m;
    n = wasm_read_count(s, WASM_MAX_DATA_SEGMENTS, "data segments");
    if (s->ret == WASM_OK && m->has_data_count && n != m->data_count) {
        wasm_error(s, "data count and data section have inconsistent lengths");
        return;
    }
    m->datas = wasm_alloc(s, n, sizeof(*m->datas));
    m->ndatas = n;
    for (i = 0; i < n && s->ret == WASM_OK; i++) {
        d = &m->datas[i];
        // flags: 0 active, 1 passive, 2 active with a memory index
        flags = wasm_read_u32(s);
        if (s->ret != WASM_OK)
            break;
        if (flags > 2) {
            wasm_error(s, "malformed data segment kind");
            break;
        }
        if (flags == 1) {
            d->opcode = WASM_SEG_PASSIVE;
        } else {
            idx = 0;
            if (flags == 2)
                idx = wasm_read_u32(s);
            if (s->ret == WASM_OK && (idx > 0 || !m->has_memory)) {
                wasm_error(s, "unknown memory %u", idx);
                break;
            }
            wasm_read_offset(s, d);
        }
        d->len = wasm_read_u32(s);
        if (s->ret != WASM_OK)
            break;
        if (d->len > (size_t)(s->end - s->p)) {
            wasm_error(s, "unexpected end");
            break;
        }
        d->pos = s->p - m->buf;
        s->p += d->len;
    }
}

static void wasm_parse_data_count_section(WasmParser *s)
{
    s->m->data_count = wasm_read_u32(s);
    s->m->has_data_count = true;
}

static void wasm_parse_module(WasmParser *s)
{
    static const uint8_t magic[] = { 0x00, 0x61, 0x73, 0x6D };
    static const uint8_t version[] = { 0x01, 0x00, 0x00, 0x00 };
    // the data count section goes between the element and code sections
    static const uint8_t order[] = {
        0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 10,
    };
    const uint8_t *end;
    uint32_t len, name, name_len;
    uint8_t id, last;

    if (s->end - s->p < 4 || memcmp(s->p, magic, 4)) {
        wasm_error(s, "magic header not detected");
        return;
    }
    s->p += 4;
    if (s->end - s->p < 4 || memcmp(s->p, version, 4)) {
        wasm_error(s, "unknown binary version");
        return;
    }
    s->p += 4;
    end = s->end;
    last = 0;
    while (s->ret == WASM_OK && s->p < end) {
        id = wasm_read_u8(s);
        len = wasm_read_u32(s);
        if (s->ret != WASM_OK)
            break;
        if (len > (size_t)(end - s->p)) {
            wasm_error(s, "section size out of bounds");
            break;
        }
        if (id > 12) {
            wasm_error(s, "malformed section id %u", id);
            break;
        }
        if (id != 0) {
            if (order[id] <= last) {
                wasm_error(s, "unexpected section %u", id);
                break;
            }
            last = order[id];
        }
        s->end = s->p + len;
        switch (id) {
        case 0:
            wasm_read_name(s, &name, &name_len);
            s->p = s->end;
            break;
        case 1:
            wasm_parse_type_section(s);
            break;
        case 2:
            wasm_parse_import_section(s);
            break;
        case 3:
            wasm_parse_function_section(s);
            break;
        case 4:
            wasm_parse_table_section(s);
            break;
        case 5:
            wasm_parse_memory_section(s);
            break;
        case 6:
            wasm_parse_global_section(s);
            break;
        case 7:
            wasm_parse_export_section(s);
            break;
        case 8:
            wasm_parse_start_section(s);
            break;
        case 9:
            wasm_parse_elem_section(s);
            break;
        case 10:
            wasm_parse_code_section(s);
            break;
        case 11:
            wasm_parse_data_section(s);
            break;
        case 12:
            wasm_parse_data_count_section(s);
            break;
        }
        if (s->ret == WASM_OK && s->p != s->end)
            wasm_error(s, "section size mismatch");
        s->end = end;
    }
    if (s->ret == WASM_OK && s->ncodes != s->m->nfuncs - s->m->nfunc_imports)
        wasm_error(s, "function and code section have inconsistent lengths");
    if (s->ret == WASM_OK && s->m->has_data_count &&
        s->m->data_count != s->m->ndatas) {
        wasm_error(s, "data count and data section have inconsistent lengths");
    }
}

// Register bytecode. An instruction is a 32-bit word: the opcode in the
// low byte, then operands a, b and c, one byte each. Operands are frame
// slots, unless noted. WASM_OP_WIDE supplies the high bytes of the
// operands of the next instruction. Immediates follow the instruction in
// whole words. Jump targets are relative to the word after the immediate.
//
// Loads, stores and numeric instructions keep their wasm opcode. Numeric
// instructions are a = b op c, loads a = mem[b + imm], stores
// mem[b + imm] = a. The other opcodes reuse wasm opcodes that can't
// appear in their place.
//
// A frame is [params, locals, constants, operand stack]. The operand
// stack is last so that a callee's frame starts at the caller's first
// argument, and results come back in the same slots.
#define WASM_OP_UNREACHABLE     0x00
#define WASM_OP_MOV             0x01 // a = b
#define WASM_OP_CHARGE          0x02 // interrupt check, a units
#define WASM_OP_LOOP            0x03 // interrupt check
#define WASM_OP_BR_UNLESS       0x04 // if !a, jump to imm
#define WASM_OP_BR              0x0C // jump to imm
#define WASM_OP_BR_IF           0x0D // if a, jump to imm
#define WASM_OP_BR_TABLE        0x0E // imm: n, then n + 1 jump targets
#define WASM_OP_RETURN          0x0F
#define WASM_OP_CALL            0x10 // a: args, imm: function
#define WASM_OP_CALL_INDIRECT   0x11 // a: args, b: index, imm: type, table
#define WASM_OP_SELECT          0x1B // a = imm ? b : c, imm is a slot
#define WASM_OP_GLOBAL_GET      0x23 // a = global[imm]
#define WASM_OP_GLOBAL_SET      0x24 // global[imm] = a
#define WASM_OP_TABLE_GET       0x25 // a = table[imm][b]
#define WASM_OP_TABLE_SET       0x26 // table[imm][a] = b
#define WASM_OP_MEMORY_SIZE     0x3F
#define WASM_OP_MEMORY_GROW     0x40 // a = grow(b)
#define WASM_OP_CONST32         0x41 // a = imm
#define WASM_OP_CONST64         0x42 // a = imm (low word first)
#define WASM_OP_TRUNC_SAT       0xC5 // 0xC5 to 0xCC, the 0xFC 0x00-0x07 ops
#define WASM_OP_MEMORY_INIT     0xD0 // a: dst, b: src, c: len, imm: segment
#define WASM_OP_DATA_DROP       0xD1 // imm: segment
#define WASM_OP_MEMORY_COPY     0xD2 // a: dst, b: src, c: len
#define WASM_OP_MEMORY_FILL     0xD3 // a: dst, b: value, c: len
#define WASM_OP_TABLE_INIT      0xD4 // a: dst, b: src, c: len, imm: seg, table
#define WASM_OP_ELEM_DROP       0xD5 // imm: segment
#define WASM_OP_TABLE_COPY      0xD6 // a: dst, b: src, c: len, imm: 2 tables
#define WASM_OP_REF_IS_NULL     0xD7 // a = !b
#define WASM_OP_REF_FUNC        0xD8 // a = function imm
#define WASM_OP_TABLE_GROW      0xD9 // a = grow(c, init b), imm: table
#define WASM_OP_TABLE_SIZE      0xDA // a = size, imm: table
#define WASM_OP_TABLE_FILL      0xDB // a: start, b: value, c: len, imm: table
#define WASM_OP_GLOBAL_SET_REF  0xDC // global[imm] = a, with reference counting
#define WASM_OP_WIDE            0xFF

#define WASM_NONE           UINT32_MAX // no instruction, end of a patch list

struct WasmCode {
    uint32_t len;           // of the code, in words
    uint32_t frame_size;
    uint16_t nparams;
    uint16_t nlocals;
    uint16_t nconsts;
    WasmValue consts[];     // the code follows
};

static const uint32_t *wasm_code_words(const WasmCode *code)
{
    return &code->consts[code->nconsts].i32;
}

typedef struct WasmLabel {
    uint32_t height;        // operand stack height at entry, params excluded
    uint32_t nparams;
    uint32_t nresults;
    uint32_t loop;          // loops: the loop header
    uint32_t patch;         // list of jumps to the end of the block
    uint32_t else_patch;    // if: the jump to the else arm
    uint8_t opcode;
    bool skip;              // the whole block is unreachable
} WasmLabel;

typedef struct WasmConst {
    uint64_t bits;
    uint32_t uses;
} WasmConst;

typedef struct WasmCompiler {
    WasmModule *m;
    const uint8_t *p;
    const uint8_t *end;
    uint32_t *code;
    uint32_t len;
    uint32_t size;
    uint16_t *stack;        // the slot that holds each operand
    WasmLabel *labels;
    uint32_t nlabels;
    uint32_t labels_size;
    uint32_t *pads;
    uint32_t pads_size;
    uint32_t depth;         // of |stack|
    WasmConst *consts;      // sorted by |bits|
    uint32_t nconsts;
    uint32_t consts_size;
    uint32_t nlocals;
    uint32_t temps;         // the first operand stack slot
    uint32_t last;          // the last instruction if it wrote |last_dst|
    uint32_t last_dst;
    bool last_wide;
    bool insn_wide;
    bool dead;
    bool oom;
} WasmCompiler;

// The code was validated, the readers below don't check anything.
static uint32_t wasm_get_u32(const uint8_t **pp)
{
    const uint8_t *p;
    uint32_t v;
    uint8_t b;
    int shift;

    p = *pp;
    v = 0;
    shift = 0;
    do {
        b = *p++;
        v |= (uint32_t)(b & 0x7F) << shift;
        shift += 7;
    } while (b & 0x80);
    *pp = p;
    return v;
}

static uint64_t wasm_get_sleb(const uint8_t **pp)
{
    const uint8_t *p;
    uint64_t v;
    uint8_t b;
    int shift;

    p = *pp;
    v = 0;
    shift = 0;
    do {
        b = *p++;
        if (shift < 64)
            v |= (uint64_t)(b & 0x7F) << shift;
        shift += 7;
    } while (b & 0x80);
    if (shift < 64 && (b & 0x40))
        v |= ~(uint64_t)0 << shift;
    *pp = p;
    return v;
}

static uint64_t wasm_get_fixed(const uint8_t **pp, int n)
{
    uint64_t v;
    int i;

    v = 0;
    for (i = 0; i < n; i++)
        v |= (uint64_t)(*pp)[i] << (8 * i);
    *pp += n;
    return v;
}

static void wasm_get_block_type(WasmModule *m, const uint8_t **pp,
                                uint32_t *pnparams, uint32_t *pnresults)
{
    const WasmFuncType *ft;
    uint8_t b;

    b = **pp;
    *pnparams = 0;
    *pnresults = 0;
    if (b == 0x40) {
        (*pp)++;
    } else if (wasm_is_valtype(b)) {
        (*pp)++;
        *pnresults = 1;
    } else {
        ft = &m->types[wasm_get_sleb(pp)];
        *pnparams = ft->nparams;
        *pnresults = ft->nresults;
    }
}

// Immediates are LEB128 integers (indices, block types, reserved bytes,
// integer constants), then raw bytes.
//
// bits 0-1  number of integers
// bit 2     WASM_IMM_VEC
// bit 3     WASM_IMM_FC, never combined with other bits
// bits 4-7  number of raw bytes
#define WASM_IMM_VEC    4   // first a count and that many integers
#define WASM_IMM_FC     8   // first an opcode, see wasm_fc_imms

static const uint8_t wasm_imms[256] = {
    [0x02] = 1, // block
    [0x03] = 1, // loop
    [0x04] = 1, // if
    [0x0C] = 1, // br
    [0x0D] = 1, // br_if
    [0x0E] = WASM_IMM_VEC | 1, // br_table
    [0x10] = 1, // call
    [0x11] = 2, // call_indirect
    [0x1C] = WASM_IMM_VEC, // select t
    [0x20] = 1, // local.get
    [0x21] = 1, // local.set
    [0x22] = 1, // local.tee
    [0x23] = 1, // global.get
    [0x24] = 1, // global.set
    [0x25] = 1, // table.get
    [0x26] = 1, // table.set
    [0x28] = 2, // i32.load
    [0x29] = 2, // i64.load
    [0x2A] = 2, // f32.load
    [0x2B] = 2, // f64.load
    [0x2C] = 2, // i32.load8_s
    [0x2D] = 2, // i32.load8_u
    [0x2E] = 2, // i32.load16_s
    [0x2F] = 2, // i32.load16_u
    [0x30] = 2, // i64.load8_s
    [0x31] = 2, // i64.load8_u
    [0x32] = 2, // i64.load16_s
    [0x33] = 2, // i64.load16_u
    [0x34] = 2, // i64.load32_s
    [0x35] = 2, // i64.load32_u
    [0x36] = 2, // i32.store
    [0x37] = 2, // i64.store
    [0x38] = 2, // f32.store
    [0x39] = 2, // f64.store
    [0x3A] = 2, // i32.store8
    [0x3B] = 2, // i32.store16
    [0x3C] = 2, // i64.store8
    [0x3D] = 2, // i64.store16
    [0x3E] = 2, // i64.store32
    [0x3F] = 1, // memory.size
    [0x40] = 1, // memory.grow
    [0x41] = 1, // i32.const
    [0x42] = 1, // i64.const
    [0x43] = 4 << 4, // f32.const
    [0x44] = 8 << 4, // f64.const
    [0xD0] = 1, // ref.null
    [0xD2] = 1, // ref.func
    [0xFC] = WASM_IMM_FC, // prefix: trunc_sat, memory.init to table.fill
};

// 0xFC 0x00 to 0xFC 0x11
static const uint8_t wasm_fc_imms[] = {
    0, // i32.trunc_sat_f32_s
    0, // i32.trunc_sat_f32_u
    0, // i32.trunc_sat_f64_s
    0, // i32.trunc_sat_f64_u
    0, // i64.trunc_sat_f32_s
    0, // i64.trunc_sat_f32_u
    0, // i64.trunc_sat_f64_s
    0, // i64.trunc_sat_f64_u
    2, // memory.init
    1, // data.drop
    2, // memory.copy
    1, // memory.fill
    2, // table.init
    1, // elem.drop
    2, // table.copy
    1, // table.grow
    1, // table.size
    1, // table.fill
};

static const uint8_t *wasm_skip_immediates(uint8_t op, const uint8_t *p)
{
    uint32_t k, n;

    k = wasm_imms[op];
    if (k == WASM_IMM_FC)
        k = wasm_fc_imms[wasm_get_u32(&p)];
    n = k & 3;
    if (k & WASM_IMM_VEC)
        n += wasm_get_u32(&p);
    while (n-- > 0)
        while (*p++ & 0x80)
            continue;
    return p + (k >> 4);
}

static bool wasm_c_reserve(WasmCompiler *s, void **pbuf, uint32_t *psize,
                           uint32_t need, size_t elem_size)
{
    if (!s->oom && !wasm_grow(s->m->opaque, pbuf, psize, need, elem_size))
        s->oom = true;
    return !s->oom;
}

static uint32_t wasm_c_word(WasmCompiler *s, uint32_t w)
{
    if (!wasm_c_reserve(s, (void **)&s->code, &s->size, s->len + 1,
                        sizeof(*s->code))) {
        return 0;
    }
    s->code[s->len] = w;
    return s->len++;
}

static uint32_t wasm_c_insn(WasmCompiler *s, uint8_t op, uint32_t a,
                            uint32_t b, uint32_t c)
{
    s->insn_wide = (a | b | c) > 0xFF;
    if (s->insn_wide) {
        wasm_c_word(s, WASM_OP_WIDE | (a >> 8) << 8 | (b >> 8) << 16 |
                    (c >> 8) << 24);
    }
    s->last = WASM_NONE;
    return wasm_c_word(s, op | (a & 0xFF) << 8 | (b & 0xFF) << 16 |
                       (c & 0xFF) << 24);
}

static uint32_t wasm_c_home(WasmCompiler *s, uint32_t depth)
{
    return s->temps + depth;
}

static void wasm_c_push(WasmCompiler *s, uint32_t slot)
{
    s->stack[s->depth++] = slot;
}

static uint32_t wasm_c_pop(WasmCompiler *s)
{
    return s->stack[--s->depth];
}

static void wasm_c_mov(WasmCompiler *s, uint32_t dst, uint32_t src)
{
    if (dst != src)
        wasm_c_insn(s, WASM_OP_MOV, dst, src, 0);
}

static uint32_t wasm_c_produce(WasmCompiler *s, uint8_t op, uint32_t b,
                               uint32_t c)
{
    uint32_t dst, pos;

    dst = wasm_c_home(s, s->depth);
    wasm_c_push(s, dst);
    pos = wasm_c_insn(s, op, dst, b, c);
    s->last = pos;
    s->last_dst = dst;
    s->last_wide = s->insn_wide;
    return pos;
}

// Turns i32.add, local.set 3 into one instruction.
static bool wasm_c_retarget(WasmCompiler *s, uint32_t dst)
{
    uint32_t top;

    if (s->oom || s->last == WASM_NONE || s->depth == 0)
        return false;
    top = wasm_c_home(s, s->depth - 1);
    if (s->last_dst != top || s->stack[s->depth - 1] != top)
        return false;
    if (s->last_wide) {
        s->code[s->last - 1] &= ~0xFF00u;
        s->code[s->last - 1] |= (dst >> 8) << 8;
    } else if (dst > 0xFF) {
        return false;
    }
    s->code[s->last] &= ~0xFF00u;
    s->code[s->last] |= (dst & 0xFF) << 8;
    s->last = WASM_NONE;
    return true;
}

static void wasm_c_materialize(WasmCompiler *s, uint32_t depth)
{
    uint32_t home;

    home = wasm_c_home(s, depth);
    if (s->stack[depth] != home) {
        wasm_c_mov(s, home, s->stack[depth]);
        s->stack[depth] = home;
    }
}

// Operands that refer to a local must get their own slot before the
// local changes, or before control flow merges because the local may
// change on one path and not on the other.
static void wasm_c_materialize_local(WasmCompiler *s, uint32_t local,
                                     uint32_t depth)
{
    uint32_t i;

    for (i = 0; i < depth; i++) {
        if (s->stack[i] == local)
            wasm_c_materialize(s, i);
    }
}

static void wasm_c_materialize_locals(WasmCompiler *s)
{
    uint32_t i;

    for (i = 0; i < s->depth; i++) {
        if (s->stack[i] < s->nlocals)
            wasm_c_materialize(s, i);
    }
}

static int wasm_cmp_bits(const void *a, const void *b, void *opaque)
{
    const WasmConst *x, *y;

    x = a;
    y = b;
    return (x->bits > y->bits) - (x->bits < y->bits);
}

// most used first
static int wasm_cmp_uses(const void *a, const void *b, void *opaque)
{
    const WasmConst *x, *y;

    x = a;
    y = b;
    if (x->uses != y->uses)
        return (x->uses < y->uses) - (x->uses > y->uses);
    return wasm_cmp_bits(a, b, NULL);
}

static WasmValue wasm_c_const_value(uint8_t op, const uint8_t **pp)
{
    WasmValue v;

    v.i64 = 0;
    switch (op) {
    case 0x41: // i32.const
        v.i32 = (uint32_t)wasm_get_sleb(pp);
        break;
    case 0x42: // i64.const
        v.i64 = wasm_get_sleb(pp);
        break;
    case 0x43: // f32.const
        v.i32 = (uint32_t)wasm_get_fixed(pp, 4);
        break;
    default:
        v.i64 = wasm_get_fixed(pp, 8);
        break;
    }
    return v;
}

static void wasm_c_collect_consts(WasmCompiler *s)
{
    const uint8_t *p;
    uint32_t i, k, n;
    WasmValue v;
    uint8_t op;

    p = s->p;
    n = 0;
    while (p < s->end) {
        op = *p++;
        if (op < 0x41 || op > 0x44) { // not a constant
            p = wasm_skip_immediates(op, p);
            continue;
        }
        v = wasm_c_const_value(op, &p);
        if (!wasm_c_reserve(s, (void **)&s->consts, &s->consts_size, n + 1,
                            sizeof(*s->consts))) {
            return;
        }
        s->consts[n].bits = v.i64;
        s->consts[n++].uses = 1;
    }
    if (n == 0)
        return;
    rqsort(s->consts, n, sizeof(*s->consts), wasm_cmp_bits, NULL);
    for (i = 1, k = 1; i < n; i++) {
        if (s->consts[i].bits == s->consts[k - 1].bits) {
            s->consts[k - 1].uses++;
        } else {
            s->consts[k++] = s->consts[i];
        }
    }
    // the rest are loaded with WASM_OP_CONST32 and WASM_OP_CONST64
    if (k > WASM_MAX_CONSTS) {
        rqsort(s->consts, k, sizeof(*s->consts), wasm_cmp_uses, NULL);
        k = WASM_MAX_CONSTS;
        rqsort(s->consts, k, sizeof(*s->consts), wasm_cmp_bits, NULL);
    }
    s->nconsts = k;
}

static void wasm_c_const(WasmCompiler *s, uint8_t op, WasmValue v)
{
    uint32_t lo, hi, mid;

    lo = 0;
    hi = s->nconsts;
    while (lo < hi) {
        mid = (lo + hi) / 2;
        if (s->consts[mid].bits < v.i64) {
            lo = mid + 1;
        } else if (s->consts[mid].bits > v.i64) {
            hi = mid;
        } else {
            wasm_c_push(s, s->nlocals + mid);
            return;
        }
    }
    if (op == 0x41 || op == 0x43) { // i32.const, f32.const
        wasm_c_produce(s, WASM_OP_CONST32, 0, 0);
        wasm_c_word(s, v.i32);
    } else {
        wasm_c_produce(s, WASM_OP_CONST64, 0, 0);
        wasm_c_word(s, (uint32_t)v.i64);
        wasm_c_word(s, (uint32_t)(v.i64 >> 32));
    }
}

static void wasm_c_push_label(WasmCompiler *s, uint8_t opcode,
                              uint32_t nparams, uint32_t nresults, bool skip)
{
    WasmLabel *l;

    if (!wasm_c_reserve(s, (void **)&s->labels, &s->labels_size,
                        s->nlabels + 1, sizeof(*s->labels))) {
        return;
    }
    l = &s->labels[s->nlabels++];
    l->height = skip ? 0 : s->depth - nparams;
    l->nparams = nparams;
    l->nresults = nresults;
    l->loop = WASM_NONE;
    l->patch = WASM_NONE;
    l->else_patch = WASM_NONE;
    l->opcode = opcode;
    l->skip = skip;
}

static uint32_t wasm_c_arity(const WasmLabel *l)
{
    // a branch to a loop passes its params
    return l->opcode == 0x03 ? l->nparams : l->nresults;
}

static bool wasm_c_needs_moves(WasmCompiler *s, const WasmLabel *l)
{
    uint32_t i, n;

    n = wasm_c_arity(l);
    for (i = 0; i < n; i++) {
        if (s->stack[s->depth - n + i] != wasm_c_home(s, l->height + i))
            return true;
    }
    return false;
}

// Destinations are below the sources, or the sources are locals and
// constants, so copying in ascending order is safe.
static void wasm_c_moves(WasmCompiler *s, const WasmLabel *l)
{
    uint32_t i, n;

    n = wasm_c_arity(l);
    for (i = 0; i < n; i++) {
        wasm_c_mov(s, wasm_c_home(s, l->height + i),
                   s->stack[s->depth - n + i]);
    }
}

// A big loop or function can run |len| words of code before the next
// charge, that's a unit per 256 words, see WASM_CHARGE(). Capped because
// a switch in a loop runs little of its body.
static uint32_t wasm_c_charge(uint32_t len)
{
    return min_uint32(0xFF, len >> 8);
}

static void wasm_c_patch(WasmCompiler *s, WasmLabel *l, uint32_t w)
{
    if (l->opcode == 0x03) { // loop
        s->code[w] = l->loop - (w + 1);
    } else {
        s->code[w] = l->patch;
        l->patch = w;
    }
}

static void wasm_c_jump(WasmCompiler *s, uint8_t op, uint32_t cond,
                        WasmLabel *l)
{
    uint32_t w;

    wasm_c_insn(s, op, cond, 0, 0);
    w = wasm_c_word(s, 0);
    if (!s->oom)
        wasm_c_patch(s, l, w);
}

static void wasm_c_resolve(WasmCompiler *s, uint32_t list)
{
    uint32_t next;

    s->last = WASM_NONE;
    if (s->oom)
        return;
    while (list != WASM_NONE) {
        next = s->code[list];
        s->code[list] = s->len - (list + 1);
        list = next;
    }
}

static void wasm_c_return(WasmCompiler *s, uint32_t nresults)
{
    uint32_t i, base;

    // results go to slots 0..n-1, which may hold the sources of the others
    base = s->depth - nresults;
    if (nresults > 1) {
        for (i = 0; i < nresults; i++)
            wasm_c_materialize(s, base + i);
    }
    for (i = 0; i < nresults; i++)
        wasm_c_mov(s, i, s->stack[base + i]);
    wasm_c_insn(s, WASM_OP_RETURN, 0, 0, 0);
}

static void wasm_c_call(WasmCompiler *s, uint8_t op, uint32_t idx,
                        uint32_t index_slot, uint32_t table,
                        const WasmFuncType *ft)
{
    uint32_t i, base;

    base = s->depth - ft->nparams;
    for (i = 0; i < ft->nparams; i++)
        wasm_c_materialize(s, base + i);
    s->depth = base;
    wasm_c_insn(s, op, wasm_c_home(s, base), index_slot, 0);
    wasm_c_word(s, idx);
    if (op == WASM_OP_CALL_INDIRECT)
        wasm_c_word(s, table);
    for (i = 0; i < ft->nresults; i++)
        wasm_c_push(s, wasm_c_home(s, s->depth));
}

static void wasm_c_br_table(WasmCompiler *s)
{
    uint32_t i, n, idx, table, entry;
    WasmLabel *l;

    n = wasm_get_u32(&s->p);
    idx = wasm_c_pop(s);
    if (!wasm_c_reserve(s, (void **)&s->pads, &s->pads_size, s->nlabels,
                        sizeof(*s->pads))) {
        return;
    }
    for (i = 0; i < s->nlabels; i++)
        s->pads[i] = WASM_NONE;
    wasm_c_insn(s, WASM_OP_BR_TABLE, idx, 0, 0);
    wasm_c_word(s, n);
    table = s->len;
    for (i = 0; i <= n; i++)
        wasm_c_word(s, 0);
    for (i = 0; i <= n && !s->oom; i++) {
        entry = table + i;
        idx = wasm_get_u32(&s->p);
        l = &s->labels[s->nlabels - 1 - idx];
        if (!wasm_c_needs_moves(s, l)) {
            wasm_c_patch(s, l, entry);
            continue;
        }
        // values have to move first, jump to a pad that moves them
        if (s->pads[idx] == WASM_NONE) {
            s->pads[idx] = s->len;
            wasm_c_moves(s, l);
            wasm_c_jump(s, WASM_OP_BR, 0, l);
        }
        if (!s->oom)
            s->code[entry] = s->pads[idx] - (entry + 1);
    }
}

// memory.init to table.fill, 0xFC 0x08 to 0xFC 0x11
static const struct {
    uint8_t op;
    uint8_t nwords;         // leading immediates that the code keeps
    uint8_t npops;
    bool result;
} wasm_fc_ops[] = {
    { WASM_OP_MEMORY_INIT, 1, 3, false },
    { WASM_OP_DATA_DROP,   1, 0, false },
    { WASM_OP_MEMORY_COPY, 0, 3, false },
    { WASM_OP_MEMORY_FILL, 0, 3, false },
    { WASM_OP_TABLE_INIT,  2, 3, false },
    { WASM_OP_ELEM_DROP,   1, 0, false },
    { WASM_OP_TABLE_COPY,  2, 3, false },
    { WASM_OP_TABLE_GROW,  1, 2, true },
    { WASM_OP_TABLE_SIZE,  1, 0, true },
    { WASM_OP_TABLE_FILL,  1, 3, false },
};

static void wasm_c_fc(WasmCompiler *s, uint32_t op)
{
    uint32_t i, imm[2], v[3];

    imm[0] = imm[1] = 0;
    for (i = 0; i < wasm_fc_imms[op]; i++)
        imm[i] = wasm_get_u32(&s->p);
    op -= 8;
    // operands go in the last slots: table.grow is a = grow(c, init b)
    v[0] = v[1] = v[2] = 0;
    for (i = 0; i < wasm_fc_ops[op].npops; i++)
        v[2 - i] = wasm_c_pop(s);
    if (wasm_fc_ops[op].result) {
        wasm_c_produce(s, wasm_fc_ops[op].op, v[1], v[2]);
    } else {
        wasm_c_insn(s, wasm_fc_ops[op].op, v[0], v[1], v[2]);
    }
    for (i = 0; i < wasm_fc_ops[op].nwords; i++)
        wasm_c_word(s, imm[i]);
}

static void wasm_c_instr(WasmCompiler *s, uint8_t op)
{
    const WasmFuncType *ft;
    WasmModule *m;
    WasmLabel *l;
    uint32_t i, x, y, np, nr, w, idx;

    m = s->m;
    switch (op) {
    case 0x00: // unreachable
        wasm_c_insn(s, WASM_OP_UNREACHABLE, 0, 0, 0);
        s->dead = true;
        break;
    case 0x01: // nop
        break;
    case 0x02: // block
    case 0x03: // loop
    case 0x04: // if
        wasm_get_block_type(m, &s->p, &np, &nr);
        x = 0;
        if (op == 0x04)
            x = wasm_c_pop(s);
        wasm_c_materialize_locals(s);
        for (i = 0; i < np; i++)
            wasm_c_materialize(s, s->depth - np + i);
        wasm_c_push_label(s, op, np, nr, false);
        if (s->oom)
            break;
        l = &s->labels[s->nlabels - 1];
        if (op == 0x03) {
            s->last = WASM_NONE;
            l->loop = s->len;
            wasm_c_insn(s, WASM_OP_LOOP, 0, 0, 0);
        } else if (op == 0x04) {
            wasm_c_insn(s, WASM_OP_BR_UNLESS, x, 0, 0);
            l->else_patch = wasm_c_word(s, WASM_NONE);
        }
        break;
    case 0x0C: // br
        l = &s->labels[s->nlabels - 1 - wasm_get_u32(&s->p)];
        wasm_c_moves(s, l);
        wasm_c_jump(s, WASM_OP_BR, 0, l);
        s->dead = true;
        break;
    case 0x0D: // br_if
        l = &s->labels[s->nlabels - 1 - wasm_get_u32(&s->p)];
        x = wasm_c_pop(s);
        if (!wasm_c_needs_moves(s, l)) {
            wasm_c_jump(s, WASM_OP_BR_IF, x, l);
            break;
        }
        wasm_c_insn(s, WASM_OP_BR_UNLESS, x, 0, 0);
        w = wasm_c_word(s, WASM_NONE);
        wasm_c_moves(s, l);
        wasm_c_jump(s, WASM_OP_BR, 0, l);
        wasm_c_resolve(s, w);
        break;
    case 0x0E: // br_table
        wasm_c_br_table(s);
        s->dead = true;
        break;
    case 0x0F: // return
        wasm_c_return(s, s->labels[0].nresults);
        s->dead = true;
        break;
    case 0x10: // call
        idx = wasm_get_u32(&s->p);
        ft = &m->types[m->func_types[idx]];
        wasm_c_call(s, WASM_OP_CALL, idx, 0, 0, ft);
        break;
    case 0x11: // call_indirect
        idx = wasm_get_u32(&s->p);
        y = wasm_get_u32(&s->p);
        x = wasm_c_pop(s);
        wasm_c_call(s, WASM_OP_CALL_INDIRECT, idx, x, y, &m->types[idx]);
        break;
    case 0x1A: // drop
        wasm_c_pop(s);
        break;
    case 0x1C: // select t
        s->p += wasm_get_u32(&s->p);
        // fall through
    case 0x1B: // select
        w = wasm_c_pop(s);
        y = wasm_c_pop(s);
        x = wasm_c_pop(s);
        wasm_c_produce(s, WASM_OP_SELECT, x, y);
        wasm_c_word(s, w);
        break;
    case 0x20: // local.get
        wasm_c_push(s, wasm_get_u32(&s->p));
        break;
    case 0x21: // local.set
    case 0x22: // local.tee
        idx = wasm_get_u32(&s->p);
        x = s->stack[s->depth - 1];
        if (x != idx) {
            wasm_c_materialize_local(s, idx, s->depth - 1);
            if (wasm_c_retarget(s, idx)) {
                s->stack[s->depth - 1] = idx;
            } else {
                wasm_c_mov(s, idx, x);
            }
        }
        if (op == 0x21)
            wasm_c_pop(s);
        break;
    case 0x23: // global.get
        idx = wasm_get_u32(&s->p);
        wasm_c_produce(s, WASM_OP_GLOBAL_GET, 0, 0);
        wasm_c_word(s, idx);
        break;
    case 0x24: // global.set
        idx = wasm_get_u32(&s->p);
        w = WASM_OP_GLOBAL_SET;
        if (wasm_is_reftype(m->globals[idx].type))
            w = WASM_OP_GLOBAL_SET_REF;
        wasm_c_insn(s, w, wasm_c_pop(s), 0, 0);
        wasm_c_word(s, idx);
        break;
    case 0x25: // table.get
        idx = wasm_get_u32(&s->p);
        x = wasm_c_pop(s);
        wasm_c_produce(s, WASM_OP_TABLE_GET, x, 0);
        wasm_c_word(s, idx);
        break;
    case 0x26: // table.set
        idx = wasm_get_u32(&s->p);
        y = wasm_c_pop(s);
        x = wasm_c_pop(s);
        wasm_c_insn(s, WASM_OP_TABLE_SET, x, y, 0);
        wasm_c_word(s, idx);
        break;
    case 0xD0: // ref.null
        s->p++;
        wasm_c_const(s, /*i64.const*/0x42, (WasmValue){ .i64 = 0 });
        break;
    case 0xD1: // ref.is_null
        x = wasm_c_pop(s);
        wasm_c_produce(s, WASM_OP_REF_IS_NULL, x, 0);
        break;
    case 0xD2: // ref.func
        idx = wasm_get_u32(&s->p);
        wasm_c_produce(s, WASM_OP_REF_FUNC, 0, 0);
        wasm_c_word(s, idx);
        break;
    case 0x3F: // memory.size
        s->p++;
        wasm_c_produce(s, WASM_OP_MEMORY_SIZE, 0, 0);
        break;
    case 0x40: // memory.grow
        s->p++;
        x = wasm_c_pop(s);
        wasm_c_produce(s, WASM_OP_MEMORY_GROW, x, 0);
        break;
    case 0x41: // i32.const
    case 0x42: // i64.const
    case 0x43: // f32.const
    case 0x44: // f64.const
        wasm_c_const(s, op, wasm_c_const_value(op, &s->p));
        break;
    case 0xFC: // prefix: trunc_sat, memory.init to table.fill
        idx = wasm_get_u32(&s->p);
        if (idx >= 8) {
            wasm_c_fc(s, idx);
            break;
        }
        x = wasm_c_pop(s);
        wasm_c_produce(s, WASM_OP_TRUNC_SAT + idx, x, 0);
        break;
    default:
        if (op >= 0x28 && op <= 0x35) { // loads
            wasm_get_u32(&s->p); // alignment
            x = wasm_c_pop(s);
            wasm_c_produce(s, op, x, 0);
            wasm_c_word(s, wasm_get_u32(&s->p));
        } else if (op >= 0x36 && op <= 0x3E) { // stores
            wasm_get_u32(&s->p); // alignment
            x = wasm_c_pop(s);
            y = wasm_c_pop(s);
            wasm_c_insn(s, op, x, y, 0);
            wasm_c_word(s, wasm_get_u32(&s->p));
        } else {
            for (i = 0; op > wasm_numeric_ops[i].last; i++)
                continue;
            y = 0;
            if (wasm_numeric_ops[i].b)
                y = wasm_c_pop(s);
            x = wasm_c_pop(s);
            wasm_c_produce(s, op, x, y);
        }
        break;
    }
}

static void wasm_c_else(WasmCompiler *s)
{
    WasmLabel *l;
    uint32_t i;

    l = &s->labels[s->nlabels - 1];
    if (l->skip)
        return;
    if (!s->dead) {
        for (i = 0; i < l->nresults; i++)
            wasm_c_materialize(s, s->depth - l->nresults + i);
        wasm_c_jump(s, WASM_OP_BR, 0, l);
    }
    wasm_c_resolve(s, l->else_patch);
    l->else_patch = WASM_NONE;
    l->opcode = 0x05; // else
    s->depth = l->height;
    for (i = 0; i < l->nparams; i++)
        wasm_c_push(s, wasm_c_home(s, s->depth));
    s->dead = false;
}

// Returns false at the end of the function.
static bool wasm_c_end(WasmCompiler *s)
{
    WasmLabel l;
    bool reachable;
    uint32_t i, n;

    l = s->labels[--s->nlabels];
    if (l.skip)
        return true;
    if (l.opcode == 0x03) { // loop
        n = wasm_c_charge(s->len - l.loop);
        if (n > 1)
            s->code[l.loop] = WASM_OP_CHARGE | n << 8;
    }
    // nothing jumps to the end of the function, its results needn't pass
    // through the slots of the label
    if (s->nlabels == 0 && l.patch == WASM_NONE) {
        if (!s->dead)
            wasm_c_return(s, l.nresults);
        return false;
    }
    if (!s->dead) {
        for (i = 0; i < l.nresults; i++)
            wasm_c_materialize(s, s->depth - l.nresults + i);
    }
    reachable = !s->dead || l.patch != WASM_NONE || l.else_patch != WASM_NONE;
    wasm_c_resolve(s, l.else_patch);
    wasm_c_resolve(s, l.patch);
    s->depth = l.height;
    for (i = 0; i < l.nresults; i++)
        wasm_c_push(s, wasm_c_home(s, s->depth));
    s->dead = !reachable;
    if (s->nlabels > 0)
        return true;
    if (reachable)
        wasm_c_return(s, l.nresults);
    return false;
}

static WasmCode *wasm_compile(WasmModule *m, uint32_t idx)
{
    WasmCompiler s_s, *s = &s_s;
    const WasmFuncType *ft;
    const WasmFunc *f;
    WasmCode *code;
    uint32_t i, n, count;
    uint32_t *words;
    uint8_t op;

    memset(s, 0, sizeof(*s));
    s->m = m;
    s->last = WASM_NONE;
    f = &m->funcs[idx];
    ft = &m->types[m->func_types[m->nfunc_imports + idx]];
    s->p = &m->buf[f->code];
    s->end = s->p + f->code_len;
    s->nlocals = ft->nparams;
    n = wasm_get_u32(&s->p);
    for (i = 0; i < n; i++) {
        count = wasm_get_u32(&s->p);
        s->p++;
        s->nlocals += count;
    }
    wasm_c_collect_consts(s);
    s->temps = s->nlocals + s->nconsts;
    // the validator has computed how deep the operand stack gets
    if (f->max_height) {
        s->stack = wasm_realloc(m->opaque, NULL,
                                f->max_height * sizeof(*s->stack));
        if (!s->stack)
            s->oom = true;
    }
    wasm_c_push_label(s, /*block*/0x02, 0, ft->nresults, false);
    while (!s->oom) {
        op = *s->p++;
        if (op == 0x05) { // else
            wasm_c_else(s);
        } else if (op == 0x0B) { // end
            if (!wasm_c_end(s))
                break;
        } else if (!s->dead) {
            wasm_c_instr(s, op);
        } else {
            s->p = wasm_skip_immediates(op, s->p);
            if (op >= 0x02 && op <= 0x04) // block, loop, if
                wasm_c_push_label(s, op, 0, 0, true);
        }
    }
    code = NULL;
    // a big function starts with a charge on top of that of the call,
    // a smaller one is not worth the extra instruction
    n = wasm_c_charge(s->len);
    if (n < 16)
        n = 0;
    if (!s->oom) {
        code = wasm_realloc(m->opaque, NULL,
                            sizeof(*code) + s->nconsts * sizeof(*code->consts) +
                            (s->len + (n > 0)) * sizeof(*s->code));
    }
    if (code) {
        code->len = s->len + (n > 0);
        code->frame_size = s->temps + f->max_height;
        code->nparams = ft->nparams;
        code->nlocals = s->nlocals;
        code->nconsts = s->nconsts;
        for (i = 0; i < s->nconsts; i++)
            code->consts[i].i64 = s->consts[i].bits;
        words = &code->consts[s->nconsts].i32;
        if (n > 0)
            *words++ = WASM_OP_CHARGE | n << 8;
        memcpy(words, s->code, s->len * sizeof(*s->code));
    }
    wasm_free(m->opaque, s->code);
    wasm_free(m->opaque, s->stack);
    wasm_free(m->opaque, s->labels);
    wasm_free(m->opaque, s->pads);
    wasm_free(m->opaque, s->consts);
    return code;
}

static const WasmCode *wasm_get_code(WasmModule *m, uint32_t idx)
{
    if (!m->codes[idx])
        m->codes[idx] = wasm_compile(m, idx);
    return m->codes[idx];
}

#define WASM_MAX_STACK      (1 << 17) // values
#define WASM_MAX_FRAMES     (1 << 16)
#define WASM_INTERRUPT_BUDGET 10000

struct WasmInstance {
    WasmModule *module;
    WasmFunction **funcs;
    WasmFunction *defined;
    WasmGlobal **globals;
    WasmMemory *memory;
    WasmTable **tables;
    uint8_t *dropped;       // bit set: element segments, then data segments
};

static bool wasm_is_dropped(const WasmInstance *inst, uint32_t i)
{
    return inst->dropped[i >> 3] & (1 << (i & 7));
}

static void wasm_drop(WasmInstance *inst, uint32_t i)
{
    inst->dropped[i >> 3] |= 1 << (i & 7);
}

static void wasm_ref_assign(void *opaque, uint8_t type, void **slot, void *ref)
{
    void *old;

    old = *slot;
    if (ref)
        wasm_ref_dup(opaque, type, ref);
    *slot = ref;
    if (old)
        wasm_ref_free(opaque, type, old);
}

void wasm_table_set(WasmTable *tab, uint32_t i, void *ref)
{
    wasm_ref_assign(tab->opaque, tab->type, &tab->elems[i], ref);
}

void wasm_global_set(WasmGlobal *g, WasmValue value)
{
    if (wasm_is_reftype(g->type)) {
        wasm_ref_assign(g->opaque, g->type, &g->value.ref, value.ref);
    } else {
        g->value = value;
    }
}

// One element: a function index, or ref.null t, ref.func x or
// global.get x, each followed by end.
static void *wasm_get_elem(WasmInstance *inst, const WasmSegment *seg,
                           const uint8_t **pp)
{
    uint32_t idx;
    uint8_t op;

    if (!seg->exprs)
        return inst->funcs[wasm_get_u32(pp)];
    op = *(*pp)++;
    if (op == 0xD0) { // ref.null
        *pp += 2;
        return NULL;
    }
    idx = wasm_get_u32(pp);
    (*pp)++;
    if (op == 0x23) // global.get
        return inst->globals[idx]->value.ref;
    return inst->funcs[idx];
}

// The caller checks bounds.
static void wasm_table_init(WasmInstance *inst, WasmTable *tab,
                            const WasmSegment *seg, uint32_t dst,
                            uint32_t src, uint32_t n)
{
    const uint8_t *p;
    uint32_t i;

    p = &inst->module->buf[seg->pos];
    for (i = 0; i < src; i++)
        wasm_get_elem(inst, seg, &p);
    for (i = 0; i < n; i++)
        wasm_table_set(tab, dst + i, wasm_get_elem(inst, seg, &p));
}

WasmMemory *wasm_memory_new(uint32_t pages, uint64_t max_pages, void *opaque)
{
    WasmMemory *mem;
    uint64_t size;

    if (pages > max_pages || pages > WASM_MAX_PAGES)
        return NULL;
    size = (uint64_t)pages * WASM_PAGE_SIZE;
    if (size > SIZE_MAX)
        return NULL;
    mem = wasm_mallocz(opaque, sizeof(*mem));
    if (!mem)
        return NULL;
    mem->opaque = opaque;
    mem->ref_count = 1;
    mem->max_pages = max_pages;
    if (size) {
        mem->data = wasm_mallocz(opaque, size);
        if (!mem->data) {
            wasm_free(opaque, mem);
            return NULL;
        }
    }
    mem->size = size;
    mem->pages = pages;
    return mem;
}

int64_t wasm_memory_grow(WasmMemory *mem, uint32_t delta)
{
    uint64_t pages, size;
    uint8_t *data;

    pages = (uint64_t)mem->pages + delta;
    if (pages > mem->max_pages || pages > WASM_MAX_PAGES)
        return -1;
    if (delta == 0)
        return mem->pages;
    size = pages * WASM_PAGE_SIZE;
    if (size > SIZE_MAX)
        return -1;
    data = wasm_realloc(mem->opaque, mem->data, size);
    if (!data)
        return -1;
    memset(data + mem->size, 0, size - mem->size);
    mem->data = data;
    mem->size = size;
    pages = mem->pages;
    mem->pages += delta;
    return pages;
}

void wasm_memory_unref(WasmMemory *mem)
{
    if (mem && --mem->ref_count == 0) {
        wasm_free(mem->opaque, mem->data);
        wasm_free(mem->opaque, mem);
    }
}

WasmTable *wasm_table_new(uint8_t type, uint32_t size, uint64_t max,
                          void *opaque)
{
    WasmTable *tab;

    if (size > max || size > WASM_MAX_TABLE_SIZE)
        return NULL;
    tab = wasm_mallocz(opaque, sizeof(*tab));
    if (!tab)
        return NULL;
    tab->opaque = opaque;
    tab->ref_count = 1;
    tab->type = type;
    tab->max = max;
    if (size) {
        tab->elems = wasm_mallocz(opaque, size * sizeof(*tab->elems));
        if (!tab->elems) {
            wasm_free(opaque, tab);
            return NULL;
        }
    }
    tab->size = size;
    return tab;
}

int64_t wasm_table_grow(WasmTable *tab, uint32_t delta, void *init)
{
    void **elems;
    uint64_t size;
    uint32_t i, old;

    size = (uint64_t)tab->size + delta;
    if (size > tab->max || size > WASM_MAX_TABLE_SIZE)
        return -1;
    if (delta == 0)
        return tab->size;
    elems = wasm_realloc(tab->opaque, tab->elems, size * sizeof(*elems));
    if (!elems)
        return -1;
    for (i = tab->size; i < size; i++) {
        elems[i] = init;
        if (init)
            wasm_ref_dup(tab->opaque, tab->type, init);
    }
    tab->elems = elems;
    old = tab->size;
    tab->size = size;
    return old;
}

void wasm_table_unref(WasmTable *tab)
{
    uint32_t i;

    if (tab && --tab->ref_count == 0) {
        for (i = 0; i < tab->size; i++) {
            if (tab->elems[i])
                wasm_ref_free(tab->opaque, tab->type, tab->elems[i]);
        }
        wasm_free(tab->opaque, tab->elems);
        wasm_free(tab->opaque, tab);
    }
}

WasmGlobal *wasm_global_new(uint8_t type, bool mut, WasmValue value,
                            void *opaque)
{
    WasmGlobal *g;

    g = wasm_mallocz(opaque, sizeof(*g));
    if (!g)
        return NULL;
    g->opaque = opaque;
    g->ref_count = 1;
    g->type = type;
    g->mut = mut;
    g->value = value;
    if (wasm_is_reftype(type) && value.ref)
        wasm_ref_dup(opaque, type, value.ref);
    return g;
}

void wasm_global_unref(WasmGlobal *g)
{
    if (g && --g->ref_count == 0) {
        if (wasm_is_reftype(g->type) && g->value.ref)
            wasm_ref_free(g->opaque, g->type, g->value.ref);
        wasm_free(g->opaque, g);
    }
}

uint32_t wasm_module_func_count(const WasmModule *m)
{
    return m->nfuncs;
}

uint32_t wasm_module_import_count(const WasmModule *m)
{
    return m->nimports;
}

static void wasm_describe(const WasmModule *m, uint8_t kind, uint32_t index,
                          WasmExternDesc *d)
{
    const WasmFuncType *ft;
    const WasmLimits *lim;

    d->kind = kind;
    switch (kind) {
    case WASM_EXTERN_FUNC:
        ft = &m->types[m->func_types[index]];
        d->types = &m->type_pool[ft->types];
        d->nparams = ft->nparams;
        d->nresults = ft->nresults;
        break;
    case WASM_EXTERN_TABLE:
    case WASM_EXTERN_MEMORY:
        lim = &m->memory;
        if (kind == WASM_EXTERN_TABLE) {
            lim = &m->tables[index].limits;
            d->type = m->tables[index].type;
        }
        d->min = lim->min;
        d->max = lim->max;
        break;
    case WASM_EXTERN_GLOBAL:
        d->type = m->globals[index].type;
        d->mut = m->globals[index].mut;
        break;
    }
}

void wasm_escape_name(char *buf, size_t size, const char *name, uint32_t len)
{
    uint32_t i, k;
    size_t n;
    uint8_t c;

    n = 0;
    for (i = 0; i < len; i += k) {
        c = name[i];
        // names are valid UTF-8, don't cut a character in half
        k = 1 + (c >= 0xC0) + (c >= 0xE0) + (c >= 0xF0);
        if (c < 0x20 || c == 0x7F) {
            if (n + 4 >= size)
                break;
            n += snprintf(&buf[n], size - n, "\\x%02X", c);
        } else {
            if (n + k >= size)
                break;
            memcpy(&buf[n], &name[i], k);
            n += k;
        }
    }
    buf[n] = '\0';
}

void wasm_module_import(const WasmModule *m, uint32_t i, WasmExternDesc *d)
{
    const WasmImport *imp;

    imp = &m->imports[i];
    memset(d, 0, sizeof(*d));
    d->module = (const char *)&m->buf[imp->module];
    d->module_len = imp->module_len;
    d->name = (const char *)&m->buf[imp->name];
    d->name_len = imp->name_len;
    wasm_describe(m, imp->kind, imp->index, d);
}

uint32_t wasm_module_export_count(const WasmModule *m)
{
    return m->nexports;
}

void wasm_module_export(const WasmModule *m, uint32_t i, WasmExternDesc *d)
{
    const WasmExport *exp;

    exp = &m->exports[i];
    memset(d, 0, sizeof(*d));
    d->name = (const char *)&m->buf[exp->name];
    d->name_len = exp->name_len;
    wasm_describe(m, exp->kind, exp->index, d);
}

static inline uint16_t wasm_ld16(const uint8_t *p)
{
    uint16_t v = get_u16(p);
    return is_be() ? bswap16(v) : v;
}

static inline uint32_t wasm_ld32(const uint8_t *p)
{
    uint32_t v = get_u32(p);
    return is_be() ? bswap32(v) : v;
}

static inline uint64_t wasm_ld64(const uint8_t *p)
{
    uint64_t v = get_u64(p);
    return is_be() ? bswap64(v) : v;
}

static inline void wasm_st16(uint8_t *p, uint16_t v)
{
    put_u16(p, is_be() ? bswap16(v) : v);
}

static inline void wasm_st32(uint8_t *p, uint32_t v)
{
    put_u32(p, is_be() ? bswap32(v) : v);
}

static inline void wasm_st64(uint8_t *p, uint64_t v)
{
    put_u64(p, is_be() ? bswap64(v) : v);
}

static inline uint32_t wasm_popcnt64(uint64_t x)
{
    x = x - ((x >> 1) & 0x5555555555555555ull);
    x = (x & 0x3333333333333333ull) + ((x >> 2) & 0x3333333333333333ull);
    x = (x + (x >> 4)) & 0x0F0F0F0F0F0F0F0Full;
    return (x * 0x0101010101010101ull) >> 56;
}

static inline uint32_t wasm_rotl32(uint32_t x, uint32_t n)
{
    n &= 31;
    return (x << n) | (x >> ((32 - n) & 31));
}

static inline uint64_t wasm_rotl64(uint64_t x, uint64_t n)
{
    n &= 63;
    return (x << n) | (x >> ((64 - n) & 63));
}

// The libm functions return a signaling NaN unchanged, wasm wants it quiet.
#define WASM_ROUND(name, type, fn)                                      \
    static inline type name(type x)                                     \
    {                                                                   \
        return isnan(x) ? x + x : fn(x);                                \
    }

WASM_ROUND(wasm_ceilf, float, ceilf)
WASM_ROUND(wasm_floorf, float, floorf)
WASM_ROUND(wasm_truncf, float, truncf)
WASM_ROUND(wasm_nearestf, float, nearbyintf)
WASM_ROUND(wasm_ceil, double, ceil)
WASM_ROUND(wasm_floor, double, floor)
WASM_ROUND(wasm_trunc, double, trunc)
WASM_ROUND(wasm_nearest, double, nearbyint)

#undef WASM_ROUND

// Unlike fmin() and fmax(), NaN wins and -0 is less than +0.
#define WASM_MINMAX(name, type, op, neg, pos)                           \
    static inline type name(type a, type b)                             \
    {                                                                   \
        if (isnan(a) || isnan(b))                                       \
            return a + b;                                               \
        if (a == b)                                                     \
            return signbit(a) ? neg : pos;                              \
        return a op b ? a : b;                                          \
    }

WASM_MINMAX(wasm_fminf, float, <, a, b)
WASM_MINMAX(wasm_fmaxf, float, >, b, a)
WASM_MINMAX(wasm_fmin, double, <, a, b)
WASM_MINMAX(wasm_fmax, double, >, b, a)

#undef WASM_MINMAX

// Floats convert exactly to doubles, so these work for both.
static inline uint32_t wasm_sat_i32_s(double x)
{
    if (isnan(x))
        return 0;
    if (x <= -2147483648.0)
        return 0x80000000;
    if (x >= 2147483647.0)
        return 0x7FFFFFFF;
    return (uint32_t)(int32_t)x;
}

static inline uint32_t wasm_sat_i32_u(double x)
{
    if (isnan(x) || x <= 0)
        return 0;
    if (x >= 4294967295.0)
        return 0xFFFFFFFF;
    return (uint32_t)x;
}

static inline uint64_t wasm_sat_i64_s(double x)
{
    if (isnan(x))
        return 0;
    if (x < -9223372036854775808.0)
        return 0x8000000000000000ull;
    if (x >= 9223372036854775808.0)
        return 0x7FFFFFFFFFFFFFFFull;
    return (uint64_t)(int64_t)x;
}

static inline uint64_t wasm_sat_i64_u(double x)
{
    if (isnan(x) || x <= 0)
        return 0;
    if (x >= 18446744073709551616.0)
        return 0xFFFFFFFFFFFFFFFFull;
    return (uint64_t)x;
}

static bool wasm_same_type(const WasmFunction *f, const WasmModule *m,
                           uint32_t type_idx)
{
    const WasmFuncType *ft;

    ft = &m->types[type_idx];
    if (f->nparams != ft->nparams || f->nresults != ft->nresults)
        return false;
    if (ft->nparams + ft->nresults == 0)
        return true;
    return !memcmp(f->types, &m->type_pool[ft->types],
                   ft->nparams + ft->nresults);
}

static int wasm_stack_grow(WasmStack *s, uint64_t need)
{
    WasmValue *values;
    uint32_t size;

    if (s->values && need <= s->size)
        return WASM_OK;
    if (need > WASM_MAX_STACK)
        return WASM_ERR_EXHAUSTED;
    size = s->size * 2;
    if (size < 64)
        size = 64;
    if (size < need)
        size = need;
    if (size > WASM_MAX_STACK)
        size = WASM_MAX_STACK;
    values = wasm_realloc(s->opaque, s->values, size * sizeof(*values));
    if (!values)
        return WASM_ERR_OOM;
    // the embedder can look at values that were never written
    memset(&values[s->size], 0, (size - s->size) * sizeof(*values));
    s->values = values;
    s->size = size;
    return WASM_OK;
}

int wasm_stack_alloc(WasmStack *s, uint32_t n)
{
    int ret;

    ret = wasm_stack_grow(s, (uint64_t)s->top + n);
    if (ret == WASM_OK)
        s->top += n;
    return ret;
}

void wasm_stack_free(WasmStack *s)
{
    wasm_free(s->opaque, s->values);
    wasm_free(s->opaque, s->frames);
    s->values = NULL;
    s->frames = NULL;
    s->size = 0;
    s->frames_size = 0;
}

static const WasmCode *wasm_enter(WasmStack *s, const WasmFunction *f,
                                  uint32_t fp, int *pret)
{
    const WasmCode *code;
    WasmModule *m;
    WasmValue *regs;
    uint64_t need;

    m = f->instance->module;
    code = wasm_get_code(m, f->index - m->nfunc_imports);
    if (!code) {
        *pret = WASM_ERR_OOM;
        return NULL;
    }
    // everything live in the caller's frame is below the arguments
    need = (uint64_t)fp + code->frame_size;
    *pret = wasm_stack_grow(s, need);
    if (*pret != WASM_OK)
        return NULL;
    s->top = need;
    regs = &s->values[fp];
    memset(&regs[code->nparams], 0,
           (code->nlocals - code->nparams) * sizeof(*regs));
    if (code->nconsts) {
        memcpy(&regs[code->nlocals], code->consts,
               code->nconsts * sizeof(*regs));
    }
    return code;
}

#define I32(x)  fp[x].i32
#define I64(x)  fp[x].i64
#define S32(x)  ((int32_t)fp[x].i32)
#define S64(x)  ((int64_t)fp[x].i64)
#define F32(x)  fp[x].f32
#define F64(x)  fp[x].f64

#define WASM_TRAP(msg)                                                  \
    do {                                                                \
        *ptrap = msg;                                                   \
        return WASM_ERR_TRAP;                                           \
    } while (0)

#define WASM_ADDR(n)                                                    \
    do {                                                                \
        ea = (uint64_t)I32(b) + *pc++;                                  \
        if (unlikely(ea + (n) > mem_size))                              \
            WASM_TRAP("out of bounds memory access");                   \
    } while (0)

#define WASM_RELOAD_MEMORY()                                            \
    do {                                                                \
        mem = inst->memory ? inst->memory->data : NULL;                 \
        mem_size = inst->memory ? inst->memory->size : 0;               \
    } while (0)

// A unit is about a loop iteration: a call, a kilobyte or 16 table elements.
#define WASM_CHARGE(n)                                                  \
    do {                                                                \
        budget -= (int)(n);                                             \
        if (unlikely(budget <= 0)) {                                    \
            budget = WASM_INTERRUPT_BUDGET;                             \
            if (wasm_interrupted(opaque))                               \
                return WASM_ERR_INTERRUPTED;                            \
        }                                                               \
    } while (0)

static int wasm_execute(WasmStack *s, WasmFunction *f, uint32_t base,
                        void *opaque, const char **ptrap)
{
    const WasmCode *code;
    const uint32_t *pc, *t;
    const WasmSegment *seg;
    WasmFunction *callee;
    WasmInstance *inst;
    WasmFrame *frame;
    WasmTable *tab, *src;
    WasmValue *fp;
    uint64_t mem_size, ea;
    uint32_t insn, op, a, b, c, n, len, fp_off, bottom;
    uint8_t *mem;
    int64_t r;
    int budget, ret;
    double x;

    code = wasm_enter(s, f, base, &ret);
    if (!code)
        return ret;
    inst = f->instance;
    fp = &s->values[base];
    bottom = s->nframes;
    pc = wasm_code_words(code);
    budget = WASM_INTERRUPT_BUDGET;
    WASM_RELOAD_MEMORY();
    for (;;) {
        insn = *pc++;
        op = insn & 0xFF;
        a = (insn >> 8) & 0xFF;
        b = (insn >> 16) & 0xFF;
        c = insn >> 24;
    dispatch:
        switch (op) {
        case WASM_OP_WIDE:
            n = insn;
            insn = *pc++;
            op = insn & 0xFF;
            a = ((insn >> 8) & 0xFF) | ((n >> 8) & 0xFF) << 8;
            b = ((insn >> 16) & 0xFF) | ((n >> 16) & 0xFF) << 8;
            c = (insn >> 24) | (n >> 24) << 8;
            goto dispatch;
        case WASM_OP_UNREACHABLE:
            WASM_TRAP("unreachable");
        case WASM_OP_MOV:
            fp[a] = fp[b];
            break;
        case WASM_OP_LOOP:
            WASM_CHARGE(1);
            break;
        case WASM_OP_CHARGE:
            WASM_CHARGE(a);
            break;
        case WASM_OP_BR_UNLESS:
            if (I32(a)) {
                pc++;
            } else {
                pc += 1 + (int32_t)*pc;
            }
            break;
        case WASM_OP_BR:
            pc += 1 + (int32_t)*pc;
            break;
        case WASM_OP_BR_IF:
            if (I32(a)) {
                pc += 1 + (int32_t)*pc;
            } else {
                pc++;
            }
            break;
        case WASM_OP_BR_TABLE:
            n = *pc++;
            t = pc + (I32(a) < n ? I32(a) : n);
            pc = t + 1 + (int32_t)*t;
            break;
        case WASM_OP_RETURN:
            if (s->nframes == bottom)
                return WASM_OK;
            frame = &s->frames[--s->nframes];
            pc = frame->pc;
            inst = frame->inst;
            fp = &s->values[frame->fp];
            s->top = frame->top;
            WASM_RELOAD_MEMORY();
            break;
        case WASM_OP_CALL:
            callee = inst->funcs[*pc++];
            goto call;
        case WASM_OP_CALL_INDIRECT:
            n = *pc++;
            tab = inst->tables[*pc++];
            if (I32(b) >= tab->size)
                WASM_TRAP("undefined element");
            callee = tab->elems[I32(b)];
            if (!callee)
                WASM_TRAP("uninitialized element");
            if (!wasm_same_type(callee, inst->module, n))
                WASM_TRAP("indirect call type mismatch");
        call:
            WASM_CHARGE(1);
            fp_off = (fp - s->values) + a;
            if (s->nframes >= WASM_MAX_FRAMES)
                return WASM_ERR_EXHAUSTED;
            if (s->nframes >= s->frames_size) {
                n = s->frames_size ? s->frames_size * 2 : 64;
                frame = wasm_realloc(s->opaque, s->frames, n * sizeof(*frame));
                if (!frame)
                    return WASM_ERR_OOM;
                s->frames = frame;
                s->frames_size = n;
            }
            frame = &s->frames[s->nframes++];
            frame->pc = pc;
            frame->inst = inst;
            frame->callee = callee;
            frame->fp = fp - s->values;
            frame->top = s->top;
            if (!callee->instance) {
                ret = wasm_host_call(opaque, s, callee, fp_off);
                if (ret != WASM_OK)
                    return ret;
                // wasm code that the host function ran can move the stack
                frame = &s->frames[--s->nframes];
                fp = &s->values[frame->fp];
                WASM_RELOAD_MEMORY();
                break;
            }
            code = wasm_enter(s, callee, fp_off, &ret);
            if (!code)
                return ret;
            inst = callee->instance;
            fp = &s->values[fp_off];
            pc = wasm_code_words(code);
            WASM_RELOAD_MEMORY();
            break;
        case WASM_OP_SELECT:
            n = *pc++;
            fp[a] = I32(n) ? fp[b] : fp[c];
            break;
        case WASM_OP_MEMORY_INIT:
            n = *pc++;
            seg = &inst->module->datas[n];
            len = seg->len;
            if (wasm_is_dropped(inst, inst->module->nelems + n))
                len = 0;
            if ((uint64_t)I32(b) + I32(c) > len ||
                (uint64_t)I32(a) + I32(c) > mem_size) {
                WASM_TRAP("out of bounds memory access");
            }
            if (I32(c)) {
                memcpy(&mem[I32(a)], &inst->module->buf[seg->pos + I32(b)],
                       I32(c));
            }
            WASM_CHARGE(I32(c) >> 10);
            break;
        case WASM_OP_DATA_DROP:
            wasm_drop(inst, inst->module->nelems + *pc++);
            break;
        case WASM_OP_MEMORY_COPY:
            if ((uint64_t)I32(b) + I32(c) > mem_size ||
                (uint64_t)I32(a) + I32(c) > mem_size) {
                WASM_TRAP("out of bounds memory access");
            }
            if (I32(c))
                memmove(&mem[I32(a)], &mem[I32(b)], I32(c));
            WASM_CHARGE(I32(c) >> 10);
            break;
        case WASM_OP_MEMORY_FILL:
            if ((uint64_t)I32(a) + I32(c) > mem_size)
                WASM_TRAP("out of bounds memory access");
            if (I32(c))
                memset(&mem[I32(a)], (uint8_t)I32(b), I32(c));
            WASM_CHARGE(I32(c) >> 10);
            break;
        case WASM_OP_TABLE_INIT:
            n = *pc++;
            seg = &inst->module->elems[n];
            len = wasm_is_dropped(inst, n) ? 0 : seg->len;
            tab = inst->tables[*pc++];
            if ((uint64_t)I32(b) + I32(c) > len ||
                (uint64_t)I32(a) + I32(c) > tab->size) {
                WASM_TRAP("out of bounds table access");
            }
            wasm_table_init(inst, tab, seg, I32(a), I32(b), I32(c));
            // the elements before I32(b) are decoded too
            WASM_CHARGE((I32(b) + I32(c)) >> 4);
            break;
        case WASM_OP_ELEM_DROP:
            wasm_drop(inst, *pc++);
            break;
        case WASM_OP_TABLE_COPY:
            tab = inst->tables[*pc++];
            src = inst->tables[*pc++];
            if ((uint64_t)I32(b) + I32(c) > src->size ||
                (uint64_t)I32(a) + I32(c) > tab->size) {
                WASM_TRAP("out of bounds table access");
            }
            // like memmove(), with reference counting
            if (tab != src || I32(a) <= I32(b)) {
                for (n = 0; n < I32(c); n++)
                    wasm_table_set(tab, I32(a) + n, src->elems[I32(b) + n]);
            } else {
                for (n = I32(c); n-- > 0;)
                    wasm_table_set(tab, I32(a) + n, src->elems[I32(b) + n]);
            }
            WASM_CHARGE(I32(c) >> 4);
            break;
        case WASM_OP_TABLE_GET:
            tab = inst->tables[*pc++];
            if (I32(b) >= tab->size)
                WASM_TRAP("out of bounds table access");
            fp[a].ref = tab->elems[I32(b)];
            break;
        case WASM_OP_TABLE_SET:
            tab = inst->tables[*pc++];
            if (I32(a) >= tab->size)
                WASM_TRAP("out of bounds table access");
            wasm_table_set(tab, I32(a), fp[b].ref);
            break;
        case WASM_OP_TABLE_SIZE:
            I32(a) = inst->tables[*pc++]->size;
            break;
        case WASM_OP_TABLE_GROW:
            tab = inst->tables[*pc++];
            r = wasm_table_grow(tab, I32(c), fp[b].ref);
            I32(a) = (uint32_t)r;
            // realloc() can copy the whole table
            if (r >= 0)
                WASM_CHARGE(tab->size >> 4);
            break;
        case WASM_OP_TABLE_FILL:
            tab = inst->tables[*pc++];
            if ((uint64_t)I32(a) + I32(c) > tab->size)
                WASM_TRAP("out of bounds table access");
            for (n = 0; n < I32(c); n++)
                wasm_table_set(tab, I32(a) + n, fp[b].ref);
            WASM_CHARGE(I32(c) >> 4);
            break;
        case WASM_OP_REF_IS_NULL:
            I32(a) = !fp[b].ref;
            break;
        case WASM_OP_REF_FUNC:
            fp[a].ref = inst->funcs[*pc++];
            break;
        case WASM_OP_GLOBAL_GET:
            fp[a] = inst->globals[*pc++]->value;
            break;
        case WASM_OP_GLOBAL_SET:
            inst->globals[*pc++]->value = fp[a];
            break;
        case WASM_OP_GLOBAL_SET_REF:
            wasm_global_set(inst->globals[*pc++], fp[a]);
            break;
        case 0x28: // i32.load
        case 0x2A: // f32.load
            WASM_ADDR(4);
            I32(a) = wasm_ld32(&mem[ea]);
            break;
        case 0x29: // i64.load
        case 0x2B: // f64.load
            WASM_ADDR(8);
            I64(a) = wasm_ld64(&mem[ea]);
            break;
        case 0x2C: // i32.load8_s
            WASM_ADDR(1);
            I32(a) = (int8_t)mem[ea];
            break;
        case 0x2D: // i32.load8_u
            WASM_ADDR(1);
            I32(a) = mem[ea];
            break;
        case 0x2E: // i32.load16_s
            WASM_ADDR(2);
            I32(a) = (int16_t)wasm_ld16(&mem[ea]);
            break;
        case 0x2F: // i32.load16_u
            WASM_ADDR(2);
            I32(a) = wasm_ld16(&mem[ea]);
            break;
        case 0x30: // i64.load8_s
            WASM_ADDR(1);
            I64(a) = (int8_t)mem[ea];
            break;
        case 0x31: // i64.load8_u
            WASM_ADDR(1);
            I64(a) = mem[ea];
            break;
        case 0x32: // i64.load16_s
            WASM_ADDR(2);
            I64(a) = (int16_t)wasm_ld16(&mem[ea]);
            break;
        case 0x33: // i64.load16_u
            WASM_ADDR(2);
            I64(a) = wasm_ld16(&mem[ea]);
            break;
        case 0x34: // i64.load32_s
            WASM_ADDR(4);
            I64(a) = (int32_t)wasm_ld32(&mem[ea]);
            break;
        case 0x35: // i64.load32_u
            WASM_ADDR(4);
            I64(a) = wasm_ld32(&mem[ea]);
            break;
        case 0x36: // i32.store
        case 0x38: // f32.store
            WASM_ADDR(4);
            wasm_st32(&mem[ea], I32(a));
            break;
        case 0x37: // i64.store
        case 0x39: // f64.store
            WASM_ADDR(8);
            wasm_st64(&mem[ea], I64(a));
            break;
        case 0x3A: // i32.store8
            WASM_ADDR(1);
            mem[ea] = I32(a);
            break;
        case 0x3B: // i32.store16
            WASM_ADDR(2);
            wasm_st16(&mem[ea], I32(a));
            break;
        // not I32(), that is the high half on big-endian
        case 0x3C: // i64.store8
            WASM_ADDR(1);
            mem[ea] = (uint8_t)I64(a);
            break;
        case 0x3D: // i64.store16
            WASM_ADDR(2);
            wasm_st16(&mem[ea], (uint16_t)I64(a));
            break;
        case 0x3E: // i64.store32
            WASM_ADDR(4);
            wasm_st32(&mem[ea], (uint32_t)I64(a));
            break;
        case WASM_OP_MEMORY_SIZE:
            I32(a) = inst->memory->pages;
            break;
        case WASM_OP_MEMORY_GROW:
            r = wasm_memory_grow(inst->memory, I32(b));
            I32(a) = (uint32_t)r;
            if (r >= 0) {
                wasm_memory_grown(opaque, inst->memory);
                // realloc() can copy the whole memory
                WASM_CHARGE(inst->memory->size >> 10);
            }
            WASM_RELOAD_MEMORY();
            break;
        case WASM_OP_CONST32:
            I32(a) = *pc++;
            break;
        case WASM_OP_CONST64:
            I64(a) = pc[0] | (uint64_t)pc[1] << 32;
            pc += 2;
            break;
        case 0x45: I32(a) = I32(b) == 0; break;
        case 0x46: I32(a) = I32(b) == I32(c); break;
        case 0x47: I32(a) = I32(b) != I32(c); break;
        case 0x48: I32(a) = S32(b) < S32(c); break;
        case 0x49: I32(a) = I32(b) < I32(c); break;
        case 0x4A: I32(a) = S32(b) > S32(c); break;
        case 0x4B: I32(a) = I32(b) > I32(c); break;
        case 0x4C: I32(a) = S32(b) <= S32(c); break;
        case 0x4D: I32(a) = I32(b) <= I32(c); break;
        case 0x4E: I32(a) = S32(b) >= S32(c); break;
        case 0x4F: I32(a) = I32(b) >= I32(c); break;
        case 0x50: I32(a) = I64(b) == 0; break;
        case 0x51: I32(a) = I64(b) == I64(c); break;
        case 0x52: I32(a) = I64(b) != I64(c); break;
        case 0x53: I32(a) = S64(b) < S64(c); break;
        case 0x54: I32(a) = I64(b) < I64(c); break;
        case 0x55: I32(a) = S64(b) > S64(c); break;
        case 0x56: I32(a) = I64(b) > I64(c); break;
        case 0x57: I32(a) = S64(b) <= S64(c); break;
        case 0x58: I32(a) = I64(b) <= I64(c); break;
        case 0x59: I32(a) = S64(b) >= S64(c); break;
        case 0x5A: I32(a) = I64(b) >= I64(c); break;
        case 0x5B: I32(a) = F32(b) == F32(c); break;
        case 0x5C: I32(a) = F32(b) != F32(c); break;
        case 0x5D: I32(a) = F32(b) < F32(c); break;
        case 0x5E: I32(a) = F32(b) > F32(c); break;
        case 0x5F: I32(a) = F32(b) <= F32(c); break;
        case 0x60: I32(a) = F32(b) >= F32(c); break;
        case 0x61: I32(a) = F64(b) == F64(c); break;
        case 0x62: I32(a) = F64(b) != F64(c); break;
        case 0x63: I32(a) = F64(b) < F64(c); break;
        case 0x64: I32(a) = F64(b) > F64(c); break;
        case 0x65: I32(a) = F64(b) <= F64(c); break;
        case 0x66: I32(a) = F64(b) >= F64(c); break;
        case 0x67: I32(a) = I32(b) ? clz32(I32(b)) : 32; break;
        case 0x68: I32(a) = I32(b) ? ctz32(I32(b)) : 32; break;
        case 0x69: I32(a) = wasm_popcnt64(I32(b)); break;
        case 0x6A: I32(a) = I32(b) + I32(c); break;
        case 0x6B: I32(a) = I32(b) - I32(c); break;
        case 0x6C: I32(a) = I32(b) * I32(c); break;
        case 0x6D:
            if (I32(c) == 0)
                WASM_TRAP("integer divide by zero");
            if (S32(b) == INT32_MIN && S32(c) == -1)
                WASM_TRAP("integer overflow");
            I32(a) = S32(b) / S32(c);
            break;
        case 0x6E:
            if (I32(c) == 0)
                WASM_TRAP("integer divide by zero");
            I32(a) = I32(b) / I32(c);
            break;
        case 0x6F:
            if (I32(c) == 0)
                WASM_TRAP("integer divide by zero");
            I32(a) = S32(c) == -1 ? 0 : S32(b) % S32(c);
            break;
        case 0x70:
            if (I32(c) == 0)
                WASM_TRAP("integer divide by zero");
            I32(a) = I32(b) % I32(c);
            break;
        case 0x71: I32(a) = I32(b) & I32(c); break;
        case 0x72: I32(a) = I32(b) | I32(c); break;
        case 0x73: I32(a) = I32(b) ^ I32(c); break;
        case 0x74: I32(a) = I32(b) << (I32(c) & 31); break;
        case 0x75: I32(a) = S32(b) >> (I32(c) & 31); break;
        case 0x76: I32(a) = I32(b) >> (I32(c) & 31); break;
        case 0x77: I32(a) = wasm_rotl32(I32(b), I32(c)); break;
        case 0x78: I32(a) = wasm_rotl32(I32(b), -I32(c)); break;
        case 0x79: I64(a) = I64(b) ? clz64(I64(b)) : 64; break;
        case 0x7A: I64(a) = I64(b) ? ctz64(I64(b)) : 64; break;
        case 0x7B: I64(a) = wasm_popcnt64(I64(b)); break;
        case 0x7C: I64(a) = I64(b) + I64(c); break;
        case 0x7D: I64(a) = I64(b) - I64(c); break;
        case 0x7E: I64(a) = I64(b) * I64(c); break;
        case 0x7F:
            if (I64(c) == 0)
                WASM_TRAP("integer divide by zero");
            if (S64(b) == INT64_MIN && S64(c) == -1)
                WASM_TRAP("integer overflow");
            I64(a) = S64(b) / S64(c);
            break;
        case 0x80:
            if (I64(c) == 0)
                WASM_TRAP("integer divide by zero");
            I64(a) = I64(b) / I64(c);
            break;
        case 0x81:
            if (I64(c) == 0)
                WASM_TRAP("integer divide by zero");
            I64(a) = S64(c) == -1 ? 0 : S64(b) % S64(c);
            break;
        case 0x82:
            if (I64(c) == 0)
                WASM_TRAP("integer divide by zero");
            I64(a) = I64(b) % I64(c);
            break;
        case 0x83: I64(a) = I64(b) & I64(c); break;
        case 0x84: I64(a) = I64(b) | I64(c); break;
        case 0x85: I64(a) = I64(b) ^ I64(c); break;
        case 0x86: I64(a) = I64(b) << (I64(c) & 63); break;
        case 0x87: I64(a) = S64(b) >> (I64(c) & 63); break;
        case 0x88: I64(a) = I64(b) >> (I64(c) & 63); break;
        case 0x89: I64(a) = wasm_rotl64(I64(b), I64(c)); break;
        case 0x8A: I64(a) = wasm_rotl64(I64(b), -I64(c)); break;
        case 0x8B: I32(a) = I32(b) & 0x7FFFFFFF; break;
        case 0x8C: I32(a) = I32(b) ^ 0x80000000; break;
        case 0x8D: F32(a) = wasm_ceilf(F32(b)); break;
        case 0x8E: F32(a) = wasm_floorf(F32(b)); break;
        case 0x8F: F32(a) = wasm_truncf(F32(b)); break;
        case 0x90: F32(a) = wasm_nearestf(F32(b)); break;
        case 0x91: F32(a) = sqrtf(F32(b)); break;
        case 0x92: F32(a) = F32(b) + F32(c); break;
        case 0x93: F32(a) = F32(b) - F32(c); break;
        case 0x94: F32(a) = F32(b) * F32(c); break;
        case 0x95: F32(a) = F32(b) / F32(c); break;
        case 0x96: F32(a) = wasm_fminf(F32(b), F32(c)); break;
        case 0x97: F32(a) = wasm_fmaxf(F32(b), F32(c)); break;
        case 0x98:
            I32(a) = (I32(b) & 0x7FFFFFFF) | (I32(c) & 0x80000000);
            break;
        case 0x99: I64(a) = I64(b) & 0x7FFFFFFFFFFFFFFFull; break;
        case 0x9A: I64(a) = I64(b) ^ 0x8000000000000000ull; break;
        case 0x9B: F64(a) = wasm_ceil(F64(b)); break;
        case 0x9C: F64(a) = wasm_floor(F64(b)); break;
        case 0x9D: F64(a) = wasm_trunc(F64(b)); break;
        case 0x9E: F64(a) = wasm_nearest(F64(b)); break;
        case 0x9F: F64(a) = sqrt(F64(b)); break;
        case 0xA0: F64(a) = F64(b) + F64(c); break;
        case 0xA1: F64(a) = F64(b) - F64(c); break;
        case 0xA2: F64(a) = F64(b) * F64(c); break;
        case 0xA3: F64(a) = F64(b) / F64(c); break;
        case 0xA4: F64(a) = wasm_fmin(F64(b), F64(c)); break;
        case 0xA5: F64(a) = wasm_fmax(F64(b), F64(c)); break;
        case 0xA6:
            I64(a) = (I64(b) & 0x7FFFFFFFFFFFFFFFull) |
                     (I64(c) & 0x8000000000000000ull);
            break;
        case 0xA7: I32(a) = (uint32_t)I64(b); break;
        case 0xA8: // i32.trunc_f32_s
        case 0xAA: // i32.trunc_f64_s
            x = op == 0xA8 ? F32(b) : F64(b);
            if (isnan(x))
                WASM_TRAP("invalid conversion to integer");
            if (!(x > -2147483649.0 && x < 2147483648.0))
                WASM_TRAP("integer overflow");
            I32(a) = (int32_t)x;
            break;
        case 0xA9: // i32.trunc_f32_u
        case 0xAB: // i32.trunc_f64_u
            x = op == 0xA9 ? F32(b) : F64(b);
            if (isnan(x))
                WASM_TRAP("invalid conversion to integer");
            if (!(x > -1.0 && x < 4294967296.0))
                WASM_TRAP("integer overflow");
            I32(a) = (uint32_t)x;
            break;
        case 0xAC: I64(a) = S32(b); break;
        case 0xAD: I64(a) = I32(b); break;
        case 0xAE: // i64.trunc_f32_s
        case 0xB0: // i64.trunc_f64_s
            x = op == 0xAE ? F32(b) : F64(b);
            if (isnan(x))
                WASM_TRAP("invalid conversion to integer");
            if (!(x >= -9223372036854775808.0 && x < 9223372036854775808.0))
                WASM_TRAP("integer overflow");
            I64(a) = (int64_t)x;
            break;
        case 0xAF: // i64.trunc_f32_u
        case 0xB1: // i64.trunc_f64_u
            x = op == 0xAF ? F32(b) : F64(b);
            if (isnan(x))
                WASM_TRAP("invalid conversion to integer");
            if (!(x > -1.0 && x < 18446744073709551616.0))
                WASM_TRAP("integer overflow");
            I64(a) = (uint64_t)x;
            break;
        case 0xB2: F32(a) = (float)S32(b); break;
        case 0xB3: F32(a) = (float)I32(b); break;
        case 0xB4: F32(a) = (float)S64(b); break;
        case 0xB5: F32(a) = (float)I64(b); break;
        case 0xB6: F32(a) = (float)F64(b); break;
        case 0xB7: F64(a) = S32(b); break;
        case 0xB8: F64(a) = I32(b); break;
        case 0xB9: F64(a) = (double)S64(b); break;
        case 0xBA: F64(a) = (double)I64(b); break;
        case 0xBB: F64(a) = F32(b); break;
        case 0xBC: // i32.reinterpret_f32
        case 0xBE: // f32.reinterpret_i32
            I32(a) = I32(b);
            break;
        case 0xBD: // i64.reinterpret_f64
        case 0xBF: // f64.reinterpret_i64
            I64(a) = I64(b);
            break;
        case 0xC0: I32(a) = (int8_t)I32(b); break;
        case 0xC1: I32(a) = (int16_t)I32(b); break;
        case 0xC2: I64(a) = (int8_t)I64(b); break;
        case 0xC3: I64(a) = (int16_t)I64(b); break;
        case 0xC4: I64(a) = (int32_t)I64(b); break;
        case WASM_OP_TRUNC_SAT + 0: I32(a) = wasm_sat_i32_s(F32(b)); break;
        case WASM_OP_TRUNC_SAT + 1: I32(a) = wasm_sat_i32_u(F32(b)); break;
        case WASM_OP_TRUNC_SAT + 2: I32(a) = wasm_sat_i32_s(F64(b)); break;
        case WASM_OP_TRUNC_SAT + 3: I32(a) = wasm_sat_i32_u(F64(b)); break;
        case WASM_OP_TRUNC_SAT + 4: I64(a) = wasm_sat_i64_s(F32(b)); break;
        case WASM_OP_TRUNC_SAT + 5: I64(a) = wasm_sat_i64_u(F32(b)); break;
        case WASM_OP_TRUNC_SAT + 6: I64(a) = wasm_sat_i64_s(F64(b)); break;
        case WASM_OP_TRUNC_SAT + 7: I64(a) = wasm_sat_i64_u(F64(b)); break;
        default:
            abort();
        }
    }
}

#undef I32
#undef I64
#undef S32
#undef S64
#undef F32
#undef F64

int wasm_call(WasmStack *s, WasmFunction *f, uint32_t base,
              char (*errmsg)[WASM_ERRMSG_SIZE], void *opaque)
{
    uint32_t top, nframes;
    const char *trap;
    int ret;

    **errmsg = '\0';
    top = s->top;
    nframes = s->nframes;
    trap = "";
    if (f->instance) {
        ret = wasm_execute(s, f, base, opaque, &trap);
    } else {
        ret = wasm_host_call(opaque, s, f, base);
    }
    s->top = top;
    s->nframes = nframes;
    if (ret != WASM_OK)
        wasm_errmsg(errmsg, ret, trap);
    return ret;
}

static uint32_t wasm_seg_offset(WasmInstance *inst, const WasmSegment *seg)
{
    if (seg->opcode == 0x23) // global.get
        return inst->globals[seg->offset]->value.i32;
    return seg->offset;
}

static WasmValue wasm_eval(WasmInstance *inst, const WasmConstExpr *e,
                           uint8_t type)
{
    WasmValue v;

    if (e->opcode == 0x23) // global.get
        return inst->globals[e->value]->value;
    v.i64 = 0;
    if (e->opcode == 0xD2) // ref.func
        v.ref = inst->funcs[e->value];
    if (e->opcode == 0xD0 || e->opcode == 0xD2) // ref.null, ref.func
        return v;
    if (type == WASM_TYPE_I32 || type == WASM_TYPE_F32) {
        v.i32 = (uint32_t)e->value;
    } else {
        v.i64 = e->value;
    }
    return v;
}

static bool wasm_limits_match(uint32_t min, uint64_t max,
                              const WasmLimits *want)
{
    return min >= want->min && max <= want->max;
}

static int wasm_link(WasmInstance *inst, const WasmExtern *imports,
                     char (*errmsg)[WASM_ERRMSG_SIZE])
{
    char module[48], name[48];
    const WasmImport *imp;
    const WasmExtern *ext;
    WasmModule *m;
    WasmGlobal *g;
    uint32_t i;

    m = inst->module;
    for (i = 0; i < m->nimports; i++) {
        imp = &m->imports[i];
        ext = &imports[i];
        if (ext->kind != imp->kind)
            goto fail;
        switch (imp->kind) {
        case WASM_EXTERN_FUNC:
            if (!wasm_same_type(ext->u.func, m, m->func_types[imp->index]))
                goto fail;
            inst->funcs[imp->index] = ext->u.func;
            break;
        case WASM_EXTERN_TABLE:
            if (ext->u.table->type != m->tables[imp->index].type ||
                !wasm_limits_match(ext->u.table->size, ext->u.table->max,
                                   &m->tables[imp->index].limits)) {
                goto fail;
            }
            inst->tables[imp->index] = ext->u.table;
            ext->u.table->ref_count++;
            break;
        case WASM_EXTERN_MEMORY:
            if (!wasm_limits_match(ext->u.memory->pages,
                                   ext->u.memory->max_pages, &m->memory)) {
                goto fail;
            }
            inst->memory = ext->u.memory;
            inst->memory->ref_count++;
            break;
        case WASM_EXTERN_GLOBAL:
            g = ext->u.global;
            if (g->type != m->globals[imp->index].type ||
                g->mut != m->globals[imp->index].mut) {
                goto fail;
            }
            inst->globals[imp->index] = g;
            g->ref_count++;
            break;
        }
    }
    return WASM_OK;
 fail:
    wasm_escape_name(module, sizeof(module),
                     (const char *)&m->buf[imp->module], imp->module_len);
    wasm_escape_name(name, sizeof(name), (const char *)&m->buf[imp->name],
                     imp->name_len);
    snprintf(*errmsg, sizeof(*errmsg), "incompatible import type for %s.%s",
             module, name);
    return WASM_ERR_LINK;
}

// Segments are written in order, the first one that doesn't fit traps.
// Active and declarative segments are dropped afterwards.
static int wasm_write_segments(WasmInstance *inst,
                               char (*errmsg)[WASM_ERRMSG_SIZE])
{
    const WasmSegment *seg;
    WasmModule *m;
    uint32_t i, off;

    m = inst->module;
    for (i = 0; i < m->nelems; i++) {
        seg = &m->elems[i];
        if (seg->opcode == WASM_SEG_PASSIVE)
            continue;
        if (seg->opcode != WASM_SEG_DECLARATIVE) {
            off = wasm_seg_offset(inst, seg);
            if ((uint64_t)off + seg->len > inst->tables[seg->table]->size) {
                return wasm_errmsg(errmsg, WASM_ERR_TRAP,
                                   "out of bounds table access");
            }
            wasm_table_init(inst, inst->tables[seg->table], seg, off, 0,
                            seg->len);
        }
        wasm_drop(inst, i);
    }
    for (i = 0; i < m->ndatas; i++) {
        seg = &m->datas[i];
        if (seg->opcode == WASM_SEG_PASSIVE)
            continue;
        off = wasm_seg_offset(inst, seg);
        if ((uint64_t)off + seg->len > inst->memory->size) {
            return wasm_errmsg(errmsg, WASM_ERR_TRAP,
                               "out of bounds memory access");
        }
        if (seg->len)
            memcpy(&inst->memory->data[off], &m->buf[seg->pos], seg->len);
        wasm_drop(inst, m->nelems + i);
    }
    return WASM_OK;
}

int wasm_instance_new(WasmInstance **pinst, WasmModule *m,
                      const WasmExtern *imports, void *user,
                      char (*errmsg)[WASM_ERRMSG_SIZE])
{
    const WasmGlobalType *gt;
    const WasmTableType *tt;
    const WasmFuncType *ft;
    WasmInstance *inst;
    WasmFunction *f;
    uint32_t i, n;
    WasmValue v;
    int ret;

    *pinst = NULL;
    **errmsg = '\0';
    inst = wasm_mallocz(m->opaque, sizeof(*inst));
    if (!inst)
        goto oom;
    inst->module = m;
    m->ref_count++;
    n = m->nfuncs - m->nfunc_imports;
    if (m->nfuncs) {
        inst->funcs = wasm_realloc(m->opaque, NULL,
                                   m->nfuncs * sizeof(*inst->funcs));
        if (!inst->funcs)
            goto oom;
    }
    if (n) {
        inst->defined = wasm_realloc(m->opaque, NULL,
                                     n * sizeof(*inst->defined));
        if (!inst->defined)
            goto oom;
    }
    if (m->nglobals) {
        inst->globals = wasm_mallocz(m->opaque,
                                     m->nglobals * sizeof(*inst->globals));
        if (!inst->globals)
            goto oom;
    }
    if (m->ntables) {
        inst->tables = wasm_mallocz(m->opaque,
                                    m->ntables * sizeof(*inst->tables));
        if (!inst->tables)
            goto oom;
    }
    ret = wasm_link(inst, imports, errmsg);
    if (ret != WASM_OK)
        goto fail;
    for (i = 0; i < n; i++) {
        f = &inst->defined[i];
        ft = &m->types[m->func_types[m->nfunc_imports + i]];
        f->instance = inst;
        f->user = user;
        f->types = &m->type_pool[ft->types];
        f->index = m->nfunc_imports + i;
        f->nparams = ft->nparams;
        f->nresults = ft->nresults;
        inst->funcs[f->index] = f;
    }
    for (i = m->ntable_imports; i < m->ntables; i++) {
        tt = &m->tables[i];
        inst->tables[i] = wasm_table_new(tt->type, tt->limits.min,
                                         tt->limits.max, m->opaque);
        if (!inst->tables[i])
            goto oom;
    }
    if (m->has_memory && !m->memory_imported) {
        inst->memory = wasm_memory_new(m->memory.min, m->memory.max,
                                       m->opaque);
        if (!inst->memory)
            goto oom;
    }
    for (i = m->nglobal_imports; i < m->nglobals; i++) {
        gt = &m->globals[i];
        v = wasm_eval(inst, &m->global_inits[i - m->nglobal_imports],
                      gt->type);
        inst->globals[i] = wasm_global_new(gt->type, gt->mut, v, m->opaque);
        if (!inst->globals[i])
            goto oom;
    }
    n = m->nelems + m->ndatas;
    if (n) {
        inst->dropped = wasm_mallocz(m->opaque, (n + 7) / 8);
        if (!inst->dropped)
            goto oom;
    }
    *pinst = inst;
    return WASM_OK;
 oom:
    ret = wasm_errmsg(errmsg, WASM_ERR_OOM, NULL);
 fail:
    wasm_instance_free(inst);
    return ret;
}

int wasm_instance_start(WasmInstance *inst, WasmStack *s,
                        char (*errmsg)[WASM_ERRMSG_SIZE], void *opaque)
{
    int ret;

    **errmsg = '\0';
    ret = wasm_write_segments(inst, errmsg);
    if (ret != WASM_OK)
        return ret;
    if (!inst->module->has_start)
        return WASM_OK;
    return wasm_call(s, inst->funcs[inst->module->start], s->top, errmsg,
                     opaque);
}

void wasm_instance_clear(WasmInstance *inst)
{
    WasmModule *m;
    uint32_t i;

    m = inst->module;
    if (inst->globals) {
        for (i = 0; i < m->nglobals; i++)
            wasm_global_unref(inst->globals[i]);
    }
    if (inst->tables) {
        for (i = 0; i < m->ntables; i++)
            wasm_table_unref(inst->tables[i]);
    }
    wasm_memory_unref(inst->memory);
    wasm_free(m->opaque, inst->tables);
    wasm_free(m->opaque, inst->globals);
    inst->tables = NULL;
    inst->globals = NULL;
    inst->memory = NULL;
}

void wasm_instance_free(WasmInstance *inst)
{
    WasmModule *m;

    if (!inst)
        return;
    wasm_instance_clear(inst);
    m = inst->module;
    wasm_free(m->opaque, inst->dropped);
    wasm_free(m->opaque, inst->defined);
    wasm_free(m->opaque, inst->funcs);
    wasm_free(m->opaque, inst);
    wasm_module_unref(m);
}

void wasm_instance_export(WasmInstance *inst, uint32_t i, WasmExtern *e)
{
    const WasmExport *exp;

    exp = &inst->module->exports[i];
    e->kind = exp->kind;
    switch (exp->kind) {
    case WASM_EXTERN_FUNC:
        e->u.func = inst->funcs[exp->index];
        break;
    case WASM_EXTERN_TABLE:
        e->u.table = inst->tables[exp->index];
        break;
    case WASM_EXTERN_MEMORY:
        e->u.memory = inst->memory;
        break;
    case WASM_EXTERN_GLOBAL:
        e->u.global = inst->globals[exp->index];
        break;
    }
}

uint32_t wasm_instance_table_count(WasmInstance *inst)
{
    return inst->module->ntables;
}

WasmTable *wasm_instance_table(WasmInstance *inst, uint32_t i)
{
    return inst->tables[i];
}

uint32_t wasm_instance_global_count(WasmInstance *inst)
{
    return inst->module->nglobals;
}

WasmGlobal *wasm_instance_global(WasmInstance *inst, uint32_t i)
{
    return inst->globals[i];
}

bool wasm_module_custom_section(const WasmModule *m, uint32_t *pos,
                                WasmCustomSection *cs)
{
    const uint8_t *p, *end, *next;
    uint32_t len;
    uint8_t id;

    p = &m->buf[*pos ? *pos : 8];
    end = &m->buf[m->len];
    while (p < end) {
        id = *p++;
        len = wasm_get_u32(&p);
        next = p + len;
        if (id == 0) {
            cs->name_len = wasm_get_u32(&p);
            cs->name = (const char *)p;
            p += cs->name_len;
            cs->data = p;
            cs->len = next - p;
            *pos = next - m->buf;
            return true;
        }
        p = next;
    }
    *pos = m->len;
    return false;
}

int wasm_module_new(WasmModule **pmodule, const uint8_t *buf, size_t len,
                    char (*errmsg)[WASM_ERRMSG_SIZE], void *opaque)
{
    WasmParser s_s, *s = &s_s;
    WasmModule *m;

    *pmodule = NULL;
    **errmsg = '\0';
    if (len > WASM_MAX_MODULE_SIZE)
        return wasm_errmsg(errmsg, WASM_ERR_COMPILE, "module too large");
    m = wasm_mallocz(opaque, sizeof(*m));
    if (!m)
        return wasm_errmsg(errmsg, WASM_ERR_OOM, NULL);
    m->opaque = opaque;
    m->ref_count = 1;
    memset(s, 0, sizeof(*s));
    s->m = m;
    s->errmsg = errmsg;
    s->ret = WASM_OK;
    // at least one byte so that |s->p| and |s->end| are never NULL
    m->buf = wasm_resize(s, NULL, len ? len : 1, 1);
    m->len = len;
    if (m->buf) {
        if (len)
            memcpy(m->buf, buf, len);
        s->p = m->buf;
        s->end = m->buf + len;
        wasm_parse_module(s);
    }
    if (s->ret == WASM_OK) {
        m->codes = wasm_alloc(s, m->nfuncs - m->nfunc_imports,
                              sizeof(*m->codes));
    }
    wasm_free(opaque, s->vals);
    wasm_free(opaque, s->ctrls);
    wasm_free(opaque, s->locals);
    wasm_free(opaque, s->declared);
    if (s->ret != WASM_OK) {
        wasm_module_unref(m);
        return s->ret;
    }
    *pmodule = m;
    return WASM_OK;
}

void wasm_module_unref(WasmModule *m)
{
    void *opaque;
    uint32_t i;

    if (!m || --m->ref_count > 0)
        return;
    opaque = m->opaque;
    if (m->codes) {
        for (i = 0; i < m->nfuncs - m->nfunc_imports; i++)
            wasm_free(opaque, m->codes[i]);
    }
    wasm_free(opaque, m->codes);
    wasm_free(opaque, m->buf);
    wasm_free(opaque, m->type_pool);
    wasm_free(opaque, m->types);
    wasm_free(opaque, m->imports);
    wasm_free(opaque, m->func_types);
    wasm_free(opaque, m->funcs);
    wasm_free(opaque, m->globals);
    wasm_free(opaque, m->global_inits);
    wasm_free(opaque, m->exports);
    wasm_free(opaque, m->elems);
    wasm_free(opaque, m->datas);
    wasm_free(opaque, m->tables);
    wasm_free(opaque, m);
}

#else
// ISO C forbids an empty translation unit
typedef int WasmDisabled;
#endif // QJS_ENABLE_WASM
