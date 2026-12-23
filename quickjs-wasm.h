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

#ifndef QUICKJS_WASM_H
#define QUICKJS_WASM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WASM_OK                 0
#define WASM_ERR_OOM            (-1)
#define WASM_ERR_COMPILE        (-2) // malformed or invalid module
#define WASM_ERR_LINK           (-3) // imports don't match, segment doesn't fit
#define WASM_ERR_TRAP           (-4)
#define WASM_ERR_EXHAUSTED      (-5) // call stack exhausted
#define WASM_ERR_HOST           (-6) // host function failed
#define WASM_ERR_INTERRUPTED    (-7)

#define WASM_ERRMSG_SIZE        128

#define WASM_TYPE_EXTERNREF     0x6F
#define WASM_TYPE_FUNCREF       0x70
#define WASM_TYPE_F64           0x7C
#define WASM_TYPE_F32           0x7D
#define WASM_TYPE_I64           0x7E
#define WASM_TYPE_I32           0x7F

#define WASM_EXTERN_FUNC        0
#define WASM_EXTERN_TABLE       1
#define WASM_EXTERN_MEMORY      2
#define WASM_EXTERN_GLOBAL      3

#define WASM_PAGE_SIZE          65536
#define WASM_MAX_PAGES          65536
#define WASM_MAX_TABLE_SIZE     10000000

static inline bool wasm_is_reftype(uint8_t t)
{
    return t == WASM_TYPE_FUNCREF || t == WASM_TYPE_EXTERNREF;
}

typedef struct WasmModule WasmModule;
typedef struct WasmInstance WasmInstance;
typedef struct WasmFunction WasmFunction;

typedef union WasmValue {
    uint32_t i32;
    uint64_t i64;
    float f32;
    double f64;
    // funcref: a WasmFunction, externref: the embedder's; NULL is null
    void *ref;
} WasmValue;

struct WasmFunction {
    WasmInstance *instance;     // NULL for host functions
    void *user;                 // the embedder's
    const uint8_t *types;       // params, then results
    uint32_t index;             // index in the instance's function space
    uint16_t nparams;
    uint16_t nresults;
};

// Memories, tables and globals are reference counted because instances
// share them through imports and exports.
typedef struct WasmMemory {
    uint8_t *data;
    uint64_t size;              // in bytes
    uint64_t max_pages;         // UINT64_MAX when there is no maximum
    uint32_t pages;
    int ref_count;
    void *opaque;
    void *user;                 // the embedder's
} WasmMemory;

// Tables and globals hold a reference, see wasm_ref_dup(), to the refs
// in them.
typedef struct WasmTable {
    void **elems;
    uint64_t max;               // UINT64_MAX when there is no maximum
    void *opaque;
    void *user;                 // the embedder's
    uint32_t size;
    int ref_count;
    uint8_t type;               // WASM_TYPE_FUNCREF or WASM_TYPE_EXTERNREF
} WasmTable;

typedef struct WasmGlobal {
    WasmValue value;
    void *opaque;
    void *user;                 // the embedder's
    int ref_count;
    uint8_t type;
    bool mut;
} WasmGlobal;

typedef struct WasmFrame {
    const uint32_t *pc;         // where the caller continues
    WasmInstance *inst;         // the caller's
    WasmFunction *callee;
    uint32_t fp;                // the caller's
    uint32_t top;               // the caller's
} WasmFrame;

// The values and frames of running code. Nested calls share it. Zero
// initialize it, then set |opaque|.
typedef struct WasmStack {
    WasmValue *values;
    WasmFrame *frames;
    uint32_t size;              // of |values|
    uint32_t top;               // values in use
    uint32_t frames_size;
    uint32_t nframes;
    void *opaque;               // for wasm_realloc()
} WasmStack;

typedef struct WasmExtern {
    union {
        WasmFunction *func;
        WasmTable *table;
        WasmMemory *memory;
        WasmGlobal *global;
    } u;
    uint8_t kind;
} WasmExtern;

typedef struct WasmExternDesc {
    const char *module;         // imports only; names are not NUL-terminated
    const char *name;
    const uint8_t *types;       // functions: params, then results
    uint64_t max;               // UINT64_MAX when there is no maximum
    uint32_t min;               // tables and memories
    uint32_t module_len;
    uint32_t name_len;
    uint16_t nparams;
    uint16_t nresults;
    uint8_t kind;
    uint8_t type;               // globals; tables: the element type
    bool mut;                   // globals
} WasmExternDesc;

typedef struct WasmCustomSection {
    const char *name;           // not NUL-terminated
    const uint8_t *data;
    uint32_t name_len;
    uint32_t len;
} WasmCustomSection;

// |errmsg| receives a message when the result is not WASM_OK.
// The module makes a private copy of |buf|.
int wasm_module_new(WasmModule **pmodule, const uint8_t *buf, size_t len,
                    char (*errmsg)[WASM_ERRMSG_SIZE], void *opaque);
void wasm_module_unref(WasmModule *m);
uint32_t wasm_module_func_count(const WasmModule *m); // imports included
uint32_t wasm_module_import_count(const WasmModule *m);
void wasm_module_import(const WasmModule *m, uint32_t i, WasmExternDesc *d);
uint32_t wasm_module_export_count(const WasmModule *m);
void wasm_module_export(const WasmModule *m, uint32_t i, WasmExternDesc *d);
// Iterates over the custom sections, |*pos| must be zero initially.
bool wasm_module_custom_section(const WasmModule *m, uint32_t *pos,
                                WasmCustomSection *cs);
// Copies a name to |buf| for use in a message, control characters as
// \xNN. Cuts it short when it doesn't fit.
void wasm_escape_name(char *buf, size_t size, const char *name, uint32_t len);

WasmMemory *wasm_memory_new(uint32_t pages, uint64_t max_pages, void *opaque);
int64_t wasm_memory_grow(WasmMemory *mem, uint32_t delta); // -1 on failure
void wasm_memory_unref(WasmMemory *mem);
WasmTable *wasm_table_new(uint8_t type, uint32_t size, uint64_t max,
                          void *opaque);
int64_t wasm_table_grow(WasmTable *tab, uint32_t delta, void *init);
void wasm_table_set(WasmTable *tab, uint32_t i, void *ref);
void wasm_table_unref(WasmTable *tab);
WasmGlobal *wasm_global_new(uint8_t type, bool mut, WasmValue value,
                            void *opaque);
void wasm_global_set(WasmGlobal *g, WasmValue value);
void wasm_global_unref(WasmGlobal *g);

// |imports| has an entry for every import of |m|, in order. The instance
// holds a reference to |m|. |user| becomes the user field of the
// instance's functions.
int wasm_instance_new(WasmInstance **pinst, WasmModule *m,
                      const WasmExtern *imports, void *user,
                      char (*errmsg)[WASM_ERRMSG_SIZE]);
// Writes the segments and runs the start function, if any. The instance
// stays usable when it traps because tables may already refer to its
// functions. |opaque| is passed to the callbacks below.
int wasm_instance_start(WasmInstance *inst, WasmStack *s,
                        char (*errmsg)[WASM_ERRMSG_SIZE], void *opaque);
// Drops the references to the memory, tables and globals, and with them
// to the refs in those. The functions stay valid until the instance is
// freed, which is all that can be done with it afterwards.
void wasm_instance_clear(WasmInstance *inst);
void wasm_instance_free(WasmInstance *inst);
void wasm_instance_export(WasmInstance *inst, uint32_t i, WasmExtern *e);
uint32_t wasm_instance_table_count(WasmInstance *inst);
WasmTable *wasm_instance_table(WasmInstance *inst, uint32_t i);
uint32_t wasm_instance_global_count(WasmInstance *inst);
WasmGlobal *wasm_instance_global(WasmInstance *inst, uint32_t i);

// Makes room for |n| more values. Restore |s->top| to drop them again.
// Returns WASM_OK, WASM_ERR_EXHAUSTED or WASM_ERR_OOM.
int wasm_stack_alloc(WasmStack *s, uint32_t n);
// Only when no code is running.
void wasm_stack_free(WasmStack *s);

// |s->values[base]| and up hold the parameters on entry and the results
// on return: max(nparams, nresults) values from wasm_stack_alloc().
int wasm_call(WasmStack *s, WasmFunction *f, uint32_t base,
              char (*errmsg)[WASM_ERRMSG_SIZE], void *opaque);

// Provided by the embedder. Must behave like realloc(), except that a
// |size| of zero frees |ptr| and returns NULL.
void *wasm_realloc(void *opaque, void *ptr, size_t size);
// Calls a host function. |s->values[base]| and up hold the parameters on
// entry and must hold the results on return. |s->values| moves when the
// host function runs code that grows the stack. Returns WASM_OK or
// another WASM_ERR_* code.
int wasm_host_call(void *opaque, WasmStack *s, WasmFunction *f, uint32_t base);
// Returns true when execution should stop.
bool wasm_interrupted(void *opaque);
// Called after memory.grow succeeds. |mem->data| may have moved.
void wasm_memory_grown(void *opaque, WasmMemory *mem);
// Take and drop a reference to a non-null ref of |type|. |opaque| is the
// one of the table or global. Refs on a stack are not counted: a ref must
// not go away while it is a value below |top| or the callee of a frame.
void wasm_ref_dup(void *opaque, uint8_t type, void *ref);
void wasm_ref_free(void *opaque, uint8_t type, void *ref);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // QUICKJS_WASM_H
