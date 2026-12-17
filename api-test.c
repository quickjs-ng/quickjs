#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__unix__) || defined(__APPLE__)
#include <sys/mman.h>
#endif
#include "quickjs.h"
#include "quickjs-libc.h"
#include "cutils.h"

static JSRuntime *new_runtime(void)
{
    JSRuntime *rt = JS_NewRuntime();

    if (rt)
        JS_SetDumpFlags(rt, JS_ABORT_ON_LEAKS);
    return rt;
}

static JSValue eval(JSContext *ctx, const char *code)
{
    return JS_Eval(ctx, code, strlen(code), "<input>", JS_EVAL_TYPE_GLOBAL);
}

static JSValue cfunc_callback(JSContext *ctx, JSValueConst this_val,
                              int argc, JSValueConst *argv)
{
    return JS_ThrowTypeError(ctx, "from cfunc");
}

static JSValue cfuncdata_callback(JSContext *ctx, JSValueConst this_val,
                                  int argc, JSValueConst *argv,
                                  int magic, JSValueConst *func_data)
{
    return JS_ThrowTypeError(ctx, "from cfuncdata");
}

static JSValue cclosure_callback(JSContext *ctx, JSValueConst this_val,
                                 int argc, JSValueConst *argv,
                                 int magic, void *func_data)
{
  return JS_ThrowTypeError(ctx, "from cclosure");
}

static bool closure_finalized = false;

static void cclosure_opaque_finalize(void *opaque)
{
    if ((intptr_t)opaque == 12)
        closure_finalized = true;
}

static void cfunctions(void)
{
    uint32_t length;
    const char *s;
    JSValue ret, stack;

    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue cfunc = JS_NewCFunction(ctx, cfunc_callback, "cfunc", 42);
    JSValue cfuncdata =
        JS_NewCFunctionData2(ctx, cfuncdata_callback, "cfuncdata",
                             /*length*/1337, /*magic*/0, /*data_len*/0, NULL);
    JSValue cclosure =
        JS_NewCClosure(ctx, cclosure_callback, "cclosure", cclosure_opaque_finalize,
                       /*length*/0xC0DE, /*magic*/11, /*opaque*/(void*)12);
    JSValue global = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, global, "cfunc", cfunc);
    JS_SetPropertyStr(ctx, global, "cfuncdata", cfuncdata);
    JS_SetPropertyStr(ctx, global, "cclosure", cclosure);
    JS_FreeValue(ctx, global);

    ret = eval(ctx, "cfunc.name");
    assert(!JS_IsException(ret));
    assert(JS_IsString(ret));
    s = JS_ToCString(ctx, ret);
    JS_FreeValue(ctx, ret);
    assert(s);
    assert(!strcmp(s, "cfunc"));
    JS_FreeCString(ctx, s);
    ret = eval(ctx, "cfunc.length");
    assert(!JS_IsException(ret));
    assert(JS_IsNumber(ret));
    assert(0 == JS_ToUint32(ctx, &length, ret));
    assert(length == 42);

    ret = eval(ctx, "cfuncdata.name");
    assert(!JS_IsException(ret));
    assert(JS_IsString(ret));
    s = JS_ToCString(ctx, ret);
    JS_FreeValue(ctx, ret);
    assert(s);
    assert(!strcmp(s, "cfuncdata"));
    JS_FreeCString(ctx, s);
    ret = eval(ctx, "cfuncdata.length");
    assert(!JS_IsException(ret));
    assert(JS_IsNumber(ret));
    assert(0 == JS_ToUint32(ctx, &length, ret));
    assert(length == 1337);

    ret = eval(ctx, "cclosure.name");
    assert(!JS_IsException(ret));
    assert(JS_IsString(ret));
    s = JS_ToCString(ctx, ret);
    JS_FreeValue(ctx, ret);
    assert(s);
    assert(!strcmp(s, "cclosure"));
    JS_FreeCString(ctx, s);
    ret = eval(ctx, "cclosure.length");
    assert(!JS_IsException(ret));
    assert(JS_IsNumber(ret));
    assert(0 == JS_ToUint32(ctx, &length, ret));
    assert(length == 0xC0DE);

    ret = eval(ctx, "cfunc()");
    assert(JS_IsException(ret));
    ret = JS_GetException(ctx);
    assert(JS_IsError(ret));
    stack = JS_GetPropertyStr(ctx, ret, "stack");
    assert(JS_IsString(stack));
    s = JS_ToCString(ctx, stack);
    JS_FreeValue(ctx, stack);
    assert(s);
    assert(!strcmp(s, "    at cfunc (native)\n    at <eval> (<input>:1:1)\n"));
    JS_FreeCString(ctx, s);
    s = JS_ToCString(ctx, ret);
    JS_FreeValue(ctx, ret);
    assert(s);
    assert(!strcmp(s, "TypeError: from cfunc"));
    JS_FreeCString(ctx, s);

    ret = eval(ctx, "cfuncdata()");
    assert(JS_IsException(ret));
    ret = JS_GetException(ctx);
    assert(JS_IsError(ret));
    stack = JS_GetPropertyStr(ctx, ret, "stack");
    assert(JS_IsString(stack));
    s = JS_ToCString(ctx, stack);
    JS_FreeValue(ctx, stack);
    assert(s);
    assert(!strcmp(s, "    at cfuncdata (native)\n    at <eval> (<input>:1:1)\n"));
    JS_FreeCString(ctx, s);
    s = JS_ToCString(ctx, ret);
    JS_FreeValue(ctx, ret);
    assert(s);
    assert(!strcmp(s, "TypeError: from cfuncdata"));
    JS_FreeCString(ctx, s);

    ret = eval(ctx, "cclosure()");
    assert(JS_IsException(ret));
    ret = JS_GetException(ctx);
    assert(JS_IsError(ret));
    stack = JS_GetPropertyStr(ctx, ret, "stack");
    assert(JS_IsString(stack));
    s = JS_ToCString(ctx, stack);
    JS_FreeValue(ctx, stack);
    assert(s);
    assert(!strcmp(s, "    at cclosure (native)\n    at <eval> (<input>:1:1)\n"));
    JS_FreeCString(ctx, s);
    s = JS_ToCString(ctx, ret);
    JS_FreeValue(ctx, ret);
    assert(s);
    assert(!strcmp(s, "TypeError: from cclosure"));
    JS_FreeCString(ctx, s);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);

    assert(closure_finalized);
}

#define MAX_TIME 10

static int timeout_interrupt_handler(JSContext *ctx, void *opaque)
{
    int *time = (int *)opaque;
    return (*time)++ > MAX_TIME;
}

static void sync_call(void)
{
    static const char code[] =
"(function() { \
    try { \
        while (true) {} \
    } catch (e) {} \
})();";

    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    int time = 0;
    JS_SetInterruptHandler(rt, timeout_interrupt_handler, &time);
    JSValue ret = eval(ctx, code);
    assert(time > MAX_TIME);
    assert(JS_IsException(ret));
    JS_FreeValue(ctx, ret);
    assert(JS_HasException(ctx));
    JSValue e = JS_GetException(ctx);
    assert(JS_IsUncatchableError(e));
    JS_FreeValue(ctx, e);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void async_call(void)
{
    static const char code[] =
"(async function() { \
    const loop = async () => { \
        await Promise.resolve(); \
        while (true) {} \
    }; \
    await loop().catch(() => {}); \
})();";

    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    int time = 0;
    JS_SetInterruptHandler(rt, timeout_interrupt_handler, &time);
    JSValue ret = eval(ctx, code);
    assert(!JS_IsException(ret));
    JS_FreeValue(ctx, ret);
    assert(JS_IsJobPending(rt));
    int r = 0;
    while (JS_IsJobPending(rt)) {
        r = JS_ExecutePendingJob(rt, &ctx);
    }
    assert(time > MAX_TIME);
    assert(r == -1);
    assert(JS_HasException(ctx));
    JSValue e = JS_GetException(ctx);
    assert(JS_IsUncatchableError(e));
    JS_FreeValue(ctx, e);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void std_eval_interrupt_handler(void)
{
    static const char code[] =
        "import * as std from 'std'; std.evalScript('for(;;){}')";
    JSRuntime *rt = new_runtime();
    js_std_init_handlers(rt);
    JSContext *ctx = JS_NewContext(rt);
    js_init_module_std(ctx, "std");
    int time = 0;
    JS_SetInterruptHandler(rt, timeout_interrupt_handler, &time);
    JSValue ret =
        JS_Eval(ctx, code, strlen(code), "<input>", JS_EVAL_TYPE_MODULE);
    ret = js_std_await(ctx, ret);
    assert(time > MAX_TIME);
    assert(JS_IsException(ret));
    ret = JS_GetException(ctx);
    assert(JS_IsError(ret));
    // uncatchable "interrupted" exception is turned into a regular exception
    assert(!JS_IsUncatchableError(ret));
    const char *str = JS_ToCString(ctx, ret);
    assert(str != NULL);
    assert(strstr(str, "InternalError: interrupted"));
    JS_FreeCString(ctx, str);
    JS_FreeValue(ctx, ret);
    uintptr_t interrupt_handler = js_std_cmd(/*GetInterruptHandler*/5, rt);
    uintptr_t interrupt_opaque = js_std_cmd(/*GetInterruptOpaque*/6, rt);
    assert(interrupt_handler == (uintptr_t)timeout_interrupt_handler);
    assert(interrupt_opaque == (uintptr_t)&time);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static JSValue save_value(JSContext *ctx, JSValueConst this_val,
                          int argc, JSValueConst *argv)
{
    assert(argc == 1);
    JSValue *p = (JSValue *)JS_GetContextOpaque(ctx);
    *p = JS_DupValue(ctx, argv[0]);
    return JS_UNDEFINED;
}

static void async_call_stack_overflow(void)
{
    static const char code[] =
"(async function() { \
    const f = () => f(); \
    try { \
        await Promise.resolve(); \
        f(); \
    } catch (e) { \
        save_value(e); \
    } \
})();";

    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue value = JS_UNDEFINED;
    JS_SetContextOpaque(ctx, &value);
    JSValue global = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, global, "save_value", JS_NewCFunction(ctx, save_value, "save_value", 1));
    JS_FreeValue(ctx, global);
    JSValue ret = eval(ctx, code);
    assert(!JS_IsException(ret));
    JS_FreeValue(ctx, ret);
    assert(JS_IsJobPending(rt));
    int r = 0;
    while (JS_IsJobPending(rt)) {
        r = JS_ExecutePendingJob(rt, &ctx);
    }
    assert(r == 1);
    assert(!JS_HasException(ctx));
    assert(JS_IsError(value)); // stack overflow should be caught
    JS_FreeValue(ctx, value);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

// https://github.com/quickjs-ng/quickjs/issues/914
static void raw_context_global_var(void)
{
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContextRaw(rt);
    JS_AddIntrinsicEval(ctx);
    {
        JSValue ret = eval(ctx, "globalThis");
        assert(JS_IsException(ret));
        JS_FreeValue(ctx, ret);
    }
    {
        JSValue ret = eval(ctx, "var x = 42");
        assert(JS_IsUndefined(ret));
        JS_FreeValue(ctx, ret);
    }
    {
        JSValue ret = eval(ctx, "function f() {}");
        assert(JS_IsUndefined(ret));
        JS_FreeValue(ctx, ret);
    }
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void is_array(void)
{
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    {
        JSValue ret = eval(ctx, "[]");
        assert(!JS_IsException(ret));
        assert(JS_IsArray(ret));
        JS_FreeValue(ctx, ret);
    }
    {
        JSValue ret = eval(ctx, "new Proxy([], {})");
        assert(!JS_IsException(ret));
        assert(!JS_IsArray(ret));
        assert(JS_IsProxy(ret));
        JSValue handler = JS_GetProxyHandler(ctx, ret);
        JSValue target = JS_GetProxyTarget(ctx, ret);
        assert(!JS_IsException(handler));
        assert(!JS_IsException(target));
        assert(!JS_IsProxy(handler));
        assert(!JS_IsProxy(target));
        assert(JS_IsObject(handler));
        assert(JS_IsArray(target));
        JS_FreeValue(ctx, handler);
        JS_FreeValue(ctx, target);
        JS_FreeValue(ctx, ret);
    }
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static int loader_calls;

static JSModuleDef *loader(JSContext *ctx, const char *name, void *opaque)
{
    loader_calls++;
    assert(!strcmp(name, "b"));
    static const char code[] = "export function f(x){}";
    JSValue ret = JS_Eval(ctx, code, strlen(code), "b",
                          JS_EVAL_TYPE_MODULE|JS_EVAL_FLAG_COMPILE_ONLY);
    assert(!JS_IsException(ret));
    JSModuleDef *m = JS_VALUE_GET_PTR(ret);
    assert(m);
    JS_FreeValue(ctx, ret);
    return m;
}

// A module value can outlive the module list of its context: the reactions
// attached to the evaluation promise of a module with a pending top-level
// await hold one, and are only freed with the runtime.
static void module_pending_await(void)
{
    static const char code[] =
        "globalThis.p = new Promise(() => {});\n"
        "await globalThis.p;\n";
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue ret = JS_Eval(ctx, code, strlen(code), "pending",
                          JS_EVAL_TYPE_MODULE);
    assert(JS_IsPromise(ret));
    assert(JS_PROMISE_PENDING == JS_PromiseState(ctx, ret));
    JS_FreeValue(ctx, ret);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

// A module value read back from bytecode is owned like any other value.
static void module_value_ownership(void)
{
    static const char code[] = "export const x = 1;";
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue mod = JS_Eval(ctx, code, strlen(code), "m",
                          JS_EVAL_TYPE_MODULE|JS_EVAL_FLAG_COMPILE_ONLY);
    assert(JS_IsModule(mod));
    size_t len = 0;
    uint8_t *buf = JS_WriteObject(ctx, &len, mod, JS_WRITE_OBJ_BYTECODE);
    assert(buf);
    JS_FreeValue(ctx, mod);
    JS_FreeContext(ctx);
    // read it in a second context and drop it without evaluating it
    ctx = JS_NewContext(rt);
    mod = JS_ReadObject(ctx, buf, len, JS_READ_OBJ_BYTECODE);
    js_free_rt(rt, buf);
    assert(JS_IsModule(mod));
    // the value outlives its context
    JS_FreeContext(ctx);
    JS_FreeValueRT(rt, mod);
    JS_FreeRuntime(rt);
}

static void module_serde(void)
{
    JSRuntime *rt = new_runtime();
    //JS_SetDumpFlags(rt, JS_DUMP_MODULE_RESOLVE);
    JS_SetModuleLoaderFunc(rt, NULL, loader, NULL);
    JSContext *ctx = JS_NewContext(rt);
    static const char code[] = "import {f} from 'b'; f()";
    assert(loader_calls == 0);
    JSValue mod = JS_Eval(ctx, code, strlen(code), "a",
                          JS_EVAL_TYPE_MODULE|JS_EVAL_FLAG_COMPILE_ONLY);
    assert(loader_calls == 1);
    assert(!JS_IsException(mod));
    assert(JS_IsModule(mod));
    size_t len = 0;
    uint8_t *buf = JS_WriteObject(ctx, &len, mod,
                                  JS_WRITE_OBJ_BYTECODE|JS_WRITE_OBJ_REFERENCE);
    assert(buf);
    assert(len > 0);
    JS_FreeValue(ctx, mod);
    assert(loader_calls == 1);
    mod = JS_ReadObject(ctx, buf, len, JS_READ_OBJ_BYTECODE);
    js_free(ctx, buf);
    assert(loader_calls == 1); // 'b' is returned from cache
    assert(!JS_IsException(mod));
    JSValue ret = JS_EvalFunction(ctx, mod);
    assert(!JS_IsException(ret));
    assert(JS_IsPromise(ret));
    JSValue result = JS_PromiseResult(ctx, ret);
    assert(!JS_IsException(result));
    assert(JS_IsUndefined(result));
    JS_FreeValue(ctx, result);
    JS_FreeValue(ctx, ret);
    // JS_EvalFunction() took ownership of |mod|
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

// The names of built-in functions and properties are pre-declared atoms,
// so their atom ids do not depend on which intrinsics are added.
static void new_context_creates_no_atoms(void)
{
    JSMemoryUsage before, after;
    JSRuntime *rt = new_runtime();
    JS_ComputeMemoryUsage(rt, &before);
    JSContext *ctx = JS_NewContext(rt);
    JS_ComputeMemoryUsage(rt, &after);
    assert(before.atom_count == after.atom_count);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static int64_t func_code_size(JSRuntime *rt)
{
    JSMemoryUsage mu;

    JS_ComputeMemoryUsage(rt, &mu);
    return mu.js_func_code_size;
}

static JSValue read_rom(JSRuntime *rt, const uint8_t *buf, size_t len,
                        const char *atom, int64_t *code_size)
{
    JSContext *ctx = JS_NewContext(rt);
    // keep |atom| alive, a freed atom's slot is reused by the next one
    JSAtom extra = atom ? JS_NewAtom(ctx, atom) : JS_ATOM_NULL;
    int64_t before = func_code_size(rt);
    JSValue obj = JS_ReadObject(ctx, buf, len,
                                JS_READ_OBJ_BYTECODE|JS_READ_OBJ_ROM_DATA);
    if (JS_IsException(obj)) {
        JS_FreeAtom(ctx, extra);
        JS_FreeContext(ctx);
        return obj;
    }
    *code_size = func_code_size(rt) - before;
    JSValue ret = JS_EvalFunction(ctx, obj);
    JS_FreeAtom(ctx, extra);
    JS_FreeContext(ctx);
    return ret;
}

// JS_READ_OBJ_ROM_DATA executes the bytecode from the input buffer when
// the atoms in the buffer do not need relocating, and copies it otherwise.
static void read_obj_rom_data(void)
{
    static const char code[] =
        "function f(o) { return o.foo + o.bar }"
        "f({foo: 1, bar: 41})";
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue obj = JS_Eval(ctx, code, strlen(code), "rom.js",
                          JS_EVAL_TYPE_GLOBAL|JS_EVAL_FLAG_COMPILE_ONLY);
    assert(!JS_IsException(obj));
    size_t len = 0;
    uint8_t *tmp = JS_WriteObject(ctx, &len, obj, JS_WRITE_OBJ_BYTECODE);
    assert(tmp);
    JS_FreeValue(ctx, obj);
    uint8_t *buf;
    size_t size = len;
#if defined(__unix__) || defined(__APPLE__)
    // page-align |size| so the buffer can be made read-only
    size = (size + 65535) & ~(size_t)65535;
    buf = mmap(NULL, size, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS,
               -1, 0);
    assert(buf != MAP_FAILED);
#else
    buf = malloc(size);
    assert(buf);
#endif
    memcpy(buf, tmp, len);
    js_free(ctx, tmp);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
#if defined(__unix__) || defined(__APPLE__)
    assert(0 == mprotect(buf, size, PROT_READ));
#endif
    // atoms map onto themselves in a fresh runtime, bytecode is not copied
    int64_t code_size = -1;
    rt = new_runtime();
    JSValue ret = read_rom(rt, buf, len, NULL, &code_size);
    assert(0 == code_size);
    assert(JS_IsNumber(ret));
    assert(42 == JS_VALUE_GET_INT(ret));
    JS_FreeRuntime(rt);
    // an unrelated atom shifts the atom indexes, bytecode is copied
    rt = new_runtime();
    ret = read_rom(rt, buf, len, "unrelated", &code_size);
    assert(0 < code_size);
    assert(JS_IsNumber(ret));
    assert(42 == JS_VALUE_GET_INT(ret));
    JS_FreeRuntime(rt);
    // an out of range atom index in the bytecode is rejected
    rt = new_runtime();
    ctx = JS_NewContext(rt);
    obj = JS_ReadObject(ctx, buf, len,
                        JS_READ_OBJ_BYTECODE|JS_READ_OBJ_ROM_DATA);
    assert(!JS_IsException(obj));
    JSAtom atom = JS_NewAtom(ctx, "foo"); // same index as in |buf|
    JS_FreeAtom(ctx, atom);
    JS_FreeValue(ctx, obj);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
#if defined(__unix__) || defined(__APPLE__)
    assert(0 == mprotect(buf, size, PROT_READ|PROT_WRITE));
#endif
    size_t i;
    for (i = 0; i + 4 <= len; i++)
        if (get_u32(&buf[i]) == atom)
            break;
    assert(i + 4 <= len);
    put_u32(&buf[i], 0xFFFFFF);
    put_u32(&buf[1], UINT32_MAX); // skip checksum
    rt = new_runtime();
    ret = read_rom(rt, buf, len, NULL, &code_size);
    assert(JS_IsException(ret));
    JS_FreeRuntime(rt);
#if defined(__unix__) || defined(__APPLE__)
    munmap(buf, size);
#else
    free(buf);
#endif
}

struct rejection_counts {
    int reject_count;
    int handle_count;
};

static void rejection_counter(JSContext *ctx, JSValueConst promise,
                              JSValueConst reason, bool is_handled, void *opaque)
{
    struct rejection_counts *c = opaque;
    if (is_handled)
        c->handle_count++;
    else
        c->reject_count++;
}

// A synchronous module that throws at top level must surface exactly one unhandled rejection
static void module_unhandled_rejection(void)
{
    struct rejection_counts c = {0, 0};
    JSRuntime *rt = new_runtime();
    JS_SetHostPromiseRejectionTracker(rt, rejection_counter, &c);
    JSContext *ctx = JS_NewContext(rt);

    static const char code[] = "throw new Error('Nuke the entire site from orbit. It\\'s the only way to be sure.')";
    JSValue v = JS_Eval(ctx, code, strlen(code), "<m>", JS_EVAL_TYPE_MODULE);
    JS_FreeValue(ctx, v);

    JSContext *c1;
    while (JS_ExecutePendingJob(rt, &c1) > 0)
        ;

    // net unhandled rejections == (2 rejects - 1 handled)
    assert(c.reject_count == 2);
    assert(c.handle_count == 1);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void promise_mark_as_handled(void)
{
    struct rejection_counts c = {0, 0};
    JSRuntime *rt = new_runtime();
    JS_SetHostPromiseRejectionTracker(rt, rejection_counter, &c);
    JSContext *ctx = JS_NewContext(rt);
    JSContext *c1;

    // marking an already-rejected promise notifies the tracker exactly once
    static const char code[] = "Promise.reject('kaboom')";
    JSValue promise = JS_Eval(ctx, code, strlen(code), "<t>", JS_EVAL_TYPE_GLOBAL);
    assert(JS_IsPromise(promise));
    while (JS_ExecutePendingJob(rt, &c1) > 0)
        ;
    assert(c.reject_count == 1);
    assert(c.handle_count == 0);
    JS_PromiseMarkAsHandled(ctx, promise);
    assert(c.handle_count == 1);
    JS_PromiseMarkAsHandled(ctx, promise);
    assert(c.handle_count == 1);
    JS_FreeValue(ctx, promise);

    // marking a pending promise suppresses the report when it later rejects
    JSValue resolving_funcs[2];
    JSValue promise2 = JS_NewPromiseCapability(ctx, resolving_funcs);
    JS_PromiseMarkAsHandled(ctx, promise2);
    JSValue reason = JS_NewString(ctx, "unseen");
    JSValue ret = JS_Call(ctx, resolving_funcs[1], JS_UNDEFINED, 1,
                          (JSValueConst *)&reason);
    while (JS_ExecutePendingJob(rt, &c1) > 0)
        ;
    assert(c.reject_count == 1);
    assert(c.handle_count == 1);
    JS_FreeValue(ctx, ret);
    JS_FreeValue(ctx, reason);
    JS_FreeValue(ctx, resolving_funcs[0]);
    JS_FreeValue(ctx, resolving_funcs[1]);
    JS_FreeValue(ctx, promise2);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void promise_then(void)
{
    const char *s;
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    JSContext *c1;
    JSValue got = JS_UNDEFINED;
    JS_SetContextOpaque(ctx, &got);

    // the result promise is intrinsic: neither an overridden then() nor
    // Symbol.species is consulted
    static const char code[] =
        "class P extends Promise {"
        "  static get [Symbol.species]() { throw new Error('species'); }"
        "  then() { throw new Error('then'); }"
        "}"
        "P.resolve('ok')";
    JSValue promise = eval(ctx, code);
    assert(JS_IsPromise(promise));
    JSValue on_fulfilled = JS_NewCFunction(ctx, save_value, "onFulfilled", 1);
    JSValue result = JS_PromiseThen(ctx, promise, on_fulfilled, JS_UNDEFINED);
    assert(JS_IsPromise(result));
    while (JS_ExecutePendingJob(rt, &c1) > 0)
        ;
    s = JS_ToCString(ctx, got);
    assert(s);
    assert(!strcmp(s, "ok"));
    JS_FreeCString(ctx, s);
    JS_FreeValue(ctx, got);
    assert(JS_PromiseState(ctx, result) == JS_PROMISE_FULFILLED);
    JS_FreeValue(ctx, result);
    JS_FreeValue(ctx, on_fulfilled);
    JS_FreeValue(ctx, promise);

    // rejection handler receives the reason when the promise rejects later
    JSValue resolving_funcs[2];
    JSValue promise2 = JS_NewPromiseCapability(ctx, resolving_funcs);
    JSValue on_rejected = JS_NewCFunction(ctx, save_value, "onRejected", 1);
    JSValue result2 = JS_PromiseThen(ctx, promise2, JS_UNDEFINED, on_rejected);
    assert(JS_IsPromise(result2));
    got = JS_UNDEFINED;
    JSValue reason = JS_NewString(ctx, "boom");
    JSValue ret = JS_Call(ctx, resolving_funcs[1], JS_UNDEFINED, 1,
                          (JSValueConst *)&reason);
    while (JS_ExecutePendingJob(rt, &c1) > 0)
        ;
    s = JS_ToCString(ctx, got);
    assert(s);
    assert(!strcmp(s, "boom"));
    JS_FreeCString(ctx, s);
    JS_FreeValue(ctx, got);
    assert(JS_PromiseState(ctx, result2) == JS_PROMISE_FULFILLED);
    JS_FreeValue(ctx, ret);
    JS_FreeValue(ctx, reason);
    JS_FreeValue(ctx, result2);
    JS_FreeValue(ctx, on_rejected);
    JS_FreeValue(ctx, resolving_funcs[0]);
    JS_FreeValue(ctx, resolving_funcs[1]);
    JS_FreeValue(ctx, promise2);

    // a non-promise argument is a TypeError
    JSValue bad = JS_PromiseThen(ctx, JS_UNDEFINED, JS_UNDEFINED, JS_UNDEFINED);
    assert(JS_IsException(bad));
    JSValue exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void runtime_cstring_free(void)
{
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    // string -> cstring + JS_FreeCStringRT
    {
        JSValue ret = eval(ctx, "\"testStringPleaseIgnore\"");
        assert(JS_IsString(ret));
        const char *s = JS_ToCString(ctx, ret);
        assert(s);
        assert(strcmp(s, "testStringPleaseIgnore") == 0);
        JS_FreeCStringRT(rt, s);
        JS_FreeValue(ctx, ret);
    }
    // string -> cstring + JS_FreeCStringRT, destroying the source value first
    {
        JSValue ret = eval(ctx, "\"testStringPleaseIgnore\"");
        assert(JS_IsString(ret));
        const char *s = JS_ToCString(ctx, ret);
        assert(s);
        JS_FreeValue(ctx, ret);
        assert(strcmp(s, "testStringPleaseIgnore") == 0);
        JS_FreeCStringRT(rt, s);
    }
    // number -> cstring + JS_FreeCStringRT
    {
        JSValue ret = eval(ctx, "123987");
        assert(JS_IsNumber(ret));
        const char *s = JS_ToCString(ctx, ret);
        assert(s);
        assert(strcmp(s, "123987") == 0);
        JS_FreeCStringRT(rt, s);
        JS_FreeValue(ctx, ret);
    }
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void utf16_string(void)
{
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    {
        JSValue v = JS_NewStringUTF16(ctx, NULL, 0);
        assert(!JS_IsException(v));
        const char *s = JS_ToCString(ctx, v);
        assert(s);
        assert(!strcmp(s, ""));
        JS_FreeCString(ctx, s);
        JS_FreeValue(ctx, v);
    }
    {
        JSValue v = JS_NewStringUTF16(ctx, (uint16_t[]){'o','k'}, 2);
        assert(!JS_IsException(v));
        const char *s = JS_ToCString(ctx, v);
        assert(s);
        assert(!strcmp(s, "ok"));
        JS_FreeCString(ctx, s);
        size_t n;
        const uint16_t *u = JS_ToCStringLenUTF16(ctx, &n, v);
        assert(u);
        assert(n == 2);
        assert(u[0] == 'o');
        assert(u[1] == 'k');
        JS_FreeCStringUTF16(ctx, u);
        JS_FreeValue(ctx, v);
    }
    {
        JSValue v = JS_NewStringUTF16(ctx, (uint16_t[]){0xD800}, 1);
        assert(!JS_IsException(v));
        const char *s = JS_ToCString(ctx, v);
        assert(s);
        // questionable but surrogates don't map to UTF-8 without WTF-8
        assert(!strcmp(s, "\xED\xA0\x80"));
        JS_FreeCString(ctx, s);
        size_t n;
        const uint16_t *u = JS_ToCStringLenUTF16(ctx, &n, v);
        assert(u);
        assert(n == 1);
        assert(u[0] == 0xD800);
        JS_FreeCStringUTF16(ctx, u);
        JS_FreeValue(ctx, v);
    }
    {
        JSValue v = JS_NewStringLen(ctx, "ok", 2); // ascii -> ucs
        assert(!JS_IsException(v));
        size_t n;
        const uint16_t *u = JS_ToCStringLenUTF16(ctx, &n, v);
        assert(u);
        assert(n == 2);
        assert(u[0] == 'o');
        assert(u[1] == 'k');
        JS_FreeCStringUTF16(ctx, u);
        JS_FreeValue(ctx, v);
    }
    {
        JSValue v = JS_NewStringUTF16(ctx, NULL, (size_t)INT_MAX + 1);
        assert(JS_IsException(v));
        JSValue e = JS_GetException(ctx);
        assert(JS_IsError(e));
        const char *s = JS_ToCString(ctx, e);
        assert(s);
        assert(strstr(s, "invalid string length") != NULL);
        JS_FreeCString(ctx, s);
        JS_FreeValue(ctx, e);
    }
    {
        // create wide char slice string, see JS_STRING_SLICE_LEN_MAX
        JSValue v = eval(ctx, "`\\uD800\\uDC00`.repeat(8192).slice(0, -1)");
        assert(!JS_IsException(v));
        size_t n;
        const uint16_t *u = JS_ToCStringLenUTF16(ctx, &n, v);
        assert(u);
        assert(n == 2*8192-1);
        assert(u[0] == 0xD800);
        assert(u[1] == 0xDC00);
        JS_FreeCStringUTF16(ctx, u);
        JS_FreeValue(ctx, v);
    }
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void weak_map_gc_check(void)
{
    static const char init_code[] =
"const map = new WeakMap(); \
function addItem() { \
    const k = { \
        text: 'a', \
    }; \
    map.set(k, {k}); \
}";
    static const char test_code[] = "addItem()";

    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);

    JSValue ret = eval(ctx, init_code);
    assert(!JS_IsException(ret));

    JSValue ret_test = eval(ctx, test_code);
    assert(!JS_IsException(ret_test));
    JS_RunGC(rt);
    JSMemoryUsage memory_usage;
    JS_ComputeMemoryUsage(rt, &memory_usage);

    for (int i = 0; i < 3; i++) {
        JSValue ret_test2 = eval(ctx, test_code);
        assert(!JS_IsException(ret_test2));
        JS_RunGC(rt);
        JSMemoryUsage memory_usage2;
        JS_ComputeMemoryUsage(rt, &memory_usage2);

        assert(memory_usage.memory_used_count == memory_usage2.memory_used_count);
        assert(memory_usage.memory_used_size == memory_usage2.memory_used_size);
        JS_FreeValue(ctx, ret_test2);
    }

    JS_FreeValue(ctx, ret);
    JS_FreeValue(ctx, ret_test);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

struct {
    int hook_type_call_count[4];
} promise_hook_state;

static void promise_hook_cb(JSContext *ctx, JSPromiseHookType type,
                            JSValueConst promise, JSValueConst parent_promise,
                            void *opaque)
{
    assert(type == JS_PROMISE_HOOK_INIT ||
           type == JS_PROMISE_HOOK_BEFORE ||
           type == JS_PROMISE_HOOK_AFTER ||
           type == JS_PROMISE_HOOK_RESOLVE);
    promise_hook_state.hook_type_call_count[type]++;
    assert(opaque == (void *)&promise_hook_state);
    if (!JS_IsUndefined(parent_promise)) {
        JSValue global_object = JS_GetGlobalObject(ctx);
        JS_SetPropertyStr(ctx, global_object, "actual",
                          JS_DupValue(ctx, parent_promise));
        JS_FreeValue(ctx, global_object);
    }
}

static void promise_hook(void)
{
    int *cc = promise_hook_state.hook_type_call_count;
    JSContext *unused;
    JSRuntime *rt = new_runtime();
    //JS_SetDumpFlags(rt, JS_DUMP_PROMISE);
    JS_SetPromiseHook(rt, promise_hook_cb, &promise_hook_state);
    JSContext *ctx = JS_NewContext(rt);
    JSValue global_object = JS_GetGlobalObject(ctx);
    {
        // empty module; creates an outer and inner module promise;
        // JS_Eval returns the outer promise
        JSValue ret = JS_Eval(ctx, "", 0, "<input>", JS_EVAL_TYPE_MODULE);
        assert(!JS_IsException(ret));
        assert(JS_IsPromise(ret));
        assert(JS_PROMISE_FULFILLED == JS_PromiseState(ctx, ret));
        JS_FreeValue(ctx, ret);
        assert(2 == cc[JS_PROMISE_HOOK_INIT]);
        assert(0 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(0 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(2 == cc[JS_PROMISE_HOOK_RESOLVE]);
        assert(!JS_IsJobPending(rt));
    }
    memset(&promise_hook_state, 0, sizeof(promise_hook_state));
    {
        // module with unresolved promise; the outer and inner module promises
        // are resolved but not the user's promise
        static const char code[] = "new Promise(() => {})";
        JSValue ret = JS_Eval(ctx, code, strlen(code), "<input>", JS_EVAL_TYPE_MODULE);
        assert(!JS_IsException(ret));
        assert(JS_IsPromise(ret));
        assert(JS_PROMISE_FULFILLED == JS_PromiseState(ctx, ret)); // outer module promise
        JS_FreeValue(ctx, ret);
        assert(3 == cc[JS_PROMISE_HOOK_INIT]);
        assert(0 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(0 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(2 == cc[JS_PROMISE_HOOK_RESOLVE]); // outer and inner module promise
        assert(!JS_IsJobPending(rt));
    }
    memset(&promise_hook_state, 0, sizeof(promise_hook_state));
    {
        // module with resolved promise
        static const char code[] = "new Promise((resolve,reject) => resolve())";
        JSValue ret = JS_Eval(ctx, code, strlen(code), "<input>", JS_EVAL_TYPE_MODULE);
        assert(!JS_IsException(ret));
        assert(JS_IsPromise(ret));
        assert(JS_PROMISE_FULFILLED == JS_PromiseState(ctx, ret)); // outer module promise
        JS_FreeValue(ctx, ret);
        assert(3 == cc[JS_PROMISE_HOOK_INIT]);
        assert(0 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(0 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(3 == cc[JS_PROMISE_HOOK_RESOLVE]);
        assert(!JS_IsJobPending(rt));
    }
    memset(&promise_hook_state, 0, sizeof(promise_hook_state));
    {
        // module with rejected promise
        static const char code[] = "new Promise((resolve,reject) => reject())";
        JSValue ret = JS_Eval(ctx, code, strlen(code), "<input>", JS_EVAL_TYPE_MODULE);
        assert(!JS_IsException(ret));
        assert(JS_IsPromise(ret));
        assert(JS_PROMISE_FULFILLED == JS_PromiseState(ctx, ret)); // outer module promise
        JS_FreeValue(ctx, ret);
        assert(3 == cc[JS_PROMISE_HOOK_INIT]);
        assert(0 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(0 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(2 == cc[JS_PROMISE_HOOK_RESOLVE]);
        assert(!JS_IsJobPending(rt));
    }
    memset(&promise_hook_state, 0, sizeof(promise_hook_state));
    {
        // module with promise chain
        static const char code[] =
            "globalThis.count = 0;"
            "globalThis.actual = undefined;" // set by promise_hook_cb
            "globalThis.expected = new Promise(resolve => resolve());"
            "expected.then(_ => count++)";
        JSValue ret = JS_Eval(ctx, code, strlen(code), "<input>", JS_EVAL_TYPE_MODULE);
        assert(!JS_IsException(ret));
        assert(JS_IsPromise(ret));
        assert(JS_PROMISE_FULFILLED == JS_PromiseState(ctx, ret)); // outer module promise
        JS_FreeValue(ctx, ret);
        assert(4 == cc[JS_PROMISE_HOOK_INIT]);
        assert(0 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(0 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(3 == cc[JS_PROMISE_HOOK_RESOLVE]);
        JSValue v = JS_GetPropertyStr(ctx, global_object, "count");
        assert(!JS_IsException(v));
        int32_t count;
        assert(0 == JS_ToInt32(ctx, &count, v));
        assert(0 == count);
        JS_FreeValue(ctx, v);
        assert(JS_IsJobPending(rt));
        assert(1 == JS_ExecutePendingJob(rt, &unused));
        assert(!JS_HasException(ctx));
        assert(4 == cc[JS_PROMISE_HOOK_INIT]);
        assert(0 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(0 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(4 == cc[JS_PROMISE_HOOK_RESOLVE]);
        assert(!JS_IsJobPending(rt));
        v = JS_GetPropertyStr(ctx, global_object, "count");
        assert(!JS_IsException(v));
        assert(0 == JS_ToInt32(ctx, &count, v));
        assert(1 == count);
        JS_FreeValue(ctx, v);
        JSValue actual = JS_GetPropertyStr(ctx, global_object, "actual");
        JSValue expected = JS_GetPropertyStr(ctx, global_object, "expected");
        assert(!JS_IsException(actual));
        assert(!JS_IsException(expected));
        assert(JS_IsSameValue(ctx, actual, expected));
        JS_FreeValue(ctx, actual);
        JS_FreeValue(ctx, expected);
    }
    memset(&promise_hook_state, 0, sizeof(promise_hook_state));
    {
        // module with thenable; fires before and after hooks
        static const char code[] =
            "new Promise(resolve => resolve({then(resolve){ resolve() }}))";
        JSValue ret = JS_Eval(ctx, code, strlen(code), "<input>", JS_EVAL_TYPE_MODULE);
        assert(!JS_IsException(ret));
        assert(JS_IsPromise(ret));
        assert(JS_PROMISE_FULFILLED == JS_PromiseState(ctx, ret)); // outer module promise
        JS_FreeValue(ctx, ret);
        assert(3 == cc[JS_PROMISE_HOOK_INIT]);
        assert(0 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(0 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(2 == cc[JS_PROMISE_HOOK_RESOLVE]);
        assert(JS_IsJobPending(rt));
        assert(1 == JS_ExecutePendingJob(rt, &unused));
        assert(!JS_HasException(ctx));
        assert(3 == cc[JS_PROMISE_HOOK_INIT]);
        assert(1 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(1 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(3 == cc[JS_PROMISE_HOOK_RESOLVE]);
        assert(!JS_IsJobPending(rt));
    }
    JS_FreeValue(ctx, global_object);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void dump_memory_usage(void)
{
    JSMemoryUsage stats;

    JSRuntime *rt = NULL;
    JSContext *ctx = NULL;

    rt = new_runtime();
    ctx = JS_NewContext(rt);

    //JS_SetDumpFlags(rt, JS_DUMP_PROMISE);

    static const char code[] =
    "globalThis.count = 0;"
    "globalThis.actual = undefined;" // set by promise_hook_cb
    "globalThis.expected = new Promise(resolve => resolve());"
    "expected.then(_ => count++)";

    JSValue evalVal = JS_Eval(ctx, code, strlen(code), "<input>", 0);
    JS_FreeValue(ctx, evalVal);

    FILE *temp = tmpfile();
    assert(temp != NULL);
    JS_ComputeMemoryUsage(rt, &stats);
    JS_DumpMemoryUsage(temp, &stats, rt);
    // JS_DumpMemoryUsage(stdout, &stats, rt);
    fclose(temp);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void new_errors(void)
{
    typedef struct {
        const char name[16];
        JSValue (*func)(JSContext *, const char *, ...);
    } Entry;
    static const Entry entries[] = {
        {"Error",           JS_NewPlainError},
        {"InternalError",   JS_NewInternalError},
        {"RangeError",      JS_NewRangeError},
        {"ReferenceError",  JS_NewReferenceError},
        {"SyntaxError",     JS_NewSyntaxError},
        {"TypeError",       JS_NewTypeError},
    };
    const Entry *e;

    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    for (e = entries; e < endof(entries); e++) {
        JSValue obj = (*e->func)(ctx, "the %s", "needle");
        assert(!JS_IsException(obj));
        assert(JS_IsObject(obj));
        assert(JS_IsError(obj));
        const char *haystack = JS_ToCString(ctx, obj);
        char needle[256];
        snprintf(needle, sizeof(needle), "%s: the needle", e->name);
        assert(strstr(haystack, needle));
        JS_FreeCString(ctx, haystack);
        JSValue stack = JS_GetPropertyStr(ctx, obj, "stack");
        assert(!JS_IsException(stack));
        assert(JS_IsString(stack));
        JS_FreeValue(ctx, stack);
        JS_FreeValue(ctx, obj);
    }
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

// JS_NewContext() already installs DOMException by way of
// JS_AddIntrinsicAToB(), so a host that also calls JS_AddIntrinsicDOMException()
// explicitly installs it twice. The second install must release the prototype
// the first one left in ctx->class_proto[] instead of overwriting the slot;
// new_runtime() aborts at JS_FreeRuntime() if it does not.
static void dom_exception_added_twice(void)
{
    JSValue ret;
    const char *s;
    int i;

    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);

    // the implicit install left a working DOMException behind
    ret = eval(ctx, "DOMException.prototype === "
                    "Object.getPrototypeOf(new DOMException)");
    assert(JS_ToBool(ctx, ret) == true);
    JS_FreeValue(ctx, ret);

    // installing it again, repeatedly, must not leak the previous prototype
    for (i = 0; i < 3; i++)
        assert(JS_AddIntrinsicDOMException(ctx) == 0);

    // and the class prototype still matches the global constructor, i.e. the
    // slot tracks the newest install rather than a freed or stale object
    ret = eval(ctx, "DOMException.prototype === "
                    "Object.getPrototypeOf(new DOMException)");
    assert(JS_ToBool(ctx, ret) == true);
    JS_FreeValue(ctx, ret);

    ret = eval(ctx, "new DOMException('m', 'InvalidCharacterError').name");
    assert(!JS_IsException(ret));
    s = JS_ToCString(ctx, ret);
    assert(s);
    assert(!strcmp(s, "InvalidCharacterError"));
    JS_FreeCString(ctx, s);
    JS_FreeValue(ctx, ret);

    // the internally thrown DOMExceptions pick up the current prototype too
    ret = eval(ctx, "try { atob('a') } catch (e) { "
                    "  e instanceof DOMException && e.name } ");
    assert(!JS_IsException(ret));
    s = JS_ToCString(ctx, ret);
    assert(s);
    assert(!strcmp(s, "InvalidCharacterError"));
    JS_FreeCString(ctx, s);
    JS_FreeValue(ctx, ret);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void backtrace_oom_callsite_array(void)
{
    static const char setup_code[] =
        "Error.prepareStackTrace = (e, frames) => frames;\n"
        "globalThis.f = () => new Error();\n";
    JSValue global_object, func, ret;
    JSMemoryUsage stats;
    uint32_t headroom;
    JSRuntime *rt;
    JSContext *ctx;

    rt = new_runtime();
    ctx = JS_NewContext(rt);
    global_object = JS_GetGlobalObject(ctx);

    ret = eval(ctx, setup_code);
    assert(!JS_IsException(ret));
    JS_FreeValue(ctx, ret);

    func = JS_GetPropertyStr(ctx, global_object, "f");
    assert(JS_IsFunction(ctx, func));

    for (headroom = 0; headroom < 2048; headroom++) {
        JS_ComputeMemoryUsage(rt, &stats);
        JS_SetMemoryLimit(rt, (size_t)stats.malloc_size + headroom);
        ret = JS_Call(ctx, func, JS_UNDEFINED, 0, NULL);
        JS_SetMemoryLimit(rt, 0);
        JS_FreeValue(ctx, ret);
        JS_FreeValue(ctx, JS_GetException(ctx));
    }

    JS_FreeValue(ctx, func);
    JS_FreeValue(ctx, global_object);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void large_allocation_accounting(void)
{
    static const size_t block_size = 1024 * 1024;
    JSMemoryUsage before, after;
    JSValue ret, exception;
    JSRuntime *rt;
    JSContext *ctx;
    const char *str;

    rt = new_runtime();
    ctx = JS_NewContext(rt);

    JS_ComputeMemoryUsage(rt, &before);
    ret = eval(ctx, "globalThis.a = new Uint8Array(1024 * 1024)");
    assert(!JS_IsException(ret));
    JS_FreeValue(ctx, ret);
    JS_ComputeMemoryUsage(rt, &after);
    assert(after.malloc_size - before.malloc_size >= (int64_t)block_size);

    JS_ComputeMemoryUsage(rt, &before);
    JS_SetMemoryLimit(rt, (size_t)before.malloc_size + 4 * block_size);
    ret = eval(ctx, "globalThis.a = [];\n"
                    "for (let i = 0; i < 64; i++) {\n"
                    "    // OOM exception should be uncatchable\n"
                    "    try {\n"
                    "        a.push(new Uint8Array(1024 * 1024));"
                    "    } catch (e) {\n"
                    "        throw 'unexpected exception';\n"
                    "    }\n"
                    "}");
    assert(JS_IsException(ret));
    JS_SetMemoryLimit(rt, 0);
    JS_ComputeMemoryUsage(rt, &after);
    assert(after.malloc_size - before.malloc_size < (int64_t)(8 * block_size));

    exception = JS_GetException(ctx);
    assert(JS_IsError(exception));
    str = JS_ToCString(ctx, exception);
    assert(str);
    assert(!strcmp(str, "InternalError: out of memory"));
    JS_FreeCString(ctx, str);
    JS_FreeValue(ctx, exception);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void backtrace_oom_current_exception(void)
{
    static const char setup_code[] =
        "globalThis.f = function() { missing; };\n"
        "Object.defineProperty(f, 'name', { value: 'x'.repeat(2 * 1024 * 1024) });";
    JSMemoryUsage stats;
    JSValue ret, exception;
    JSRuntime *rt;
    JSContext *ctx;

    rt = new_runtime();
    ctx = JS_NewContext(rt);

    ret = eval(ctx, setup_code);
    assert(!JS_IsException(ret));
    JS_FreeValue(ctx, ret);

    JS_ComputeMemoryUsage(rt, &stats);
    JS_SetMemoryLimit(rt, (size_t)stats.malloc_size + 128 * 1024);

    ret = eval(ctx, "f()");
    assert(JS_IsException(ret));
    assert(JS_HasException(ctx));
    exception = JS_GetException(ctx);
    JS_FreeValue(ctx, exception);
    JS_SetMemoryLimit(rt, 0);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void proxy_own_keys_huge_length(void)
{
    static const char setup_code[] =
        "globalThis.p = new Proxy({}, {\n"
        "    ownKeys() { return { length: 0x20000000 }; },\n"
        "});";
    JSMemoryUsage stats;
    JSValue ret, exception;
    JSRuntime *rt;
    JSContext *ctx;
    const char *str;

    rt = new_runtime();
    ctx = JS_NewContext(rt);

    ret = eval(ctx, setup_code);
    assert(!JS_IsException(ret));
    JS_FreeValue(ctx, ret);

    JS_ComputeMemoryUsage(rt, &stats);
    JS_SetMemoryLimit(rt, (size_t)stats.malloc_size + 128 * 1024);

    ret = eval(ctx, "Object.keys(p)");
    assert(JS_IsException(ret));
    JS_FreeValue(ctx, ret);
    exception = JS_GetException(ctx);
    str = JS_ToCString(ctx, exception);
    assert(str);
    /* the trap result has no index 0, so the first key must be rejected */
    assert(!strcmp(str, "TypeError: proxy: properties must be strings or symbols"));
    JS_FreeCString(ctx, str);
    JS_FreeValue(ctx, exception);
    JS_SetMemoryLimit(rt, 0);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static int gop_get_own_property(JSContext *ctx, JSPropertyDescriptor *desc,
                                JSValueConst obj, JSAtom prop)
{
    const char *name;
    int found;

    found = 0;
    name = JS_AtomToCString(ctx, prop);
    if (!name)
        return -1;
    if (!strcmp(name, "answer")) {
        found = 1;
        *desc = (JSPropertyDescriptor){
            .value = JS_NewInt32(ctx, 42),
            .flags = JS_PROP_C_W_E | JS_PROP_HAS_VALUE,
        };
    }
    JS_FreeCString(ctx, name);
    return found;
}

static void global_object_prototype(void)
{
    static const char code[] = "answer";
    JSValue global_object, proto, ret;
    JSClassID class_id;
    JSRuntime *rt;
    JSContext *ctx;
    int32_t answer;
    int res;

    {
        rt = new_runtime();
        ctx = JS_NewContext(rt);
        proto = JS_NewObject(ctx);
        assert(JS_IsObject(proto));
        JSCFunctionListEntry prop = JS_PROP_INT32_DEF("answer", 42, JS_PROP_C_W_E);
        JS_SetPropertyFunctionList(ctx, proto, &prop, 1);
        global_object = JS_GetGlobalObject(ctx);
        res = JS_SetPrototype(ctx, global_object, proto);
        assert(res == true);
        JS_FreeValue(ctx, global_object);
        JS_FreeValue(ctx, proto);
        ret = eval(ctx, code);
        assert(!JS_IsException(ret));
        assert(JS_IsNumber(ret));
        res = JS_ToInt32(ctx, &answer, ret);
        assert(res == 0);
        assert(answer == 42);
        JS_FreeValue(ctx, ret);
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
    }
    {
        JSClassExoticMethods exotic = (JSClassExoticMethods){
            .get_own_property = gop_get_own_property,
        };
        JSClassDef def = (JSClassDef){
            .class_name = "Global Object",
            .exotic = &exotic,
        };
        rt = new_runtime();
        class_id = 0;
        JS_NewClassID(rt, &class_id);
        res = JS_NewClass(rt, class_id, &def);
        assert(res == 0);
        ctx = JS_NewContext(rt);
        proto = JS_NewObjectClass(ctx, class_id);
        assert(JS_IsObject(proto));
        global_object = JS_GetGlobalObject(ctx);
        res = JS_SetPrototype(ctx, global_object, proto);
        assert(res == true);
        JS_FreeValue(ctx, global_object);
        JS_FreeValue(ctx, proto);
        ret = eval(ctx, code);
        assert(!JS_IsException(ret));
        assert(JS_IsNumber(ret));
        res = JS_ToInt32(ctx, &answer, ret);
        assert(res == 0);
        assert(answer == 42);
        JS_FreeValue(ctx, ret);
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
    }
}

// https://github.com/quickjs-ng/quickjs/issues/1178
static void slice_string_tocstring(void)
{
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue ret = eval(ctx, "'.'.repeat(16384).slice(1, -1)");
    assert(!JS_IsException(ret));
    assert(JS_IsString(ret));
    const char *str = JS_ToCString(ctx, ret);
    assert(strlen(str) == 16382);
    JS_FreeCString(ctx, str);
    JS_FreeValue(ctx, ret);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void immutable_array_buffer(void)
{
    JSValue obj, ret;
    bool immutable;
    char buf[96];
    int i, v;

    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    for (i = 0; i < 2; i++) {
        obj = JS_NewObject(ctx);
        immutable = (i == 0);
        assert(-1 == JS_IsImmutableArrayBuffer(JS_NULL));
        assert(-1 == JS_IsImmutableArrayBuffer(JS_UNDEFINED));
        assert(-1 == JS_IsImmutableArrayBuffer(obj));
        assert(-1 == JS_SetImmutableArrayBuffer(JS_NULL, immutable));
        assert(-1 == JS_SetImmutableArrayBuffer(JS_UNDEFINED, immutable));
        assert(-1 == JS_SetImmutableArrayBuffer(obj, immutable));
        JS_FreeValue(ctx, obj);
    }
    obj = eval(ctx, "globalThis.ab = new ArrayBuffer(1)");
    assert(!JS_IsException(obj));
    assert(JS_IsArrayBuffer(obj));
    assert(!JS_IsImmutableArrayBuffer(obj));
    for (i = 1; i <= 3; i++) {
        immutable = (i == 2);
        if (i > 1)
            JS_SetImmutableArrayBuffer(obj, immutable);
        assert(immutable == JS_IsImmutableArrayBuffer(obj));
        snprintf(buf, sizeof(buf),
                 "var ta = new Uint8Array(ab); ta[0] = %d; ta[0]", i);
        ret = eval(ctx, buf);
        assert(!JS_IsException(ret));
        assert(JS_IsNumber(ret));
        assert(0 == JS_ToInt32(ctx, &v, ret));
        JS_FreeValue(ctx, ret);
        if (immutable) {
            assert(v != i);
        } else {
            assert(v == i);
        }
    }
    JS_FreeValue(ctx, obj);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void *sab_test_alloc(void *opaque, size_t size)
{
    return malloc(size);
}

static void sab_test_free(void *opaque, void *ptr)
{
    free(ptr);
}

static void shared_array_buffer_growth(void)
{
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue ret, exception;

    ret = eval(ctx, "new SharedArrayBuffer(16)");
    assert(!JS_IsException(ret));
    JS_FreeValue(ctx, ret);

    ret = eval(ctx,
               "const sab = new SharedArrayBuffer(16, { maxByteLength: 16 });"
               "sab.grow(16);"
               "sab.byteLength === 16 && sab.maxByteLength === 16");
    assert(!JS_IsException(ret));
    assert(JS_IsBool(ret));
    assert(JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);

    ret = eval(ctx, "new SharedArrayBuffer(16, { maxByteLength: 16384 })");
    assert(JS_IsException(ret));
    assert(JS_HasException(ctx));
    exception = JS_GetException(ctx);
    assert(JS_IsError(exception));
    JS_FreeValue(ctx, exception);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);

    JSSharedArrayBufferFunctions funcs = {
        .sab_alloc = sab_test_alloc,
        .sab_free = sab_test_free,
        .sab_dup = NULL,
        .sab_opaque = NULL,
    };

    rt = new_runtime();
    JS_SetSharedArrayBufferFunctions(rt, &funcs);
    ctx = JS_NewContext(rt);
    ret = eval(ctx,
               "const sab = new SharedArrayBuffer(16, { maxByteLength: 16384 });"
               "const u8 = new Uint8Array(sab);"
               "sab.grow(16384);"
               "u8[1024] === 0 && u8.byteLength === 16384");
    assert(!JS_IsException(ret));
    assert(JS_IsBool(ret));
    assert(JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void get_uint8array(void)
{
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue val;
    uint8_t *p;
    size_t size;
    uint8_t buf[3] = { 1, 2, 3 };

    val = eval(ctx, "new Uint8Array(0)");
    assert(!JS_IsException(val));
    p = JS_GetUint8Array(ctx, &size, val);
    assert(p != NULL);
    assert(size == 0);
    JS_FreeValue(ctx, val);

    val = JS_NewUint8Array(ctx, NULL, 0, NULL, NULL, false);
    assert(!JS_IsException(val));
    p = JS_GetUint8Array(ctx, &size, val);
    assert(p != NULL);
    assert(size == 0);
    JS_FreeValue(ctx, val);

    val = JS_NewUint8ArrayCopy(ctx, NULL, 0);
    assert(!JS_IsException(val));
    p = JS_GetUint8Array(ctx, &size, val);
    assert(p != NULL);
    assert(size == 0);
    JS_FreeValue(ctx, val);

    val = JS_NewUint8ArrayCopy(ctx, buf, sizeof(buf));
    assert(!JS_IsException(val));
    p = JS_GetUint8Array(ctx, &size, val);
    assert(p != NULL);
    assert(size == 3);
    assert(p[0] == 1 && p[1] == 2 && p[2] == 3);
    JS_FreeValue(ctx, val);

    val = eval(ctx, "new Uint8Array([4, 5, 6])");
    assert(!JS_IsException(val));
    p = JS_GetUint8Array(ctx, &size, val);
    assert(p != NULL);
    assert(size == 3);
    assert(p[0] == 4 && p[1] == 5 && p[2] == 6);
    JS_FreeValue(ctx, val);

    val = eval(ctx, "new Int32Array(4)");
    assert(!JS_IsException(val));
    p = JS_GetUint8Array(ctx, &size, val);
    assert(p == NULL);
    assert(size == 0);
    JS_FreeValue(ctx, val);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

// https://github.com/quickjs-ng/quickjs/issues/1894
static void typed_array_track_rab_length(void)
{
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue val, ab;
    size_t off, len;
    uint8_t *p;

    val = eval(ctx, "ab = new ArrayBuffer(64, {maxByteLength: 1024});"
                    "u8 = new Uint8Array(ab);"
                    "ab.resize(7);"
                    "u8");
    assert(!JS_IsException(val));
    ab = JS_GetTypedArrayBuffer(ctx, val, &off, &len, NULL);
    assert(!JS_IsException(ab));
    JS_FreeValue(ctx, ab);
    assert(off == 0);
    assert(len == 7);
    p = JS_GetUint8Array(ctx, &len, val);
    assert(p != NULL);
    assert(len == 7);
    JS_FreeValue(ctx, val);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void new_symbol(void)
{
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue sym, ret;

    /* Local symbol with NULL description -> Symbol() */
    sym = JS_NewSymbol(ctx, NULL, false);
    assert(!JS_IsException(sym));
    assert(JS_IsSymbol(sym));
    JS_SetPropertyStr(ctx, global, "sym_local_null", sym);

    ret = eval(ctx, "typeof sym_local_null === 'symbol' && sym_local_null.description === undefined && Symbol.keyFor(sym_local_null) === undefined");
    assert(JS_IsBool(ret));
    assert(JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);

    /* Global symbol with NULL description -> Symbol.for() -> Symbol.for('undefined') */
    sym = JS_NewSymbol(ctx, NULL, true);
    assert(!JS_IsException(sym));
    assert(JS_IsSymbol(sym));
    JS_SetPropertyStr(ctx, global, "sym_global_null", sym);

    ret = eval(ctx, "typeof sym_global_null === 'symbol' && sym_global_null.description === 'undefined' && Symbol.keyFor(sym_global_null) === 'undefined'");
    assert(JS_IsBool(ret));
    assert(JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);

    /* Local symbol with description -> Symbol('test_local') */
    sym = JS_NewSymbol(ctx, "test_local", false);
    assert(!JS_IsException(sym));
    assert(JS_IsSymbol(sym));
    JS_SetPropertyStr(ctx, global, "sym_local_str", sym);

    ret = eval(ctx, "sym_local_str.description === 'test_local' && Symbol.keyFor(sym_local_str) === undefined");
    assert(JS_IsBool(ret));
    assert(JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);

    /* Global symbol with description -> Symbol.for('test_global') */
    sym = JS_NewSymbol(ctx, "test_global", true);
    assert(!JS_IsException(sym));
    assert(JS_IsSymbol(sym));
    JS_SetPropertyStr(ctx, global, "sym_global_str", sym);

    ret = eval(ctx, "sym_global_str.description === 'test_global' && Symbol.keyFor(sym_global_str) === 'test_global'");
    assert(JS_IsBool(ret));
    assert(JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);

    JS_FreeValue(ctx, global);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void bulk_free_macros(void) {
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);

    JSValue val0 = JS_NewObject(ctx);
    JSValue val1 = JS_NewArray(ctx);
    JSValue val2 = JS_NewDate(ctx, 0.0);
    
    JSMemoryUsage mem_usage;
    JS_ComputeMemoryUsage(rt, &mem_usage);
    int obj_count = mem_usage.obj_count;

    JS_FreeValues(ctx, val0, val1);
    JS_FreeValuesRT(rt, val2);

    // silly atoms to ensure qjs doesn't find built-ins that match
    JSAtom atom0 = JS_NewAtom(ctx, "ALL!!");
    JSAtom atom1 = JS_NewAtom(ctx, "YOUR!!");
    JSAtom atom2 = JS_NewAtom(ctx, "ATOMS!!");
    JSAtom atom3 = JS_NewAtom(ctx, "ARE!!");
    JSAtom atom4 = JS_NewAtom(ctx, "BELONG!!");
    JSAtom atom5 = JS_NewAtom(ctx, "TO US!!");

    JS_ComputeMemoryUsage(rt, &mem_usage);
    assert((obj_count - 3) == mem_usage.obj_count);
    int atom_count = mem_usage.atom_count;

    JS_FreeAtoms(ctx, atom1, atom3, atom4);
    JS_FreeAtomsRT(rt, atom0, atom2, atom5);

    JS_ComputeMemoryUsage(rt, &mem_usage);
    assert((atom_count - 6) == mem_usage.atom_count);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static int detach_free_count;

static void *detach_realloc_func(JSRuntime *rt, void *opaque, void *ptr,
                                 size_t size)
{
    if (size == 0) {
        detach_free_count++;
        free(ptr);
        return NULL;
    }
    return realloc(ptr, size);
}

static void detach_array_buffer_free_once(void)
{
    JSValue obj;
    uint8_t *buf;

    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);

    detach_free_count = 0;
    buf = malloc(8);
    obj = JS_NewArrayBuffer(ctx, buf, 8, /*max_len*/0, detach_realloc_func,
                            NULL, false);
    assert(JS_IsArrayBuffer(obj));

    /* detaching releases the backing store exactly once */
    JS_DetachArrayBuffer(ctx, obj);
    assert(detach_free_count == 1);

    /* finalizing the detached buffer must not release it a second time */
    JS_FreeValue(ctx, obj);
    assert(detach_free_count == 1);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void *realloc_array_buffer_data(JSRuntime *rt, void *opaque, void *ptr,
                                       size_t size)
{
    if (size == 0) {
        free(ptr);
        return NULL;
    }
    return realloc(ptr, size);
}

static void typed_array_sort_index_overflow(void)
{
    const size_t len = 0x40000010; /* 2**30 + 16 */
    JSMemoryUsage stats;
    JSValue global, buffer, ret;
    JSRuntime *rt;
    JSContext *ctx;
    uint8_t *buf;

    // the data is never read; real memory lets ASan catch heap corruption
    buf = calloc(1, len);
    rt = new_runtime();
    ctx = JS_NewContext(rt);

    buffer = JS_NewArrayBuffer(ctx, buf, len, /*max_len*/0,
                               realloc_array_buffer_data, NULL, false);
    assert(JS_IsArrayBuffer(buffer));
    global = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, global, "buf", buffer);
    JS_FreeValue(ctx, global);

    // make the 4 GB index array fail to allocate on 64 bit platforms too
    JS_ComputeMemoryUsage(rt, &stats);
    JS_SetMemoryLimit(rt, (size_t)stats.malloc_size + 1024 * 1024);

    ret = eval(ctx, "new Uint8Array(buf).sort((a, b) => a - b)");
    assert(JS_IsException(ret));
    assert(JS_HasException(ctx));
    JS_FreeValue(ctx, ret);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static int transfer_free_count;
static int transfer_realloc_count;

static void *transfer_realloc_func(JSRuntime *rt, void *opaque, void *ptr,
                                   size_t size)
{
    if (size == 0) {
        transfer_free_count++;
        free(ptr);
        return NULL;
    }
    transfer_realloc_count++;
    return realloc(ptr, size);
}

/* a realloc function that can only free, never resize */
static void *failing_realloc_func(JSRuntime *rt, void *opaque, void *ptr,
                                  size_t size)
{
    if (size == 0) {
        transfer_free_count++;
        free(ptr);
    }
    return NULL;
}

static JSValue make_external_ab(JSContext *ctx, uint8_t **pbuf, size_t len,
                                size_t max_len,
                                JSReallocArrayBufferDataFunc *realloc_func)
{
    uint8_t *buf = malloc(max_len > len ? max_len : len);
    memset(buf, 0xAB, len);
    JSValue obj = JS_NewArrayBuffer(ctx, buf, len, max_len, realloc_func, NULL,
                                    /*is_shared*/false);
    assert(JS_IsArrayBuffer(obj));
    JSValue global = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, global, "ab", JS_DupValue(ctx, obj));
    JS_FreeValue(ctx, global);
    *pbuf = buf;
    return obj;
}

static void transfer_external_array_buffer(void)
{
    JSValue obj, ret, exc, det;
    const char *s;
    uint8_t *buf, *p;
    size_t i, size;

    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);

    // same-length transfer succeeds and reuses the backing store; each variant
    // detaches the source, so use a fresh buffer per iteration
    {
        static const char *const exprs[] = {
            "ab.transfer()", "ab.transfer(8)", "ab.transferToFixedLength()",
            "ab.transferToFixedLength(8)", "ab.transferToImmutable()",
        };
        for (i = 0; i < countof(exprs); i++) {
            transfer_free_count = 0;
            transfer_realloc_count = 0;
            obj = make_external_ab(ctx, &buf, 8, /*max_len*/0,
                                   transfer_realloc_func);

            ret = eval(ctx, exprs[i]);
            assert(!JS_IsException(ret));
            assert(JS_IsArrayBuffer(ret));
            assert(transfer_realloc_count == 0);
            p = JS_GetArrayBuffer(ctx, &size, ret);
            assert(p == buf);
            assert(size == 8);
            assert(p[0] == 0xAB && p[7] == 0xAB);
            det = eval(ctx, "ab.detached");
            assert(JS_IsBool(det));
            assert(JS_VALUE_GET_BOOL(det));
            JS_FreeValue(ctx, det);
            assert(transfer_free_count == 0);
            JS_FreeValue(ctx, ret);
            assert(transfer_free_count == 1);

            ret = eval(ctx, "globalThis.ab = undefined");
            JS_FreeValue(ctx, ret);
            JS_FreeValue(ctx, obj);
            assert(transfer_free_count == 1);
        }
    }

    // a length-changing transfer resizes the external store through the
    // realloc function and hands it over to the new ArrayBuffer
    {
        static const struct {
            const char *code;
            size_t len;
        } cases[] = {
            { "ab.transfer(4)", 4 },
            { "ab.transfer(16)", 16 },
            { "ab.transferToFixedLength(4)", 4 },
            { "ab.transferToImmutable(16)", 16 },
        };
        for (i = 0; i < countof(cases); i++) {
            transfer_free_count = 0;
            transfer_realloc_count = 0;
            obj = make_external_ab(ctx, &buf, 8, /*max_len*/0,
                                   transfer_realloc_func);

            ret = eval(ctx, cases[i].code);
            assert(!JS_IsException(ret));
            assert(JS_IsArrayBuffer(ret));
            assert(transfer_realloc_count == 1);
            assert(transfer_free_count == 0);
            p = JS_GetArrayBuffer(ctx, &size, ret);
            assert(size == cases[i].len);
            assert(p[0] == 0xAB && p[3] == 0xAB);
            if (cases[i].len > 8)
                assert(p[8] == 0 && p[15] == 0); // the grown tail is zeroed
            det = eval(ctx, "ab.detached");
            assert(JS_IsBool(det));
            assert(JS_VALUE_GET_BOOL(det));
            JS_FreeValue(ctx, det);

            // the source handed the store over; releasing the new AB frees it
            JS_FreeValue(ctx, ret);
            assert(transfer_free_count == 1);

            ret = eval(ctx, "globalThis.ab = undefined");
            JS_FreeValue(ctx, ret);
            JS_FreeValue(ctx, obj);
            assert(transfer_free_count == 1);
        }
    }

    // a transfer that fails to realloc throws and leaves the source alone
    {
        transfer_free_count = 0;
        obj = make_external_ab(ctx, &buf, 8, /*max_len*/0,
                               failing_realloc_func);

        ret = eval(ctx, "ab.transfer(16)");
        assert(JS_IsException(ret));
        JS_FreeValue(ctx, ret);
        exc = JS_GetException(ctx);
        assert(JS_IsError(exc));
        s = JS_ToCString(ctx, exc);
        assert(s);
        assert(strstr(s, "out of memory"));
        JS_FreeCString(ctx, s);
        JS_FreeValue(ctx, exc);

        det = eval(ctx, "ab.detached");
        assert(JS_IsBool(det));
        assert(!JS_VALUE_GET_BOOL(det));
        JS_FreeValue(ctx, det);
        p = JS_GetArrayBuffer(ctx, &size, obj);
        assert(p == buf && size == 8 && p[0] == 0xAB);
        assert(transfer_free_count == 0);

        ret = eval(ctx, "globalThis.ab = undefined");
        JS_FreeValue(ctx, ret);
        JS_FreeValue(ctx, obj);
        assert(transfer_free_count == 1);
    }

    // transfer(0) changes the length but doesn't realloc: it detaches the
    // source (freeing the external store) and yields a fresh empty AB
    {
        transfer_free_count = 0;
        transfer_realloc_count = 0;
        obj = make_external_ab(ctx, &buf, 8, /*max_len*/0,
                               transfer_realloc_func);

        ret = eval(ctx, "ab.transfer(0)");
        assert(!JS_IsException(ret));
        assert(JS_IsArrayBuffer(ret));
        p = JS_GetArrayBuffer(ctx, &size, ret);
        assert(size == 0);
        assert(transfer_free_count == 1);
        JS_FreeValue(ctx, ret);

        det = eval(ctx, "ab.detached");
        assert(JS_IsBool(det));
        assert(JS_VALUE_GET_BOOL(det));
        JS_FreeValue(ctx, det);

        ret = eval(ctx, "globalThis.ab = undefined");
        JS_FreeValue(ctx, ret);
        JS_FreeValue(ctx, obj);
        assert(transfer_free_count == 1);
    }

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void resize_external_array_buffer(void)
{
    JSValue obj, global, ret, exc, det;
    const char *s;
    uint8_t *buf, *p;
    size_t size;

    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);

    transfer_free_count = 0;
    transfer_realloc_count = 0;
    obj = make_external_ab(ctx, &buf, 8, /*max_len*/16, transfer_realloc_func);

    ret = eval(ctx, "ab.resizable && ab.maxByteLength === 16");
    assert(JS_IsBool(ret));
    assert(JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);

    // growing reallocs through the callback and zeroes the new tail
    ret = eval(ctx, "ab.resize(16), ab.byteLength");
    assert(!JS_IsException(ret));
    assert(JS_VALUE_GET_INT(ret) == 16);
    JS_FreeValue(ctx, ret);
    assert(transfer_realloc_count == 1);
    p = JS_GetArrayBuffer(ctx, &size, obj);
    assert(size == 16);
    assert(p[0] == 0xAB && p[7] == 0xAB);
    assert(p[8] == 0 && p[15] == 0);

    // and so does shrinking
    ret = eval(ctx, "ab.resize(4), ab.byteLength");
    assert(!JS_IsException(ret));
    assert(JS_VALUE_GET_INT(ret) == 4);
    JS_FreeValue(ctx, ret);
    assert(transfer_realloc_count == 2);
    p = JS_GetArrayBuffer(ctx, &size, obj);
    assert(size == 4);
    assert(p[0] == 0xAB && p[3] == 0xAB);

    // resizing past maxByteLength still throws, without calling the callback
    ret = eval(ctx, "ab.resize(17)");
    assert(JS_IsException(ret));
    JS_FreeValue(ctx, ret);
    exc = JS_GetException(ctx);
    s = JS_ToCString(ctx, exc);
    assert(s);
    assert(strstr(s, "invalid array buffer length"));
    JS_FreeCString(ctx, s);
    JS_FreeValue(ctx, exc);
    assert(transfer_realloc_count == 2);

    // a resizable external AB carries its maxByteLength across a transfer
    ret = eval(ctx, "ab.transfer(8)");
    assert(!JS_IsException(ret));
    assert(transfer_realloc_count == 3);
    det = eval(ctx, "ab.detached");
    assert(JS_IsBool(det));
    assert(JS_VALUE_GET_BOOL(det));
    JS_FreeValue(ctx, det);
    global = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, global, "ab2", ret);
    JS_FreeValue(ctx, global);
    ret = eval(ctx, "ab2.resizable && ab2.maxByteLength === 16");
    assert(JS_IsBool(ret));
    assert(JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);
    ret = eval(ctx, "ab2.resize(16), ab2.byteLength");
    assert(!JS_IsException(ret));
    assert(JS_VALUE_GET_INT(ret) == 16);
    JS_FreeValue(ctx, ret);
    assert(transfer_realloc_count == 4);

    assert(transfer_free_count == 0);
    ret = eval(ctx, "globalThis.ab = globalThis.ab2 = undefined");
    JS_FreeValue(ctx, ret);
    JS_FreeValue(ctx, obj);
    assert(transfer_free_count == 1);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

// hand the buffer over to the runtime allocator, like quickjs does with
// its own ArrayBuffers
static void *runtime_realloc_func(JSRuntime *rt, void *opaque, void *ptr,
                                  size_t size)
{
    return js_realloc_rt(rt, ptr, size);
}

static void transfer_default_managed_array_buffer(void)
{
    JSValue obj, global, ret, det;
    uint8_t *buf, *p;
    size_t size;

    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);

    buf = js_malloc(ctx, 8);
    memset(buf, 0xAB, 8);
    obj = JS_NewArrayBuffer(ctx, buf, 8, /*max_len*/0,
                            runtime_realloc_func, NULL, false);
    assert(JS_IsArrayBuffer(obj));
    global = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, global, "ab", JS_DupValue(ctx, obj));
    JS_FreeValue(ctx, global);

    ret = eval(ctx, "ab.transfer(16)");
    assert(!JS_IsException(ret));
    assert(JS_IsArrayBuffer(ret));
    p = JS_GetArrayBuffer(ctx, &size, ret);
    assert(size == 16);
    assert(p[0] == 0xAB && p[7] == 0xAB);
    assert(p[8] == 0 && p[15] == 0);
    det = eval(ctx, "ab.detached");
    assert(JS_IsBool(det));
    assert(JS_VALUE_GET_BOOL(det));
    JS_FreeValue(ctx, det);
    JS_FreeValue(ctx, ret);
    ret = eval(ctx, "globalThis.ab = undefined");
    JS_FreeValue(ctx, ret);
    JS_FreeValue(ctx, obj);

    buf = js_malloc(ctx, 8);
    memset(buf, 0xCD, 8);
    obj = JS_NewArrayBuffer(ctx, buf, 8, /*max_len*/0,
                            runtime_realloc_func, NULL, false);
    global = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, global, "ab", JS_DupValue(ctx, obj));
    JS_FreeValue(ctx, global);

    ret = eval(ctx, "ab.transferToFixedLength(4)");
    assert(!JS_IsException(ret));
    p = JS_GetArrayBuffer(ctx, &size, ret);
    assert(size == 4);
    assert(p[0] == 0xCD && p[3] == 0xCD);
    JS_FreeValue(ctx, ret);
    ret = eval(ctx, "globalThis.ab = undefined");
    JS_FreeValue(ctx, ret);
    JS_FreeValue(ctx, obj);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void get_class_name(void)
{
    static const struct {
        const char *code;
        const char *name;
    } builtins[] = {
        { "({})",               "Object" },
        { "[]",                 "Array" },
        { "new Error()",        "Error" },
        { "new Date()",         "Date" },
        { "/re/",               "RegExp" },
        { "new Map()",          "Map" },
        { "new ArrayBuffer(0)", "ArrayBuffer" },
        { "new Uint8Array(0)",  "Uint8Array" },
        { "(function(){})",     "Function" },
    };
    JSClassDef def = (JSClassDef){ .class_name = "MyClass" };
    JSClassID class_id, unregistered_class_id;
    JSAtom atom, expected;
    JSRuntime *rt;
    JSContext *ctx;
    const char *s;
    JSValue obj;
    size_t i;

    rt = new_runtime();
    class_id = 0;
    JS_NewClassID(rt, &class_id);
    assert(0 == JS_NewClass(rt, class_id, &def));

    /* handed out by JS_NewClassID() but never passed to JS_NewClass() */
    unregistered_class_id = 0;
    JS_NewClassID(rt, &unregistered_class_id);

    ctx = JS_NewContext(rt);

    /* the name of a class registered from C, not its class id */
    expected = JS_NewAtom(ctx, "MyClass");
    atom = JS_GetClassName(rt, class_id);
    assert(atom == expected);
    s = JS_AtomToCString(ctx, atom);
    assert(s);
    assert(!strcmp(s, "MyClass"));
    JS_FreeCString(ctx, s);
    JS_FreeAtom(ctx, atom);
    JS_FreeAtom(ctx, expected);

    /* the names of the built-in classes */
    for (i = 0; i < countof(builtins); i++) {
        obj = eval(ctx, builtins[i].code);
        assert(!JS_IsException(obj));
        atom = JS_GetClassName(rt, JS_GetClassID(obj));
        assert(atom != JS_ATOM_NULL);
        s = JS_AtomToCString(ctx, atom);
        assert(s);
        assert(!strcmp(s, builtins[i].name));
        JS_FreeCString(ctx, s);
        JS_FreeAtom(ctx, atom);
        JS_FreeValue(ctx, obj);
    }

    /* class ids without a registered class have no name */
    assert(JS_ATOM_NULL == JS_GetClassName(rt, JS_INVALID_CLASS_ID));
    assert(JS_ATOM_NULL == JS_GetClassName(rt, unregistered_class_id));
    assert(JS_ATOM_NULL == JS_GetClassName(rt, class_id + 4096));

    // JS_GetClassName() returns a new reference
    for (i = 0; i < 64; i++)
        JS_FreeAtom(ctx, JS_GetClassName(rt, class_id));
    atom = JS_GetClassName(rt, class_id);
    s = JS_AtomToCString(ctx, atom);
    assert(s);
    assert(!strcmp(s, "MyClass"));
    JS_FreeCString(ctx, s);
    JS_FreeAtom(ctx, atom);

    // every class has a name, not its class id spelled out as an atom
    {
        JSClassID id;
        int registered = 0;

        for (id = 1; id < class_id + 16; id++) {
            char decimal[32];
            if (!JS_IsRegisteredClass(rt, id))
                continue;
            registered++;
            atom = JS_GetClassName(rt, id);
            assert(atom != JS_ATOM_NULL);
            s = JS_AtomToCString(ctx, atom);
            assert(s);
            // a few internal classes are deliberately unnamed, but none is
            // named after a number
            snprintf(decimal, sizeof(decimal), "%u", (unsigned)id);
            assert(strcmp(s, decimal));
            assert(s[0] < '0' || s[0] > '9');
            JS_FreeCString(ctx, s);
            JS_FreeAtom(ctx, atom);
        }
        /* the built-ins alone are far more than this */
        assert(registered > 20);
    }

    // classes with the same name share the atom, in any context
    {
        JSClassDef def2 = (JSClassDef){ .class_name = "MyClass" };
        JSClassID class_id2 = 0;
        JSContext *ctx2;
        JSAtom a1, a2;

        JS_NewClassID(rt, &class_id2);
        assert(0 == JS_NewClass(rt, class_id2, &def2));
        assert(class_id2 != class_id);

        a1 = JS_GetClassName(rt, class_id);
        a2 = JS_GetClassName(rt, class_id2);
        assert(a1 == a2);
        JS_FreeAtom(ctx, a1);
        JS_FreeAtom(ctx, a2);

        ctx2 = JS_NewContext(rt);
        a1 = JS_GetClassName(rt, class_id);
        a2 = JS_GetClassName(rt, class_id);
        assert(a1 == a2);
        JS_FreeAtom(ctx2, a1);
        JS_FreeAtom(ctx2, a2);
        JS_FreeContext(ctx2);
    }

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

void object_from(void)
{
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue t0 = JS_NewObject(ctx);
    assert(!JS_IsException(t0));
    assert(JS_IsObject(t0));
    JSAtom prop = JS_NewAtomLen(ctx, "prop", 4);
    assert(prop != JS_ATOM_NULL);
    JSValue val = JS_NULL;
    JSValue t1 = JS_NewObjectFrom(ctx, 1, &prop, &val);
    assert(!JS_IsException(t1));
    assert(JS_IsObject(t1));
    uint32_t old_shape_hash_count = js_std_cmd(/*GetShapeHashCount*/4, rt);
    JSValue t2 = JS_NewObjectFrom(ctx, 1, &prop, &val);
    assert(!JS_IsException(t2));
    assert(JS_IsObject(t2));
    uint32_t new_shape_hash_count = js_std_cmd(/*GetShapeHashCount*/4, rt);
    assert(old_shape_hash_count == new_shape_hash_count);
    JS_FreeAtom(ctx, prop);
    JS_FreeValue(ctx, t2);
    JS_FreeValue(ctx, t1);
    JS_FreeValue(ctx, t0);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

void add_intrinsic_bigint(void)
{
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContextRaw(rt);
    JS_AddIntrinsicBaseObjects(ctx);
    JS_AddIntrinsicBigInt(ctx);
    assert(!JS_HasException(ctx));
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

void new_typed_array(void)
{
    JSValueConst argv[4];
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    uint8_t *buf = js_malloc(ctx, 8);
    JSValue ab = JS_NewArrayBuffer(ctx, buf, 8, /*max_len*/0, NULL, NULL, false);
    assert(JS_IsArrayBuffer(ab));
    for (int argc = 0; argc < (int)countof(argv); argc++) {
        JSValue ret = JS_NewTypedArray(ctx, argc, argv, JS_TYPED_ARRAY_UINT8);
        assert(!JS_IsException(ret));
        assert(JS_IsObject(ret));
        JS_FreeValue(ctx, ret);
        argv[argc] = JS_UNDEFINED;
        argv[0] = ab;
    }
    JS_FreeValue(ctx, ab);
    js_free(ctx, buf);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

void private_symbols(void)
{
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue pub = JS_NewSymbol(ctx, "public", /*is_global*/false);
    JSValue priv = JS_NewPrivateSymbol(ctx, "private");
    assert(JS_IsSymbol(pub));
    assert(JS_IsSymbol(priv));
    JSValue obj = JS_NewObject(ctx);
    assert(JS_IsObject(obj));
    assert(true == JS_SetPropertyValue(ctx, obj, pub, JS_TRUE, JS_PROP_C_W_E));
    assert(true == JS_SetPropertyValue(ctx, obj, priv, JS_FALSE, JS_PROP_C_W_E));
    JSValue global_object = JS_GetGlobalObject(ctx);
    assert(true == JS_SetPropertyStr(ctx, global_object, "o", JS_DupValue(ctx, obj)));
    JS_FreeValue(ctx, global_object);
    JSValue result = eval(ctx, "Object.getOwnPropertySymbols(o)");
    assert(JS_IsArray(result));
    int64_t length = -1;
    assert(0 == JS_GetLength(ctx, result, &length));
    assert(length == 1);
    JSValue item = JS_GetPropertyUint32(ctx, result, 0);
    assert(JS_IsSymbol(item));
    assert(JS_IsSameValue(ctx, item, pub));
    JS_FreeValue(ctx, item);
    JS_FreeValue(ctx, result);
    result = JS_GetPropertyValue(ctx, obj, JS_DupValue(ctx, pub));
    assert(JS_IsBool(result));
    assert(JS_IsSameValue(ctx, result, JS_TRUE));
    result = JS_GetPropertyValue(ctx, obj, JS_DupValue(ctx, priv));
    assert(JS_IsBool(result));
    assert(JS_IsSameValue(ctx, result, JS_FALSE));
    JS_FreeValue(ctx, obj);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

// https://github.com/quickjs-ng/quickjs/issues/1724
// Trusted Types style eval() lockdown: an object is trusted when it has
// a private symbol only C code can see, whose value is the code.
struct dynamic_code_state {
    JSValue brand;
    int get_calls;
    int compile_calls;
    bool throw_in_get;
    bool fail_silently;
    JSCompileType type;
    int param_count;
    char code_string[128];
    char body_string[64];
};

static JSValue dynamic_code_trusted(JSContext *ctx, JSValueConst this_val,
                                    int argc, JSValueConst *argv, int magic,
                                    JSValueConst *func_data)
{
    JSValue obj = JS_NewObject(ctx);
    assert(!JS_IsException(obj));
    assert(true == JS_SetPropertyValue(ctx, obj, JS_DupValue(ctx, func_data[0]),
                                       JS_DupValue(ctx, argv[0]), 0));
    return obj;
}

static JSValue dynamic_code_get(JSContext *ctx, JSValueConst obj, void *opaque)
{
    struct dynamic_code_state *s = opaque;

    s->get_calls++;
    if (s->throw_in_get)
        return JS_ThrowRangeError(ctx, "from get_code_for_eval");
    // JS_UNDEFINED when the brand is absent, meaning "no code"
    return JS_GetPropertyValue(ctx, obj, JS_DupValue(ctx, s->brand));
}

static bool dynamic_code_is_trusted(JSContext *ctx,
                                    struct dynamic_code_state *s,
                                    JSValueConst val)
{
    if (!JS_IsObject(val))
        return false;
    JSAtom atom = JS_ValueToAtom(ctx, s->brand);
    int ret = JS_HasProperty(ctx, val, atom);
    JS_FreeAtom(ctx, atom);
    assert(ret >= 0);
    return ret;
}

static void dynamic_code_copy(JSContext *ctx, char *buf, size_t size,
                              JSValueConst val)
{
    const char *str = JS_ToCString(ctx, val);
    assert(str);
    snprintf(buf, size, "%s", str);
    JS_FreeCString(ctx, str);
}

static int dynamic_code_check(JSContext *ctx, const JSCompileInfo *info,
                              void *opaque)
{
    struct dynamic_code_state *s = opaque;
    int i;

    s->compile_calls++;
    s->type = info->type;
    s->param_count = info->param_count;
    dynamic_code_copy(ctx, s->code_string, sizeof(s->code_string),
                      info->code_string);
    dynamic_code_copy(ctx, s->body_string, sizeof(s->body_string),
                      info->body_string);
    if (info->type != JS_COMPILE_FUNCTION) {
        assert(0 == info->param_count);
        assert(JS_IsSameValue(ctx, info->code_string, info->body_string));
    }
    for (i = 0; i < info->param_count; i++)
        assert(JS_IsString(info->param_strings[i]));
    if (s->fail_silently)
        return -1;
    for (i = 0; i < info->param_count; i++)
        if (!dynamic_code_is_trusted(ctx, s, info->param_args[i]))
            goto untrusted;
    if (dynamic_code_is_trusted(ctx, s, info->body_arg))
        return 0;
untrusted:
    JS_ThrowTypeError(ctx, "untrusted code");
    return -1;
}

static void dynamic_code_expect(JSContext *ctx, const char *code,
                                int64_t expected)
{
    JSValue ret = eval(ctx, code);
    assert(!JS_IsException(ret));
    int64_t val = -1;
    assert(0 == JS_ToInt64(ctx, &val, ret));
    assert(expected == val);
    JS_FreeValue(ctx, ret);
}

static void dynamic_code_expect_throw(JSContext *ctx, const char *code,
                                      const char *name)
{
    JSValue ret = eval(ctx, code);
    assert(JS_IsException(ret));
    JSValue exc = JS_GetException(ctx);
    JSValue val = JS_GetPropertyStr(ctx, exc, "name");
    const char *str = JS_ToCString(ctx, val);
    assert(str);
    assert(!strcmp(str, name));
    JS_FreeCString(ctx, str);
    JS_FreeValue(ctx, val);
    JS_FreeValue(ctx, exc);
}

static void dynamic_code_hooks(void)
{
    static const JSDynamicCodeHooks hooks = {
        .get_code_for_eval = dynamic_code_get,
        .ensure_can_compile = dynamic_code_check,
    };
    struct dynamic_code_state s = {0};
    JSRuntime *rt = new_runtime();
    JSContext *ctx = JS_NewContext(rt);
    s.brand = JS_NewPrivateSymbol(ctx, "trusted");
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue fun = JS_NewCFunctionData(ctx, dynamic_code_trusted, 1, 0, 1,
                                      (JSValueConst *)&s.brand);
    assert(true == JS_SetPropertyStr(ctx, global, "trusted", fun));
    JS_FreeValue(ctx, global);
    // JS_Eval is not subject to the hooks
    JS_SetDynamicCodeHooks(rt, &hooks, &s);
    // the brand is invisible to JS
    dynamic_code_expect(ctx, "Reflect.ownKeys(trusted('1')).length", 0);
    // direct eval
    dynamic_code_expect_throw(ctx, "eval('1+1')", "TypeError");
    assert(JS_COMPILE_DIRECT_EVAL == s.type);
    assert(!strcmp(s.code_string, "1+1"));
    dynamic_code_expect(ctx, "eval(trusted('2+2'))", 4);
    assert(JS_COMPILE_DIRECT_EVAL == s.type);
    assert(!strcmp(s.code_string, "2+2"));
    dynamic_code_expect(ctx, "(function() { let x = 5; return eval(trusted('x')) })()", 5);
    dynamic_code_expect(ctx, "eval.apply(null, [trusted('6')])", 6);
    assert(JS_COMPILE_INDIRECT_EVAL == s.type);
    // indirect eval
    dynamic_code_expect_throw(ctx, "(0, eval)('1+1')", "TypeError");
    assert(JS_COMPILE_INDIRECT_EVAL == s.type);
    dynamic_code_expect(ctx, "(0, eval)(trusted('3+4'))", 7);
    assert(JS_COMPILE_INDIRECT_EVAL == s.type);
    // non-code values are returned as-is, without a compile check
    s.compile_calls = 0;
    s.get_calls = 0;
    dynamic_code_expect(ctx, "eval(8)", 8);
    dynamic_code_expect(ctx, "let o = {}; +(eval(o) === o)", 1);
    dynamic_code_expect(ctx, "let p = {[Symbol('trusted')]: '1'}; +(eval(p) === p)", 1);
    assert(0 == s.compile_calls);
    assert(2 == s.get_calls);
    // function constructors
    dynamic_code_expect_throw(ctx, "Function('return 1')", "TypeError");
    assert(JS_COMPILE_FUNCTION == s.type);
    assert(0 == s.param_count);
    assert(!strcmp(s.body_string, "return 1"));
    dynamic_code_expect_throw(ctx, "new Function()", "TypeError");
    assert(0 == s.param_count);
    assert(!strcmp(s.body_string, ""));
    assert(!strcmp(s.code_string, "function anonymous(\n) {\n\n}"));
    dynamic_code_expect_throw(ctx, "Function('a', trusted('return a'))", "TypeError");
    assert(1 == s.param_count);
    dynamic_code_expect(ctx, "Function(trusted('a'), trusted('b'), trusted('return a+b'))(40, 2)", 42);
    assert(JS_COMPILE_FUNCTION == s.type);
    assert(2 == s.param_count);
    assert(!strcmp(s.code_string, "function anonymous(a,b\n) {\nreturn a+b\n}"));
    assert(!strcmp(s.body_string, "return a+b"));
    dynamic_code_expect(ctx, "Object.getPrototypeOf(function*(){}).constructor(trusted('yield 9'))().next().value", 9);
    assert(!strcmp(s.code_string, "function* anonymous(\n) {\nyield 9\n}"));
    dynamic_code_expect(ctx, "+(Object.getPrototypeOf(async function(){}).constructor(trusted('')) instanceof Function)", 1);
    assert(!strcmp(s.code_string, "async function anonymous(\n) {\n\n}"));
    dynamic_code_expect(ctx, "+(Object.getPrototypeOf(async function*(){}).constructor(trusted('')) instanceof Function)", 1);
    assert(!strcmp(s.code_string, "async function* anonymous(\n) {\n\n}"));
    // untrusted objects are converted with ToString before the check
    dynamic_code_expect(ctx,
                        "globalThis.n = 0;"
                        "try { Function({toString() { n++; return 'x' }}, '') } catch {}"
                        "n", 1);
    // hook errors
    s.throw_in_get = true;
    dynamic_code_expect_throw(ctx, "eval(trusted('1'))", "RangeError");
    dynamic_code_expect_throw(ctx, "Function(trusted('1'))", "RangeError");
    s.throw_in_get = false;
    s.fail_silently = true;
    dynamic_code_expect_throw(ctx, "eval(trusted('1'))", "EvalError");
    dynamic_code_expect_throw(ctx, "Function(trusted('1'))", "EvalError");
    s.fail_silently = false;
    // only get_code_for_eval
    JS_SetDynamicCodeHooks(rt, &(JSDynamicCodeHooks){
        .get_code_for_eval = dynamic_code_get,
    }, &s);
    dynamic_code_expect(ctx, "eval(trusted('10')) + eval('1')", 11);
    // no hooks
    JS_SetDynamicCodeHooks(rt, NULL, NULL);
    dynamic_code_expect(ctx, "eval('1+1')", 2);
    dynamic_code_expect(ctx, "let t = trusted('1'); +(eval(t) === t)", 1);
    dynamic_code_expect(ctx, "Function('return 12')()", 12);
    JS_FreeValue(ctx, s.brand);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

// https://github.com/quickjs-ng/quickjs/issues/1181
// JS_NewContext() must fail cleanly, not crash or leak, whichever of its
// allocations runs out of memory.
static void new_context_low_memory(void)
{
    JSMemoryUsage stats;
    size_t base, headroom;
    JSRuntime *rt;
    JSContext *ctx;
    int all, ok;

    all = ok = 0;
    rt = new_runtime();
    JS_ComputeMemoryUsage(rt, &stats);
    base = (size_t)stats.malloc_size;
    // Small steps first, so that each of the first allocations gets its turn
    // to fail, then bigger ones until a few contexts fit.
    for (headroom = 0; ok < 4 && headroom < 4 * 1024 * 1024;
         headroom += headroom < 8192 ? 8 : 1024) {
        JS_SetMemoryLimit(rt, base + headroom);
        ctx = JS_NewContext(rt); // expected to fail, not to crash
        if (ctx) {
            JS_FreeContext(ctx);
            ok++;
        }
        all++;
    }
    JS_SetMemoryLimit(rt, 0);
    JS_FreeRuntime(rt);
    assert(ok > 0);     // expect some successes...
    assert(ok < all);   // ...but not all
}

// running out of memory in JSON.stringify must not leak the array element
// that was being converted
static void json_stringify_oom(void)
{
    static const char setup_code[] =
        "globalThis.f = () => JSON.stringify([{}]);\n"
        "f();\n"; // JSON.stringify is set up on first access, do it now
    JSValue global_object, func, ret;
    JSMemoryUsage stats;
    uint32_t headroom;
    JSRuntime *rt;
    JSContext *ctx;

    rt = new_runtime();
    ctx = JS_NewContext(rt);
    global_object = JS_GetGlobalObject(ctx);

    ret = eval(ctx, setup_code);
    assert(!JS_IsException(ret));
    JS_FreeValue(ctx, ret);

    func = JS_GetPropertyStr(ctx, global_object, "f");
    assert(JS_IsFunction(ctx, func));

    for (headroom = 0; headroom < 2048; headroom++) {
        JS_ComputeMemoryUsage(rt, &stats);
        JS_SetMemoryLimit(rt, (size_t)stats.malloc_size + headroom);
        ret = JS_Call(ctx, func, JS_UNDEFINED, 0, NULL);
        JS_SetMemoryLimit(rt, 0);
        JS_FreeValue(ctx, ret);
        JS_FreeValue(ctx, JS_GetException(ctx));
    }

    JS_FreeValue(ctx, func);
    JS_FreeValue(ctx, global_object);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

struct dynamic_import_state {
    int import_calls;
    int attribute_calls;
    bool defer;
    char *basename;
    char *filename;
    JSValue token;
    JSValue attributes;
};

static JSModuleDef *dynamic_import_loader(JSContext *ctx, const char *name,
                                          void *opaque, JSValueConst attributes)
{
    struct dynamic_import_state *s = opaque;
    if (!strcmp(name, "missing")) {
        JS_ThrowReferenceError(ctx, "no such module");
        return NULL;
    }
    if (JS_IsObject(attributes)) {
        JSValue type = JS_GetPropertyStr(ctx, attributes, "type");
        const char *str = JS_ToCString(ctx, type);
        assert(str);
        assert(!strcmp(str, "x"));
        JS_FreeCString(ctx, str);
        JS_FreeValue(ctx, type);
        s->attribute_calls++;
    }
    static const char code[] = "export const v = 42";
    JSValue ret = JS_Eval(ctx, code, strlen(code), name,
                          JS_EVAL_TYPE_MODULE|JS_EVAL_FLAG_COMPILE_ONLY);
    assert(!JS_IsException(ret));
    JSModuleDef *m = JS_VALUE_GET_PTR(ret);
    JS_FreeValue(ctx, ret);
    return m;
}

static void dynamic_import_func(JSContext *ctx, const char *basename,
                                const char *filename, JSValue token,
                                JSValueConst attributes, void *opaque)
{
    struct dynamic_import_state *s = opaque;
    s->import_calls++;
    if (s->defer) {
        s->basename = strdup(basename);
        s->filename = strdup(filename);
        assert(s->basename);
        assert(s->filename);
        s->token = token;
        s->attributes = JS_DupValue(ctx, attributes);
        return;
    }
    JSValue exception = JS_UNDEFINED;
    JSValue promise = JS_LoadModule(ctx, basename, filename, attributes);
    if (JS_IsException(promise))
        exception = JS_GetException(ctx);
    assert(0 == JS_FinishDynamicImport(ctx, token, promise, exception));
}

static JSRuntime *dynamic_import_runtime(struct dynamic_import_state *s)
{
    JSRuntime *rt = new_runtime();
    JS_SetModuleLoaderFunc2(rt, NULL, dynamic_import_loader, NULL, s);
    JS_SetDynamicImportFunc(rt, dynamic_import_func, s);
    return rt;
}

static void dynamic_import_drain_jobs(JSRuntime *rt)
{
    JSContext *ctx;
    while (JS_ExecutePendingJob(rt, &ctx) > 0)
        ;
}

static void dynamic_import_assert_namespace(JSContext *ctx, JSValueConst promise)
{
    assert(JS_PROMISE_FULFILLED == JS_PromiseState(ctx, promise));
    JSValue ns = JS_PromiseResult(ctx, promise);
    JSValue v = JS_GetPropertyStr(ctx, ns, "v");
    assert(JS_IsNumber(v));
    assert(42 == JS_VALUE_GET_INT(v));
    JS_FreeValue(ctx, v);
    JS_FreeValue(ctx, ns);
}

static void dynamic_import_sync_ok(void)
{
    struct dynamic_import_state s = {0};
    JSRuntime *rt = dynamic_import_runtime(&s);
    JSContext *ctx = JS_NewContext(rt);
    JSValue promise = eval(ctx, "import('dep', {with: {type: 'x'}})");
    assert(JS_PROMISE_PENDING == JS_PromiseState(ctx, promise));
    dynamic_import_drain_jobs(rt);
    assert(1 == s.import_calls);
    assert(1 == s.attribute_calls);
    dynamic_import_assert_namespace(ctx, promise);
    JS_FreeValue(ctx, promise);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void dynamic_import_sync_missing(void)
{
    struct dynamic_import_state s = {0};
    JSRuntime *rt = dynamic_import_runtime(&s);
    JSContext *ctx = JS_NewContext(rt);
    JSValue promise = eval(ctx, "import('missing')");
    dynamic_import_drain_jobs(rt);
    assert(1 == s.import_calls);
    assert(JS_PROMISE_REJECTED == JS_PromiseState(ctx, promise));
    JSValue reason = JS_PromiseResult(ctx, promise);
    assert(JS_IsError(reason));
    JS_FreeValue(ctx, reason);
    JS_FreeValue(ctx, promise);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void dynamic_import_deferred(void)
{
    struct dynamic_import_state s = {.defer = true};
    JSRuntime *rt = dynamic_import_runtime(&s);
    JSContext *ctx = JS_NewContext(rt);
    JSValue promise = eval(ctx, "import('dep', {with: {type: 'x'}})");
    dynamic_import_drain_jobs(rt);
    assert(1 == s.import_calls);
    assert(0 == s.attribute_calls);
    assert(JS_PROMISE_PENDING == JS_PromiseState(ctx, promise));
    // token and attributes must survive a collection while the import is parked
    JS_RunGC(rt);
    JSValue module_promise = JS_LoadModule(ctx, s.basename, s.filename,
                                           s.attributes);
    assert(!JS_IsException(module_promise));
    assert(0 == JS_FinishDynamicImport(ctx, s.token, module_promise,
                                       JS_UNDEFINED));
    JS_FreeValue(ctx, s.attributes);
    free(s.basename);
    free(s.filename);
    dynamic_import_drain_jobs(rt);
    assert(1 == s.attribute_calls);
    dynamic_import_assert_namespace(ctx, promise);
    JS_FreeValue(ctx, promise);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void dynamic_import_deferred_reject(void)
{
    struct dynamic_import_state s = {.defer = true};
    JSRuntime *rt = dynamic_import_runtime(&s);
    JSContext *ctx = JS_NewContext(rt);
    JSValue promise = eval(ctx, "import('dep')");
    dynamic_import_drain_jobs(rt);
    assert(JS_PROMISE_PENDING == JS_PromiseState(ctx, promise));
    JSValue error = JS_NewError(ctx);
    assert(1 == JS_SetPropertyStr(ctx, error, "tag", JS_NewInt32(ctx, 7)));
    assert(0 == JS_FinishDynamicImport(ctx, s.token, JS_EXCEPTION, error));
    JS_FreeValue(ctx, s.attributes);
    free(s.basename);
    free(s.filename);
    dynamic_import_drain_jobs(rt);
    assert(JS_PROMISE_REJECTED == JS_PromiseState(ctx, promise));
    JSValue reason = JS_PromiseResult(ctx, promise);
    JSValue tag = JS_GetPropertyStr(ctx, reason, "tag");
    assert(7 == JS_VALUE_GET_INT(tag));
    JS_FreeValue(ctx, tag);
    JS_FreeValue(ctx, reason);
    JS_FreeValue(ctx, promise);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

// a Map or Set must find its keys no matter what context it is used from
static void map_across_contexts(void)
{
    static const char make[] =
        "var m = new Map;"
        "for (var i = 0; i < 100; i++) m.set('k' + i, i);"
        "m";
    static const char use[] =
        "var n = 0;"
        "for (var i = 0; i < 100; i++) n += Map.prototype.has.call(m, 'k' + i);"
        "n";
    JSValue map, global, ret;
    JSContext *ctx1, *ctx2;
    JSRuntime *rt;
    int32_t n;

    rt = new_runtime();
    ctx1 = JS_NewContext(rt);
    ctx2 = JS_NewContext(rt);
    map = eval(ctx1, make);
    assert(JS_IsObject(map));
    global = JS_GetGlobalObject(ctx2);
    assert(1 == JS_SetPropertyStr(ctx2, global, "m", map));
    JS_FreeValue(ctx2, global);
    ret = eval(ctx2, use);
    assert(0 == JS_ToInt32(ctx2, &n, ret));
    assert(100 == n);
    JS_FreeValue(ctx2, ret);
    JS_FreeContext(ctx2);
    JS_FreeContext(ctx1);
    JS_FreeRuntime(rt);
}

static void wyhash_vectors(void)
{
    // the hashes of the first |len| of the bytes 0, 1, 2, ...
    static const struct {
        size_t len;
        uint32_t hash[2]; // on 64-bit and on 32-bit targets
    } vectors[] = {
        {0, {0x03020100, 0x61004162}},
        {3, {0xC3832169, 0xB080CFBC}},
        {7, {0x8E2C96D8, 0x125C16F6}},
        {8, {0x15F4CBDA, 0xCC74E9F6}},
        {16, {0xFFF88E0C, 0x906E64AB}},
        {17, {0x29640C12, 0x27DD09C5}},
        {48, {0x6BDDD223, 0x7BACB1CC}},
        {49, {0x2EBD5EA4, 0x93410B7B}},
        {100, {0xD973FB05, 0x3F4CE947}},
    };
    // the key is the bytes 0, 1, ..., 31
    static const uint64_t key[WYHASH_KEY_WORDS] = {
        0x0706050403020100, 0x0F0E0D0C0B0A0908,
        0x1716151413121110, 0x1F1E1D1C1B1A1918,
    };
    static const size_t pieces[] = {1, 3, 8, 16, 17, 48, 49, 200};
    size_t i, j, n, len;
    uint8_t buf[200];
    uint64_t x;
    uint32_t h;
    WyHash s;

    for (i = 0; i < countof(buf); i++)
        buf[i] = i;
    if (!is_be()) {
        for (i = 0; i < countof(vectors); i++) {
            h = vectors[i].hash[sizeof(void *) < 8];
            assert(h == wyhash(key, 0, buf, vectors[i].len));
        }
    }
    // the seed gives another function
    assert(wyhash(key, 0, buf, 8) != wyhash(key, 1, buf, 8));
    memcpy(&x, buf, sizeof(x));
    assert(wyhash(key, 1, buf, 8) == wyhash_u64(key, 1, x));
    // an input that is hashed in pieces has the hash of the whole
    for (len = 0; len <= countof(buf); len++) {
        h = wyhash(key, 1, buf, len);
        for (i = 0; i < countof(pieces); i++) {
            wyhash_init(&s, key, 1, len);
            for (j = 0; j < len; j += n) {
                n = len - j < pieces[i] ? len - j : pieces[i];
                wyhash_update(&s, buf + j, n);
            }
            assert(h == wyhash_fini(&s));
        }
    }
}

// equal strings must hash alike, whether they are stored with 8 or with
// 16 bits per character
static void string_hash_8_and_16_bits(void)
{
    static const char fill[] =
        "var s = 'abcdefghijklmnopqrstuvwxyz'.repeat(4);"
        "var m8 = new Map, m16 = new Map, o8 = {}, o16 = {}, n = 0;"
        "for (var i = 1; i <= 104; i++) {"
        "    m8.set(s.slice(0, i), i);"
        "    o8[s.slice(0, i)] = i;"
        "}";
    static const char check[] =
        "for (var i = 1; i <= 104; i++) {"
        "    n += (i === m16.get(s.slice(0, i)));"
        "    n += (i === o16[s.slice(0, i)]);"
        "}"
        "n";
    JSValue global, m8, m16, o8, o16, key, val, ret;
    JSValueConst args[2];
    uint16_t buf[104]; // more than the hash takes in one piece
    JSContext *ctx;
    JSRuntime *rt;
    JSAtom atom;
    int32_t n;
    int i;

    rt = new_runtime();
    ctx = JS_NewContext(rt);
    ret = eval(ctx, fill);
    assert(!JS_IsException(ret));
    JS_FreeValue(ctx, ret);
    global = JS_GetGlobalObject(ctx);
    m8 = JS_GetPropertyStr(ctx, global, "m8");
    m16 = JS_GetPropertyStr(ctx, global, "m16");
    o8 = JS_GetPropertyStr(ctx, global, "o8");
    o16 = JS_GetPropertyStr(ctx, global, "o16");
    for (i = 0; i < countof(buf); i++)
        buf[i] = 'a' + i % 26;
    for (i = 1; i <= (int)countof(buf); i++) {
        key = JS_NewStringUTF16(ctx, buf, i);
        val = JS_NewInt32(ctx, i);
        args[0] = key;
        args[1] = val;
        // 8 bits in the table, 16 bits in the lookup
        atom = JS_NewAtom(ctx, "get");
        ret = JS_Invoke(ctx, m8, atom, 1, args);
        JS_FreeAtom(ctx, atom);
        assert(0 == JS_ToInt32(ctx, &n, ret));
        assert(i == n);
        atom = JS_ValueToAtom(ctx, key);
        assert(JS_ATOM_NULL != atom);
        ret = JS_GetProperty(ctx, o8, atom);
        assert(0 == JS_ToInt32(ctx, &n, ret));
        assert(i == n);
        // and the other way around
        assert(1 == JS_SetProperty(ctx, o16, atom, JS_DupValue(ctx, val)));
        JS_FreeAtom(ctx, atom);
        atom = JS_NewAtom(ctx, "set");
        ret = JS_Invoke(ctx, m16, atom, 2, args);
        JS_FreeAtom(ctx, atom);
        assert(!JS_IsException(ret));
        JS_FreeValue(ctx, ret);
        JS_FreeValue(ctx, key);
    }
    ret = eval(ctx, check);
    assert(0 == JS_ToInt32(ctx, &n, ret));
    assert(2 * (int)countof(buf) == n);
    JS_FreeValue(ctx, o16);
    JS_FreeValue(ctx, o8);
    JS_FreeValue(ctx, m16);
    JS_FreeValue(ctx, m8);
    JS_FreeValue(ctx, global);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

// A native callback throws a preallocated uncatchable Error. Internal
// promise rejection must not turn that into a catchable rejection.
struct uncatch_promise_state {
    int mode; /* 0 uncatchable, 1 Error, 2 RangeError */
    JSValue terminal;
    int caught;
    int success;
};

static JSValue uncatch_promise_mark(JSContext *ctx, JSValueConst this_val,
                                    int argc, JSValueConst *argv)
{
    struct uncatch_promise_state *s = JS_GetContextOpaque(ctx);
    int32_t kind = -1;
    if (argc >= 1)
        JS_ToInt32(ctx, &kind, argv[0]);
    if (kind == 0)
        s->caught++;
    else if (kind == 2)
        s->success++;
    return JS_UNDEFINED;
}

static JSValue uncatch_promise_fail(JSContext *ctx, JSValueConst this_val,
                                    int argc, JSValueConst *argv)
{
    struct uncatch_promise_state *s = JS_GetContextOpaque(ctx);
    JSValue err;
    if (s->mode == 0)
        return JS_Throw(ctx, JS_DupValue(ctx, s->terminal));
    if (s->mode == 2)
        return JS_ThrowRangeError(ctx, "range");
    err = JS_NewError(ctx);
    if (JS_IsException(err))
        return JS_EXCEPTION;
    return JS_Throw(ctx, err);
}

static void uncatch_promise_route(const char *name, const char *code)
{
    int mode;
    for (mode = 0; mode < 3; mode++) {
        struct uncatch_promise_state s;
        JSRuntime *rt;
        JSContext *ctx, *job_ctx;
        JSValue global, ret, err;
        int host = 0, steps = 0;
        memset(&s, 0, sizeof(s));
        s.mode = mode;
        s.terminal = JS_UNINITIALIZED;
        rt = new_runtime();
        ctx = JS_NewContext(rt);
        assert(ctx);
        JS_SetContextOpaque(ctx, &s);
        global = JS_GetGlobalObject(ctx);
        assert(JS_SetPropertyStr(ctx, global, "mark",
                                 JS_NewCFunction(ctx, uncatch_promise_mark, "mark", 1)) >= 0);
        assert(JS_SetPropertyStr(ctx, global, "fail",
                                 JS_NewCFunction(ctx, uncatch_promise_fail, "fail", 0)) >= 0);
        JS_FreeValue(ctx, global);
        s.terminal = JS_NewError(ctx);
        assert(!JS_IsException(s.terminal));
        if (mode == 0)
            JS_SetUncatchableError(ctx, s.terminal);

        ret = eval(ctx, code);
        host = JS_IsException(ret);
        JS_FreeValue(ctx, ret);
        job_ctx = ctx;
        while (!host && JS_IsJobPending(rt)) {
            assert(++steps < 20);
            if (JS_ExecutePendingJob(rt, &job_ctx) < 0) {
                host = 1;
                if (!job_ctx)
                    job_ctx = ctx;
            }
        }
        if (mode == 0) {
            if (!host || !JS_HasException(job_ctx)) {
                fprintf(stderr, "route %s: expected a host exception\n", name);
                assert(host && JS_HasException(job_ctx));
            }
            err = JS_GetException(job_ctx);
            if (!JS_IsError(err) || !JS_IsUncatchableError(err) ||
                JS_VALUE_GET_PTR(err) != JS_VALUE_GET_PTR(s.terminal) ||
                s.caught != 0 || s.success != 0) {
                fprintf(stderr, "route %s: uncatchable promise result was recoverable\n", name);
                assert(JS_IsError(err));
                assert(JS_IsUncatchableError(err));
                assert(JS_VALUE_GET_PTR(err) == JS_VALUE_GET_PTR(s.terminal));
                assert(s.caught == 0);
                assert(s.success == 0);
            }
            JS_FreeValue(job_ctx, err);
        } else {
            if (host || JS_HasException(ctx) || s.caught != 1 || s.success != 1) {
                fprintf(stderr, "route %s mode %d: ordinary exception was not caught\n",
                        name, mode);
                assert(!host);
                assert(!JS_HasException(ctx));
                assert(s.caught == 1);
                assert(s.success == 1);
            }
        }
        JS_FreeValue(ctx, s.terminal);
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
    }
}

static void uncatchable_promise_rejection(void)
{
    static const char *reaction =
        "Promise.resolve().then(() => { fail(); }).catch(e => mark(0)).then(() => mark(2));";
    static const char *await_resume =
        "(async () => { await 0; try { fail(); } catch (e) { mark(0); } })()"
        ".then(() => mark(2), () => mark(0));";
    JSRuntime *rt;
    JSContext *ctx;
    JSValue global, ret, err;
    struct uncatch_promise_state s;
    int32_t n;

    uncatch_promise_route(
        "executor",
        "new Promise(() => { fail(); }).catch(e => mark(0)).then(() => mark(2));");
    uncatch_promise_route(
        "then-getter",
        "Promise.resolve({ get then() { fail(); } }).catch(e => mark(0)).then(() => mark(2));");
    uncatch_promise_route(
        "then-call",
        "Promise.resolve({ then() { fail(); } }).catch(e => mark(0)).then(() => mark(2));");
    uncatch_promise_route(
        "try",
        "Promise.try(() => { fail(); }).catch(e => mark(0)).then(() => mark(2));");
    uncatch_promise_route(
        "all",
        "Promise.all({ [Symbol.iterator]() { fail(); } }).catch(e => mark(0)).then(() => mark(2));");
    uncatch_promise_route(
        "allSettled",
        "Promise.allSettled({ [Symbol.iterator]() { fail(); } }).catch(e => mark(0)).then(() => mark(2));");
    uncatch_promise_route(
        "any",
        "Promise.any({ [Symbol.iterator]() { fail(); } }).catch(e => mark(0)).then(() => mark(2));");
    uncatch_promise_route(
        "race",
        "Promise.race({ [Symbol.iterator]() { fail(); } }).catch(e => mark(0)).then(() => mark(2));");
    uncatch_promise_route(
        "all-thenable",
        "Promise.all([{ then() { fail(); } }]).catch(e => mark(0)).then(() => mark(2));");
    uncatch_promise_route(
        "race-thenable",
        "Promise.race([{ then() { fail(); } }]).catch(e => mark(0)).then(() => mark(2));");

    /* #811: reactions and async resumption already propagate. */
    uncatch_promise_route("reaction", reaction);
    // async-await's success marker is the function's fulfillment, which must
    // not run; the inner catch must not run either. Ordinary errors are
    // caught inside the function and then fulfill. The route helper expects
    // ordinary caught=1 success=1, which matches that.
    uncatch_promise_route("await", await_resume);

    /* Same runtime remains usable after the host consumes the exception. */
    memset(&s, 0, sizeof(s));
    s.terminal = JS_UNINITIALIZED;
    rt = new_runtime();
    ctx = JS_NewContext(rt);
    JS_SetContextOpaque(ctx, &s);
    global = JS_GetGlobalObject(ctx);
    assert(JS_SetPropertyStr(ctx, global, "mark",
                             JS_NewCFunction(ctx, uncatch_promise_mark, "mark", 1)) >= 0);
    assert(JS_SetPropertyStr(ctx, global, "fail",
                             JS_NewCFunction(ctx, uncatch_promise_fail, "fail", 0)) >= 0);
    JS_FreeValue(ctx, global);
    s.terminal = JS_NewError(ctx);
    JS_SetUncatchableError(ctx, s.terminal);
    ret = eval(ctx, "new Promise(() => { fail(); }).catch(() => mark(0)).then(() => mark(2));");
    assert(JS_IsException(ret));
    JS_FreeValue(ctx, ret);
    err = JS_GetException(ctx);
    assert(JS_IsUncatchableError(err));
    assert(JS_VALUE_GET_PTR(err) == JS_VALUE_GET_PTR(s.terminal));
    JS_FreeValue(ctx, err);
    assert(s.caught == 0 && s.success == 0);
    ret = eval(ctx, "try { throw new RangeError(); } catch (e) { mark(0); } 7");
    assert(!JS_IsException(ret));
    assert(JS_ToInt32(ctx, &n, ret) == 0 && n == 7);
    JS_FreeValue(ctx, ret);
    assert(s.caught == 1);
    ret = eval(ctx, "Promise.reject(1).catch(() => mark(0)).then(() => mark(2));");
    assert(!JS_IsException(ret));
    JS_FreeValue(ctx, ret);
    {
        JSContext *job_ctx = ctx;
        while (JS_IsJobPending(rt))
            assert(JS_ExecutePendingJob(rt, &job_ctx) == 1);
    }
    assert(s.caught == 2 && s.success == 1);
    assert(!JS_HasException(ctx));
    JS_FreeValue(ctx, s.terminal);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);

    rt = new_runtime();
    ctx = JS_NewContext(rt);
    ret = eval(ctx, "1+2");
    assert(!JS_IsException(ret));
    assert(JS_ToInt32(ctx, &n, ret) == 0 && n == 3);
    JS_FreeValue(ctx, ret);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

struct random_bytes_state {
    int calls;
    int fail_at; // the call that fails, counting from one
};

static int random_bytes_func(void *opaque, uint8_t *buf, size_t len)
{
    struct random_bytes_state *state = opaque;

    if (++state->calls == state->fail_at)
        return -1;
    memset(buf, 42, len);
    return 0;
}

static double math_random(JSContext *ctx)
{
    JSValue ret;
    double d;

    ret = eval(ctx, "Math.random()");
    assert(0 == JS_ToFloat64(ctx, &d, ret));
    JS_FreeValue(ctx, ret);
    return d;
}

static void random_bytes(void)
{
    struct random_bytes_state state;
    JSRuntimeOptions options;
    JSContext *ctx1, *ctx2;
    JSRuntime *rt;
    double d;

    // the operating system is the default source
    {
        rt = JS_NewRuntime3(NULL);
        assert(rt);
        ctx1 = JS_NewContext(rt);
        ctx2 = JS_NewContext(rt);
        assert(math_random(ctx1) != math_random(ctx2));
        JS_FreeContext(ctx2);
        JS_FreeContext(ctx1);
        JS_FreeRuntime(rt);
    }
    // the embedder's callback replaces it; the same bytes give the same
    // sequence in every context
    {
        memset(&state, 0, sizeof(state));
        memset(&options, 0, sizeof(options));
        options.version = JS_RUNTIME_OPTIONS_VERSION;
        options.random_bytes = random_bytes_func;
        options.random_opaque = &state;
        rt = JS_NewRuntime3(&options);
        assert(rt);
        assert(1 == state.calls);
        ctx1 = JS_NewContext(rt);
        assert(2 == state.calls);
        ctx2 = JS_NewContextRaw(rt);
        assert(3 == state.calls);
        JS_FreeContext(ctx2);
        ctx2 = JS_NewContext(rt);
        d = math_random(ctx1);
        assert(d == math_random(ctx2));
        assert(d != math_random(ctx2));
        JS_FreeContext(ctx2);
        JS_FreeContext(ctx1);
        JS_FreeRuntime(rt);
    }
    // no runtime without random bytes
    {
        memset(&state, 0, sizeof(state));
        state.fail_at = 1;
        rt = JS_NewRuntime3(&options);
        assert(!rt);
        assert(1 == state.calls);
    }
    // and no context
    {
        memset(&state, 0, sizeof(state));
        state.fail_at = 2;
        rt = JS_NewRuntime3(&options);
        assert(rt);
        JS_SetDumpFlags(rt, JS_ABORT_ON_LEAKS);
        ctx1 = JS_NewContext(rt);
        assert(!ctx1);
        assert(2 == state.calls);
        state.fail_at = 3;
        ctx1 = JS_NewContextRaw(rt);
        assert(!ctx1);
        ctx1 = JS_NewContext(rt);
        assert(ctx1);
        JS_FreeContext(ctx1);
        JS_FreeRuntime(rt);
    }
    // options of another version are refused
    {
        memset(&options, 0, sizeof(options));
        options.version = JS_RUNTIME_OPTIONS_VERSION + 1;
        rt = JS_NewRuntime3(&options);
        assert(!rt);
    }
}

struct clock_state {
    int64_t realtime;
    int64_t monotonic;
    int timezone_offset;
    int64_t timezone_time; // argument of the last timezone_offset call
};

static int64_t realtime_clock(void *opaque)
{
    struct clock_state *state = opaque;
    return state->realtime;
}

static int64_t monotonic_clock(void *opaque)
{
    struct clock_state *state = opaque;
    return state->monotonic;
}

static int timezone_offset(void *opaque, int64_t time)
{
    struct clock_state *state = opaque;

    state->timezone_time = time;
    return state->timezone_offset;
}

static void assert_js(JSContext *ctx, const char *code)
{
    JSValue ret;

    ret = eval(ctx, code);
    if (!JS_IsBool(ret))
        assert(0 < JS_ToBool(ctx, ret));
}

static void embedder_clocks(void)
{
    struct clock_state state;
    JSRuntimeOptions options;
    JSContext *ctx;
    JSRuntime *rt;

    // the operating system is the default source
    {
        rt = new_runtime();
        assert(rt);
        ctx = JS_NewContext(rt);
        assert(ctx);
#ifdef QJS_DISABLE_OS_CLOCK
        assert_js(ctx, "Date.now() === 0");
        assert_js(ctx, "performance.timeOrigin === 0");
        assert_js(ctx, "performance.now() === 0");
        assert_js(ctx, "new Date().getTimezoneOffset() === 0");
#else
        assert_js(ctx, "Date.now() > Date.UTC(2020, 0, 1)");
        // timeOrigin is wall clock time, not time since boot
        assert_js(ctx, "Math.abs(Date.now() - performance.timeOrigin) < 60e3");
        assert_js(ctx, "performance.now() >= 0");
#endif
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
    }
    // the embedder's callbacks replace it
    {
        memset(&state, 0, sizeof(state));
        state.realtime = 1700000000123456789; // 2023-11-14T22:13:20.123Z
        state.monotonic = 5000000000;
        state.timezone_offset = -120;         // UTC+2
        memset(&options, 0, sizeof(options));
        options.version = JS_RUNTIME_OPTIONS_VERSION;
        options.realtime_clock = realtime_clock;
        options.monotonic_clock = monotonic_clock;
        options.timezone_offset = timezone_offset;
        options.clock_opaque = &state;
        rt = JS_NewRuntime3(&options);
        assert(rt);
        JS_SetDumpFlags(rt, JS_ABORT_ON_LEAKS);
        ctx = JS_NewContext(rt);
        assert(ctx);
        assert_js(ctx, "Date.now() === 1700000000123");
        assert_js(ctx, "new Date().getTime() === 1700000000123");
        assert_js(ctx, "new Date().getTimezoneOffset() === -120");
        assert(1700000000123 == state.timezone_time);
        assert_js(ctx, "Date() === 'Wed Nov 15 2023 00:13:20 GMT+0200'");
        assert_js(ctx, "new Date(2023, 10, 15).getTime() === Date.UTC(2023, 10, 14, 22)");
        assert_js(ctx, "performance.timeOrigin === 1700000000123.456789");
        assert_js(ctx, "performance.now() === 0");
        // the clocks are read every time
        state.realtime += 1000000000;
        state.monotonic += 1500000;
        assert_js(ctx, "Date.now() === 1700000001123");
        assert_js(ctx, "performance.now() === 1.5");
        assert_js(ctx, "performance.timeOrigin === 1700000000123.456789");
        // times before 1970 round down
        state.realtime = -1;
        assert_js(ctx, "Date.now() === -1");
        // out of range offsets are clamped to a day
        state.timezone_offset = 100000;
        assert_js(ctx, "new Date(0).getTimezoneOffset() === 24 * 60");
        assert(0 == state.timezone_time);
        state.timezone_offset = -100000;
        assert_js(ctx, "new Date(0).getTimezoneOffset() === -24 * 60");
        JS_FreeContext(ctx);
        // the monotonic clock may wrap around
        state.monotonic = INT64_MAX;
        ctx = JS_NewContext(rt);
        assert(ctx);
        state.monotonic = INT64_MIN + 999999;
        assert_js(ctx, "performance.now() === 1");
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
    }
}

static int fill_random_bytes(void *opaque, uint8_t *buf, size_t len)
{
    memset(buf, *(uint8_t *)opaque, len);
    return 0;
}

// The strings of a character class are kept in a hash table with a random
// key. The byte code of the regexp must not depend on the key: the output
// of qjsc is expected to be the same every time.
static void regexp_class_strings_bytecode(void)
{
    static const char code[] =
        "/[\\q{abc|abd|abe|abf|bcd|bce|bcf|cde|cdf|def|xyz|xyw|xyv|uvw}]/v;"
        "/[[\\q{abc|abd|abe|abf|bcd|bce}\\q{bcf|cde|cdf|def|xyz|xyw|xyv}]"
        "--\\q{abe|cde}]/v;"
        "/[\\q{abc|abd|abe|abf|bcd|bce|bcf|cde|cdf|def}&&\\q{abd|bcf|def}]/v;"
        "/[\\q{Abc|aBd|abE|ABf|bCD|BcE|bcf|cde|CDF|dEf|xYz|XYW|xyV|uvw}]/vi";
    JSRuntimeOptions options;
    JSContext *ctx[2];
    JSRuntime *rt[2];
    uint8_t *buf[2];
    size_t len[2];
    uint8_t fill;
    JSValue val;
    int i;

    for (i = 0; i < 2; i++) {
        fill = 1 + i;
        memset(&options, 0, sizeof(options));
        options.version = JS_RUNTIME_OPTIONS_VERSION;
        options.random_bytes = fill_random_bytes;
        options.random_opaque = &fill;
        rt[i] = JS_NewRuntime3(&options);
        assert(rt[i]);
        ctx[i] = JS_NewContext(rt[i]);
        assert(ctx[i]);
        val = JS_Eval(ctx[i], code, strlen(code), "<input>",
                      JS_EVAL_FLAG_COMPILE_ONLY);
        assert(!JS_IsException(val));
        buf[i] = JS_WriteObject(ctx[i], &len[i], val, JS_WRITE_OBJ_BYTECODE);
        assert(buf[i]);
        JS_FreeValue(ctx[i], val);
    }
    assert(len[0] == len[1]);
    assert(0 == memcmp(buf[0], buf[1], len[0]));
    for (i = 0; i < 2; i++) {
        js_free(ctx[i], buf[i]);
        JS_FreeContext(ctx[i]);
        JS_FreeRuntime(rt[i]);
    }
}

// Native paths that catch a pending exception must leave an uncatchable
// one for the host. Each case runs twice: with E = InternalError, which is
// uncatchable, nothing may run the script's catch (mark(0)) or success
// (mark(2)) handlers and the error must reach the host. With E = Error, the
// control, both handlers run once. 'after' runs once the host has taken
// the error and must mark(1).
struct uncatchable_state {
    int caught, after, success;
};

struct uncatchable_case {
    const char *name;
    const char *script;
    const char *after;
    bool import_func; /* resolve import() with JS_SetDynamicImportFunc */
};

/* make the first iterator result resolved after 'armed = true' throw */
#define THEN_TRAP                                                       \
    "var armed = false;"                                                \
    "Object.defineProperty(Object.prototype, 'then', {"                 \
    "  configurable: true,"                                             \
    "  get() {"                                                         \
    "    if (armed && Object.hasOwn(this, 'done')) {"                   \
    "      armed = false;"                                              \
    "      throw new E('boom');"                                        \
    "    }"                                                             \
    "  }"                                                               \
    "});"
#define CATCH ".catch(() => mark(0)).then(() => mark(2));"
#define AFTER_DONE "it.next().then(r => r.done && mark(1));"

static const struct uncatchable_case uncatchable_cases[] = {
    { "async generator body",
      "var it = (async function* () { throw new E('boom'); })();"
      "it.next()" CATCH, AFTER_DONE },
    { "async generator body after await",
      "(async function* () { await 0; throw new E('boom'); })().next()" CATCH },
    { "async generator return, constructor getter",
      "var it = (async function* () {})();"
      "var p = Promise.resolve();"
      "Object.defineProperty(p, 'constructor',"
      "                      { get() { throw new E('boom'); } });"
      "it.return(p)" CATCH, AFTER_DONE },
    { "async generator yield, result then getter",
      THEN_TRAP "armed = true;"
      "(async function* () { yield 1; })().next()" CATCH },
    { "async generator end, result then getter",
      THEN_TRAP "armed = true;"
      "(async function* () {})().next()" CATCH },
    { "async generator completed next, result then getter",
      THEN_TRAP "var it = (async function* () {})(); it.next();"
      "armed = true; it.next()" CATCH },
    { "async generator completed return, result then getter",
      THEN_TRAP "var it = (async function* () {})(); it.next();"
      "armed = true; it.return(1)" CATCH },
    { "async-from-sync iterator next",
      "(async () => {"
      "  try {"
      "    for await (const x of { [Symbol.iterator]() {"
      "      return { next() { throw new E('boom'); } }; } }) {}"
      "  } catch (e) { mark(0); }"
      "})();"
      "mark(2);" },
    { "async-from-sync iterator throw, return() throws",
      "var it = (async function* () {"
      "  yield* { [Symbol.iterator]() {"
      "    return { next() { return { value: 1, done: false }; },"
      "             return() { throw new E('boom'); } }; } };"
      "})();"
      "it.next().then(() => { it.throw(1).catch(() => mark(0)); mark(2); });" },
    { "import() specifier",
      "import({ toString() { throw new E('boom'); } })" CATCH },
    { "import() module body", "import('throws')" CATCH },
    { "import() module body before await", "import('throws-tla')" CATCH },
    { "import() module body, import func", "import('throws')" CATCH, NULL,
      true },
    { "import() module body before await, import func",
      "import('throws-tla')" CATCH, NULL, true },
    { "import() module body after async dependency", "import('parent')" CATCH },
    { "import() module body before await after async dependency",
      "import('parent-tla')" CATCH },
    { "using dispose",
      "try {"
      "  using x = { [Symbol.dispose]() { throw new E('boom'); } };"
      "  throw 1;"
      "} catch (e) { mark(0); }"
      "mark(2);" },
    { "DisposableStack dispose",
      "try {"
      "  const s = new DisposableStack();"
      "  s.defer(() => { throw new E('boom'); });"
      "  s.defer(() => { throw 1; });"
      "  s.dispose();"
      "} catch (e) { mark(0); }"
      "mark(2);" },
    { "AsyncDisposableStack disposeAsync, first resource",
      "var s = new AsyncDisposableStack();"
      "s.defer(() => { throw new E('boom'); });"
      "s.disposeAsync().catch(() => mark(0));"
      "mark(2);" },
    { "AsyncDisposableStack disposeAsync, later resource",
      "var s = new AsyncDisposableStack();"
      "s.defer(() => { throw new E('boom'); });"
      "s.defer(() => { throw 1; });"
      "s.disposeAsync()" CATCH },
    { "AsyncIterator dispose, return() throws",
      "var proto = Object.getPrototypeOf(Object.getPrototypeOf("
      "  (async function* () {}).prototype));"
      "proto[Symbol.asyncDispose].call({ return() { throw new E('boom'); } })"
      CATCH },
    { "AsyncIterator dispose, return getter throws",
      "var proto = Object.getPrototypeOf(Object.getPrototypeOf("
      "  (async function* () {}).prototype));"
      "proto[Symbol.asyncDispose].call({ get return() { throw new E('boom'); } })"
      CATCH },
    { "for-of close on throw, return() throws",
      "try {"
      "  for (const x of { [Symbol.iterator]() {"
      "    return { next() { return { value: 1, done: false }; },"
      "             return() { throw new E('boom'); } }; } }) {"
      "    throw 1;"
      "  }"
      "} catch (e) { mark(0); }"
      "mark(2);" },
    { "Array.from close on throw, return() throws",
      "try {"
      "  Array.from({ [Symbol.iterator]() {"
      "    return { next() { return { value: 1, done: false }; },"
      "             return() { throw new E('boom'); } }; } },"
      "    () => { throw 1; });"
      "} catch (e) { mark(0); }"
      "mark(2);" },
    { "Reflect.defineProperty on a typed array",
      "if (!Reflect.defineProperty(new Float64Array(1), 0,"
      "                            { value: { valueOf() { throw new E('boom'); } } }))"
      "  mark(0);"
      "mark(2);" },
};

#undef THEN_TRAP
#undef CATCH
#undef AFTER_DONE

static JSValue uncatchable_mark(JSContext *ctx, JSValueConst this_val,
                                int argc, JSValueConst *argv)
{
    struct uncatchable_state *s = JS_GetContextOpaque(ctx);
    int32_t kind = -1;
    JS_ToInt32(ctx, &kind, argv[0]);
    if (kind == 0)
        s->caught++;
    else if (kind == 1)
        s->after++;
    else if (kind == 2)
        s->success++;
    return JS_UNDEFINED;
}

static JSModuleDef *uncatchable_loader(JSContext *ctx, const char *name,
                                       void *opaque)
{
    static const char *const modules[][2] = {
        { "throws", "throw new E('boom');" },
        { "throws-tla", "throw new E('boom'); await 0;" },
        { "tla-dep", "await 0;" },
        { "parent", "import 'tla-dep'; throw new E('boom');" },
        { "parent-tla", "import 'tla-dep'; throw new E('boom'); await 0;" },
    };
    JSModuleDef *m;
    JSValue ret;
    size_t i;

    for (i = 0; i < countof(modules); i++) {
        if (strcmp(name, modules[i][0]))
            continue;
        ret = JS_Eval(ctx, modules[i][1], strlen(modules[i][1]), name,
                      JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
        assert(!JS_IsException(ret));
        m = JS_VALUE_GET_PTR(ret);
        JS_FreeValue(ctx, ret);
        return m;
    }
    JS_ThrowReferenceError(ctx, "no such module");
    return NULL;
}

/* what qjs does */
static void uncatchable_import_func(JSContext *ctx, const char *basename,
                                    const char *filename, JSValue token,
                                    JSValueConst attributes, void *opaque)
{
    JSValue exception = JS_UNDEFINED;
    JSValue promise = JS_LoadModule(ctx, basename, filename, attributes);
    if (JS_IsException(promise))
        exception = JS_GetException(ctx);
    assert(0 == JS_FinishDynamicImport(ctx, token, promise, exception));
}

/* return true if the host got an exception */
static bool uncatchable_run(JSContext *ctx, const char *code)
{
    JSRuntime *rt = JS_GetRuntime(ctx);
    JSContext *job_ctx;
    JSValue ret;
    int steps = 0;

    ret = eval(ctx, code);
    if (JS_IsException(ret))
        return true;
    JS_FreeValue(ctx, ret);
    while (JS_IsJobPending(rt)) {
        assert(++steps < 50);
        if (JS_ExecutePendingJob(rt, &job_ctx) < 0)
            return true;
    }
    return false;
}

static void uncatchable_case_run(const struct uncatchable_case *c,
                                 bool control)
{
    struct uncatchable_state s = {0};
    JSRuntime *rt;
    JSContext *ctx;
    JSValue global, err;
    const char *str;
    bool host;

    rt = new_runtime();
    JS_SetModuleLoaderFunc(rt, NULL, uncatchable_loader, NULL);
    if (c->import_func)
        JS_SetDynamicImportFunc(rt, uncatchable_import_func, NULL);
    ctx = JS_NewContext(rt);
    assert(ctx);
    JS_SetContextOpaque(ctx, &s);
    global = JS_GetGlobalObject(ctx);
    assert(JS_SetPropertyStr(ctx, global, "mark",
                             JS_NewCFunction(ctx, uncatchable_mark, "mark", 1)) >= 0);
    assert(JS_SetPropertyStr(ctx, global, "E",
                             JS_GetPropertyStr(ctx, global,
                                               control ? "Error" : "InternalError")) >= 0);
    JS_FreeValue(ctx, global);

    host = uncatchable_run(ctx, c->script);
    if (control) {
        if (host || JS_HasException(ctx) || s.caught != 1 || s.success != 1) {
            fprintf(stderr, "%s: ordinary error: host=%d caught=%d success=%d\n",
                    c->name, host, s.caught, s.success);
            assert(0);
        }
    } else {
        if (!host || s.caught || s.success) {
            fprintf(stderr, "%s: uncatchable error: host=%d caught=%d success=%d\n",
                    c->name, host, s.caught, s.success);
            assert(0);
        }
        err = JS_GetException(ctx);
        assert(JS_IsUncatchableError(err));
        str = JS_ToCString(ctx, err);
        assert(str && !strcmp(str, "InternalError: boom"));
        JS_FreeCString(ctx, str);
        JS_FreeValue(ctx, err);
        if (c->after) {
            assert(!uncatchable_run(ctx, c->after));
            if (s.after != 1) {
                fprintf(stderr, "%s: did not recover\n", c->name);
                assert(0);
            }
        }
    }
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void uncatchable_error_routes(void)
{
    size_t i;
    for (i = 0; i < countof(uncatchable_cases); i++) {
        uncatchable_case_run(&uncatchable_cases[i], true);
        uncatchable_case_run(&uncatchable_cases[i], false);
    }
}

int main(void)
{
    cfunctions();
    sync_call();
    async_call();
    uncatchable_promise_rejection();
    uncatchable_error_routes();
    async_call_stack_overflow();
    raw_context_global_var();
    is_array();
    module_serde();
    module_pending_await();
    module_value_ownership();
    module_unhandled_rejection();
    dynamic_import_sync_ok();
    dynamic_import_sync_missing();
    dynamic_import_deferred();
    dynamic_import_deferred_reject();
    promise_mark_as_handled();
    promise_then();
    runtime_cstring_free();
    utf16_string();
    weak_map_gc_check();
    promise_hook();
    dump_memory_usage();
    new_errors();
    dom_exception_added_twice();
    large_allocation_accounting();
    backtrace_oom_current_exception();
    backtrace_oom_callsite_array();
    proxy_own_keys_huge_length();
    global_object_prototype();
    slice_string_tocstring();
    immutable_array_buffer();
    shared_array_buffer_growth();
    get_uint8array();
    typed_array_track_rab_length();
    new_symbol();
    bulk_free_macros();
    detach_array_buffer_free_once();
    typed_array_sort_index_overflow();
    transfer_external_array_buffer();
    resize_external_array_buffer();
    transfer_default_managed_array_buffer();
    get_class_name();
    object_from();
    add_intrinsic_bigint();
    new_typed_array();
    std_eval_interrupt_handler();
    private_symbols();
    dynamic_code_hooks();
    new_context_low_memory();
    json_stringify_oom();
    map_across_contexts();
    wyhash_vectors();
    string_hash_8_and_16_bits();
    random_bytes();
    regexp_class_strings_bytecode();
    new_context_creates_no_atoms();
    read_obj_rom_data();
    embedder_clocks();
    return 0;
}
