// make fuzz-wasm
#include "quickjs.h"
#include "quickjs.c"
#include "cutils.h"
#include "libregexp.c"
#include "libunicode.c"
#include "dtoa.c"
#include "quickjs-wasm.c"

#include <stdint.h>
#include <stdlib.h>

static int steps;

static int interrupt_handler(JSContext *ctx, void *opaque)
{
    return ++steps > 100;
}

// Goes through the JS API to cover the glue in quickjs.c. |itypes| and
// |etypes| describe the imports and exports, see describe().
static const char fuzz_js[] =
    "(function(buf, itypes, etypes, gc) {\n"
    "    const m = new WebAssembly.Module(buf)\n"
    "    const names = {i: 'i32', I: 'i64', f: 'f32', F: 'f64',\n"
    "                   r: 'anyfunc', e: 'externref'}\n"
    "    const funcs = []\n"
    "    let n = 0, depth = 0\n"
    "    const value = t => {\n"
    "        n++\n"
    "        switch (t) {\n"
    "        case 'i': return n % 3 ? n : -n\n"
    "        case 'I': return BigInt(n)\n"
    "        case 'f':\n"
    "        case 'F': return n % 5 ? n / 3 : NaN\n"
    "        case 'e': return n % 2 ? {n} : 's' + n\n"
    "        }\n"
    "        return n % 2 ? null : funcs[n % funcs.length] || null\n"
    "    }\n"
    "    const values = ts => Array.from(ts, value)\n"
    "    const host = results => () => {\n"
    "        n++\n"
    "        if (n % 7 === 0)\n"
    "            throw Error('host')\n"
    "        if (n % 5 === 0)\n"
    "            gc()\n"
    "        if (n % 3 === 0 && funcs.length && depth < 3) {\n"
    "            depth++\n"
    "            try { funcs[n % funcs.length]() } catch {}\n"
    "            depth--\n"
    "        }\n"
    "        return results.length === 1 ? value(results) : values(results)\n"
    "    }\n"
    "    const imports = {}\n"
    "    WebAssembly.Module.imports(m).forEach(({module, name}, i) => {\n"
    "        const [kind, a, b, c] = itypes[i].split(':')\n"
    "        const maximum = c ? +c : undefined\n"
    "        let v\n"
    "        if (kind === 'f') {\n"
    "            v = host(b)\n"
    "        } else if (kind === 't') {\n"
    "            v = new WebAssembly.Table({element: names[a], initial: +b,\n"
    "                                       maximum})\n"
    "        } else if (kind === 'm') {\n"
    "            v = new WebAssembly.Memory({initial: +b, maximum})\n"
    "        } else {\n"
    "            v = new WebAssembly.Global({value: names[a], mutable: !!+b},\n"
    "                                       value(a))\n"
    "        }\n"
    "        if (!imports[module])\n"
    "            imports[module] = {}\n"
    "        imports[module][name] = v\n"
    "    })\n"
    "    const e = new WebAssembly.Instance(m, imports).exports\n"
    "    const exports = WebAssembly.Module.exports(m)\n"
    "    exports.forEach(({name}, i) => {\n"
    "        if (etypes[i][0] === 'f')\n"
    "            funcs.push(e[name])\n"
    "    })\n"
    "    exports.forEach(({name}, i) => {\n"
    "        const [kind, a, b] = etypes[i].split(':')\n"
    "        const x = e[name]\n"
    "        if (kind === 'f') {\n"
    "            try { x() } catch {}\n"
    "            try { x(...values(a)) } catch {}\n"
    "            try { x(...values(a)) } catch {}\n"
    "        } else if (kind === 't') {\n"
    "            try { x.set(0, x.get(0)) } catch {}\n"
    "            try { x.set(0, value(a)) } catch {}\n"
    "            try { x.grow(1, value(a)) } catch {}\n"
    "            try { x.get(x.length - 1) } catch {}\n"
    "        } else if (kind === 'm') {\n"
    "            try { new Uint8Array(x.buffer)[0] = n } catch {}\n"
    "            try { x.grow(1) } catch {}\n"
    "            try { new Uint8Array(x.buffer).fill(n, -8) } catch {}\n"
    "        } else {\n"
    "            try { x.value = x.value } catch {}\n"
    "            try { x.value = value(a) } catch {}\n"
    "        }\n"
    "    })\n"
    "    for (const f of funcs) {\n"
    "        try { f() } catch {}\n"
    "    }\n"
    "})\n";

static JSValue fuzz_gc(JSContext *ctx, JSValueConst this_val, int argc,
                       JSValueConst *argv)
{
    JS_RunGC(ctx->rt);
    return JS_UNDEFINED;
}

static char type_char(uint8_t type)
{
    switch (type) {
    case WASM_TYPE_I32:
        return 'i';
    case WASM_TYPE_I64:
        return 'I';
    case WASM_TYPE_F32:
        return 'f';
    case WASM_TYPE_F64:
        return 'F';
    case WASM_TYPE_FUNCREF:
        return 'r';
    default:
        return 'e';
    }
}

// The JS API has no way to ask for types. Each import or export is a
// string: "f:params:results" with a character per type, "t:type:min:max",
// "m::min:max" or "g:type:mut". No maximum is the empty string.
static JSValue describe(JSContext *ctx, const WasmModule *m, bool imports)
{
    char buf[WASM_MAX_PARAMS + WASM_MAX_RESULTS + 64];
    WasmExternDesc d;
    uint32_t i, j, n;
    JSValue arr;
    size_t len;

    arr = JS_NewArray(ctx);
    if (JS_IsException(arr))
        exit(1);
    n = imports ? wasm_module_import_count(m) : wasm_module_export_count(m);
    for (i = 0; i < n; i++) {
        if (imports) {
            wasm_module_import(m, i, &d);
        } else {
            wasm_module_export(m, i, &d);
        }
        len = 0;
        switch (d.kind) {
        case WASM_EXTERN_FUNC:
            buf[len++] = 'f';
            buf[len++] = ':';
            for (j = 0; j < (uint32_t)d.nparams + d.nresults; j++) {
                if (j == d.nparams)
                    buf[len++] = ':';
                buf[len++] = type_char(d.types[j]);
            }
            if (j == d.nparams)
                buf[len++] = ':';
            break;
        case WASM_EXTERN_GLOBAL:
            len = snprintf(buf, sizeof(buf), "g:%c:%d", type_char(d.type),
                           d.mut);
            break;
        case WASM_EXTERN_TABLE:
            len = snprintf(buf, sizeof(buf), "t:%c:%u:", type_char(d.type),
                           d.min);
            break;
        default:
            len = snprintf(buf, sizeof(buf), "m::%u:", d.min);
            break;
        }
        if (d.kind == WASM_EXTERN_TABLE || d.kind == WASM_EXTERN_MEMORY) {
            if (d.max != UINT64_MAX) {
                len += snprintf(&buf[len], sizeof(buf) - len, "%u",
                                (unsigned)d.max);
            }
        }
        if (JS_SetPropertyUint32(ctx, arr, i,
                                 JS_NewStringLen(ctx, buf, len)) < 0) {
            exit(1);
        }
    }
    return arr;
}

int LLVMFuzzerTestOneInput(const uint8_t *buf, size_t len)
{
    static JSRuntime *rt;
    static JSContext *ctx;
    static JSValue fn, gc;
    char msg[WASM_ERRMSG_SIZE];
    JSValue argv[4], ret;
    WasmModule *m;
    int i;

    if (!rt) {
        rt = JS_NewRuntime();
        if (!rt)
            exit(1);
        JS_SetMemoryLimit(rt, 64 << 20);
        JS_SetInterruptHandler(rt, interrupt_handler, NULL);
        ctx = JS_NewContext(rt);
        if (!ctx || JS_AddIntrinsicWebAssembly(ctx))
            exit(1);
        fn = JS_Eval(ctx, fuzz_js, sizeof(fuzz_js) - 1, "<fuzz>", 0);
        gc = JS_NewCFunction(ctx, fuzz_gc, "gc", 0);
        if (JS_IsException(fn) || JS_IsException(gc))
            exit(1);
    }
    // skip the JS round trip for modules that don't validate
    if (WASM_OK != wasm_module_new(&m, buf, len, &msg, rt))
        return 0;
    argv[0] = JS_NewArrayBufferCopy(ctx, buf, len);
    if (JS_IsException(argv[0]))
        exit(1);
    argv[1] = describe(ctx, m, /*imports*/true);
    argv[2] = describe(ctx, m, /*imports*/false);
    argv[3] = JS_DupValue(ctx, gc);
    wasm_module_unref(m);
    steps = 0;
    ret = JS_Call(ctx, fn, JS_UNDEFINED, countof(argv), vc(argv));
    JS_FreeValue(ctx, ret);
    for (i = 0; i < countof(argv); i++)
        JS_FreeValue(ctx, argv[i]);
    JS_FreeValue(ctx, JS_GetException(ctx));
    JS_RunGC(rt);
    return 0;
}
