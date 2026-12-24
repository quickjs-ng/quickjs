---
sidebar_position: 1
---

# The QuickJS C API

The C API was designed to be simple and efficient. The C API is
defined in the header `quickjs.h`.

## Example

This program creates a runtime and a context, makes a C function
available to JavaScript, runs a script and prints its result or
exception. The sections below explain each part.

```c
#include <stdio.h>
#include "quickjs.h"

// A C function that JavaScript code can call as add(a, b)
static JSValue add(JSContext *ctx, JSValueConst this_val,
                   int argc, JSValueConst *argv)
{
    double a, b;

    if (JS_ToFloat64(ctx, &a, argv[0]))
        return JS_EXCEPTION;
    if (JS_ToFloat64(ctx, &b, argv[1]))
        return JS_EXCEPTION;
    return JS_NewFloat64(ctx, a + b);
}

static void print_value(JSContext *ctx, FILE *fp, JSValueConst val)
{
    const char *str = JS_ToCString(ctx, val);
    fprintf(fp, "%s\n", str ? str : "(unprintable)");
    JS_FreeCString(ctx, str);
}

int main(void)
{
    static const char code[] = "`1 + 2 = ${add(1, 2)}`";
    JSRuntime *rt;
    JSContext *ctx;
    JSValue global, result, exception;
    int ret;

    rt = JS_NewRuntime();
    if (!rt)
        return 1;
    ctx = JS_NewContext(rt);
    if (!ctx) {
        JS_FreeRuntime(rt);
        return 1;
    }

    // globalThis.add = <C function>
    // JS_SetPropertyStr takes ownership of the function object
    global = JS_GetGlobalObject(ctx);
    ret = JS_SetPropertyStr(ctx, global, "add",
                            JS_NewCFunction(ctx, add, "add", 2));
    JS_FreeValue(ctx, global);

    if (ret < 0)
        result = JS_EXCEPTION;
    else
        result = JS_Eval(ctx, code, sizeof(code) - 1, "<example>",
                         JS_EVAL_TYPE_GLOBAL);

    if (JS_IsException(result)) {
        exception = JS_GetException(ctx);
        print_value(ctx, stderr, exception);
        JS_FreeValue(ctx, exception);
        ret = 1;
    } else {
        print_value(ctx, stdout, result); // prints "1 + 2 = 3"
        ret = 0;
    }

    JS_FreeValue(ctx, result);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    return ret;
}
```

Link it with `libqjs` and `-lm`. Every value the program got from the
API is freed before the context, and the context before the runtime.
`JS_FreeRuntime()` fails an assertion when objects are still alive.

## Runtime and contexts

`JSRuntime` represents a JavaScript runtime corresponding to an
object heap. Several runtimes can exist at the same time but they
cannot exchange objects. Inside a given runtime, no multi-threading is
supported.

`JSContext` represents a JavaScript context (or Realm). Each
JSContext has its own global objects and system objects. There can be
several JSContexts per JSRuntime and they can share objects, similar
to frames of the same origin sharing JavaScript objects in a
web browser.

## JSValue

`JSValue` represents a JavaScript value which can be a primitive
type or an object. It is a small struct, or a 64-bit integer on 32-bit
platforms, and is passed by value. Strings, symbols, bigints and
objects are reference counted, so it is important to explicitly
duplicate (`JS_DupValue()`, increment the reference count) or free
(`JS_FreeValue()`, decrement the reference count) JSValues.

The function signatures say who owns a value:

- A returned `JSValue` belongs to the caller, who must free it with
  `JS_FreeValue()` when done with it.
- A `JSValue` parameter is taken over by the function. The caller must
  not free it afterwards, even when the function fails. To keep using
  the value, pass `JS_DupValue(ctx, val)` instead.
- A `JSValueConst` parameter is borrowed. The function doesn't free it,
  and the caller still owns it. In a C function called from JavaScript,
  `this_val` and `argv` are borrowed too: duplicate a value to keep it
  after the function returns.

Numbers, booleans, `JS_UNDEFINED`, `JS_NULL` and `JS_EXCEPTION` are not
reference counted, but freeing them is harmless, so code can treat all
values the same way. Atoms (`JS_NewAtom()`, `JS_FreeAtom()`) and C
strings (`JS_ToCString()`, `JS_FreeCString()`) follow the same rules.

`JSValueConst` is normally the same type as `JSValue`. Compile with
`-DJS_CHECK_JSVALUE` to make them distinct types, so that the compiler
finds a `JSValueConst` passed where a `JSValue` is taken over. Such a
build doesn't run; it is only for checking.

## C functions

C functions can be created with
`JS_NewCFunction()`. `JS_SetPropertyFunctionList()` is a
shortcut to easily add functions, setters and getters properties to a
given object.

Unlike other embedded JavaScript engines, there is no implicit stack,
so C functions get their parameters as normal C parameters. As a
general rule, C functions take constant `JSValue`s as parameters
(so they don't need to free them) and return a newly allocated (=live)
`JSValue`.

## Exceptions

Most C functions can return a JavaScript exception. It
must be explicitly tested and handled by the C code. The specific
`JSValue` `JS_EXCEPTION` indicates that an exception
occurred. The actual exception object is stored in the
`JSContext` and can be retrieved with `JS_GetException()`.

## Script evaluation

Use `JS_Eval()` to evaluate a script or module source.

If the script or module was compiled to bytecode with `qjsc`, it
can be evaluated by calling `js_std_eval_binary()`. The advantage
is that no compilation is needed so it is faster and smaller because
the compiler can be removed from the executable if no `eval` is
required.

Note: the bytecode format is linked to a given QuickJS
version. Moreover, no security check is done before its
execution. Hence the bytecode should not be loaded from untrusted
sources.

To keep bytecode in ROM or flash, pass `JS_READ_OBJ_BYTECODE |
JS_READ_OBJ_ROM_DATA` to `JS_ReadObject()`. The functions then run
their bytecode from the buffer instead of from a copy, so the buffer
must stay valid until the runtime is freed. This works only when the
atoms in the buffer get the same ids as when it was written, which in
practice means reading it into a new runtime before anything else
creates atoms. Otherwise the bytecode is copied, as without the flag.

## Dynamic code

`JS_SetDynamicCodeHooks()` lets the embedder control how JavaScript
code compiles other code with `eval()`, `Function()`,
`AsyncFunction()`, `GeneratorFunction()` and `AsyncGeneratorFunction()`.
It implements the host hooks from the TC39 [dynamic code brand checks]
proposal. The hooks are not called for `JS_Eval()` and other C APIs.

- `get_code_for_eval` is called when one of these functions gets an
  object. It returns the code to compile as a string, or `JS_UNDEFINED`
  if the object has no code. `eval()` then returns the object as-is,
  and the function constructors convert it to a string.

- `ensure_can_compile` is called before the source text is compiled.
  It gets a `JSCompileInfo` with the source text, the type of
  compilation and the original arguments. It returns 0 to allow it,
  or throws an exception and returns -1 to refuse it.

Together with private symbols from `JS_NewPrivateSymbol()`, which
JavaScript code cannot see, this is enough to implement something like
[Trusted Types]: mark trusted objects with a private symbol that holds
their code, return that code from `get_code_for_eval`, and have
`ensure_can_compile` refuse source text that did not come from a
trusted object:

```c
static JSValue get_code_for_eval(JSContext *ctx, JSValueConst obj,
                                 void *opaque)
{
    JSValue *brand = opaque;
    // JS_UNDEFINED when obj is not trusted
    return JS_GetPropertyValue(ctx, obj, JS_DupValue(ctx, *brand));
}

static int ensure_can_compile(JSContext *ctx, const JSCompileInfo *info,
                              void *opaque)
{
    JSValue *brand = opaque;
    JSAtom atom = JS_ValueToAtom(ctx, *brand);
    int i, ok = JS_IsObject(info->body_arg) &&
                JS_HasProperty(ctx, info->body_arg, atom) > 0;
    for (i = 0; ok && i < info->param_count; i++)
        ok = JS_IsObject(info->param_args[i]) &&
             JS_HasProperty(ctx, info->param_args[i], atom) > 0;
    JS_FreeAtom(ctx, atom);
    if (ok)
        return 0;
    JS_ThrowTypeError(ctx, "untrusted code");
    return -1;
}

static const JSDynamicCodeHooks hooks = {
    .get_code_for_eval = get_code_for_eval,
    .ensure_can_compile = ensure_can_compile,
};

// brand is a symbol from JS_NewPrivateSymbol()
JS_SetDynamicCodeHooks(rt, &hooks, &brand);
```

[dynamic code brand checks]: https://github.com/tc39/proposal-dynamic-code-brand-checks
[Trusted Types]: https://w3c.github.io/trusted-types/dist/spec/

## JS Classes

C opaque data can be attached to a JavaScript object. The type of the
C opaque data is determined with the class ID (`JSClassID`) of
the object. Hence the first step is to register a new class ID and JS
class (`JS_NewClassID()`, `JS_NewClass()`). Then you can
create objects of this class with `JS_NewObjectClass()` and get or
set the C opaque point with `JS_GetOpaque()` / `JS_SetOpaque()`.

When defining a new JS class, it is possible to declare a finalizer
which is called when the object is destroyed. The finalizer should be
used to release C resources. It is invalid to execute JS code from
it. A `gc_mark` method can be provided so that the cycle removal
algorithm can find the other objects referenced by this object. Other
methods are available to define exotic object behaviors.

The class and class ID are allocated per-runtime. `JS_SetClassProto()`
is used to define a prototype for a given class in a given `JSContext`.
`JS_NewObjectClass()` sets this prototype in the created object.

Examples are available in `quickjs-libc.c`.

## C Modules

Native ES6 modules are supported and can be dynamically or statically
linked. The standard library `quickjs-libc.c` is a good example
of a native module.

## Node-API addons

When built with `QJS_ENABLE_NAPI` (see [Building](../building#node-api)),
the engine implements `js_native_api.h` up to Node-API version 10.

The engine does not open shared libraries. The embedder loads the addon,
looks up its `napi_register_module_v1` function and passes it to
`JS_NewNapiAddon()`, which calls it and returns the addon's exports:

```c
JSNapiInitFunc *init = dlsym(handle, "napi_register_module_v1");
JSValue exports = JS_NewNapiAddon(ctx, init);
```

`node_api.h` also declares `napi_module_register()` for addons built
against old versions of node, `napi_get_node_version()` and the
`napi_*_buffer` functions. Those live in `qjs.c`, not in the engine. An
embedder that wants to support addons that use them has to supply them.

Every call to `JS_NewNapiAddon()` creates a `napi_env` for the addon.
Its lifetime is tied to the context:

- Finalizers never run during garbage collection. They are queued and
  run from a job, so call `JS_ExecutePendingJob()` regularly.
- When the last reference to the context is released with
  `JS_FreeContext()`, all finalizers of its addons run, also those of
  objects that are still alive, followed by the instance data
  finalizers. Calling a function of the addon afterwards throws a
  `TypeError`.
- If that `JS_FreeContext()` call is made during garbage collection, for
  example from a class finalizer, the finalizers run in
  `JS_FreeRuntime()` instead.
- The finalizer of an external `ArrayBuffer` that is still alive at that
  point runs when the buffer is freed. Its `napi_env` has no context
  anymore; it should only release the memory.

## Memory handling

Use `JS_SetMemoryLimit()` to set a global memory allocation limit
to a given `JSRuntime`.

Custom memory allocation functions can be provided with `JS_NewRuntime2()`.

The maximum system stack size can be set with `JS_SetMaxStackSize()`.

## Random numbers

The engine seeds its hash tables and `Math.random()` with random bytes
from the operating system. `JS_NewRuntime3()` takes a `JSRuntimeOptions`
with a `random_bytes` callback to supply them from elsewhere, for
example to make runs reproducible. Creating a runtime or a context
fails when no random bytes can be obtained.

## Time

`Date` and `performance` read the operating system's clocks and time
zone. Platforms without a real-time clock, such as FreeRTOS on a
microcontroller, can supply them through `JSRuntimeOptions` instead:

- `realtime_clock` returns the current time in nanoseconds since the
  Unix epoch. It is used by `Date.now()`, `new Date()`, `Date()` and
  `performance.timeOrigin`.
- `monotonic_clock` returns the current time in nanoseconds from any
  starting point. Only the difference between two readings matters.
  It is used by `performance.now()` and must not go backwards, so it
  should not follow the real-time clock when that is adjusted.
- `timezone_offset` returns the difference in minutes between UTC and
  local time at a given time, in milliseconds since the Unix epoch,
  with the sign of `Date.prototype.getTimezoneOffset()`: UTC+2 is
  `-120`. Results beyond a day either way are clamped.

The callbacks get `clock_opaque` as their first argument. A callback
left `NULL` falls back to the operating system. They run on the thread
that runs the runtime.

Build with `QJS_DISABLE_OS_CLOCK` (CMake option of the same name, meson
option `os_clock=false`) to drop the fallbacks, for platforms where
`gettimeofday()`, `clock_gettime()` or `localtime_r()` don't link.
Without a callback, the clocks then read zero and local time is UTC.
`Atomics.wait()` still uses the operating system's clock in builds
with threads.

## Execution timeout and interrupts

Use `JS_SetInterruptHandler()` to set a callback which is
regularly called by the engine when it is executing code. This
callback can be used to implement an execution timeout.

It is used by the command line interpreter to implement a
`Ctrl-C` handler.
