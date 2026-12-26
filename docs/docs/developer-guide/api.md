# API Reference

The most commonly used types and functions from `quickjs.h`. The
`js_init_*`, `js_module_loader` and `js_std_*` functions are from
`quickjs-libc.h`. See [the introduction](intro.md) for how the pieces fit
together.

Conventions:

- Functions that return a `JSValue` return `JS_EXCEPTION` on error.
  Functions that return an `int` return -1, and functions that return
  a pointer return `NULL`. The exception is then pending in the runtime,
  see [`JS_GetException`](#js_getexception).
- A returned `JSValue` belongs to the caller, who must free it with
  [`JS_FreeValue`](#js_freevalue). A `JSValue` parameter is taken over
  by the function, even when it fails. A `JSValueConst` parameter is
  borrowed: the caller keeps ownership.
- C strings are NUL-terminated, unless a length is passed. They are
  WTF-8: UTF-8 that can also encode lone surrogates. Strings passed in
  can contain them, and returned strings do when the JavaScript string
  does. Invalid bytes in strings passed in become U+FFFD.

## Contents

- [`JSAtom`](#jsatom)
- [`JSCFunction`](#jscfunction)
- [`JSCFunctionListEntry`](#jscfunctionlistentry)
- [`JSClassDef`](#jsclassdef)
- [`JSClassID`](#jsclassid)
- [`JSContext`](#jscontext)
- [`JSModuleDef`](#jsmoduledef)
- [`JSPropertyEnum`](#jspropertyenum)
- [`JSRuntime`](#jsruntime)
- [`JSRuntimeOptions`](#jsruntimeoptions)
- [`JSValue`](#jsvalue)
- [`JSValueConst`](#jsvalueconst)
- [`JS_AddModuleExport`](#js_addmoduleexport)
- [`JS_AddModuleExportList`](#js_addmoduleexportlist)
- [`JS_AtomToCString`](#js_atomtocstring)
- [`JS_Call`](#js_call)
- [`JS_CallConstructor`](#js_callconstructor)
- [`JS_DefinePropertyGetSet`](#js_definepropertygetset)
- [`JS_DefinePropertyValue`](#js_definepropertyvalue)
- [`JS_DefinePropertyValueStr`](#js_definepropertyvaluestr)
- [`JS_DefinePropertyValueUint32`](#js_definepropertyvalueuint32)
- [`JS_DeleteProperty`](#js_deleteproperty)
- [`JS_DupContext`](#js_dupcontext)
- [`JS_DupValue`](#js_dupvalue)
- [`JS_Eval`](#js_eval)
- [`JS_EvalFunction`](#js_evalfunction)
- [`JS_ExecutePendingJob`](#js_executependingjob)
- [`JS_FreeAtom`](#js_freeatom)
- [`JS_FreeCString`](#js_freecstring)
- [`JS_FreeContext`](#js_freecontext)
- [`JS_FreePropertyEnum`](#js_freepropertyenum)
- [`JS_FreeRuntime`](#js_freeruntime)
- [`JS_FreeValue`](#js_freevalue)
- [`JS_FreeValueRT`](#js_freevaluert)
- [`JS_GetArrayBuffer`](#js_getarraybuffer)
- [`JS_GetClassProto`](#js_getclassproto)
- [`JS_GetContextOpaque`](#js_getcontextopaque)
- [`JS_GetException`](#js_getexception)
- [`JS_GetGlobalObject`](#js_getglobalobject)
- [`JS_GetLength`](#js_getlength)
- [`JS_GetOpaque`](#js_getopaque)
- [`JS_GetOpaque2`](#js_getopaque2)
- [`JS_GetOwnPropertyNames`](#js_getownpropertynames)
- [`JS_GetProperty`](#js_getproperty)
- [`JS_GetPropertyStr`](#js_getpropertystr)
- [`JS_GetPropertyUint32`](#js_getpropertyuint32)
- [`JS_GetPrototype`](#js_getprototype)
- [`JS_GetRuntime`](#js_getruntime)
- [`JS_GetRuntimeOpaque`](#js_getruntimeopaque)
- [`JS_GetUint8Array`](#js_getuint8array)
- [`JS_HasException`](#js_hasexception)
- [`JS_HasProperty`](#js_hasproperty)
- [`JS_Invoke`](#js_invoke)
- [`JS_IsArray`](#js_isarray)
- [`JS_IsBigInt`](#js_isbigint)
- [`JS_IsBool`](#js_isbool)
- [`JS_IsError`](#js_iserror)
- [`JS_IsException`](#js_isexception)
- [`JS_IsFunction`](#js_isfunction)
- [`JS_IsJobPending`](#js_isjobpending)
- [`JS_IsNull`](#js_isnull)
- [`JS_IsNumber`](#js_isnumber)
- [`JS_IsObject`](#js_isobject)
- [`JS_IsPromise`](#js_ispromise)
- [`JS_IsString`](#js_isstring)
- [`JS_IsSymbol`](#js_issymbol)
- [`JS_IsUndefined`](#js_isundefined)
- [`JS_JSONStringify`](#js_jsonstringify)
- [`JS_MarkValue`](#js_markvalue)
- [`JS_NewArray`](#js_newarray)
- [`JS_NewArrayBufferCopy`](#js_newarraybuffercopy)
- [`JS_NewArrayFrom`](#js_newarrayfrom)
- [`JS_NewAtom`](#js_newatom)
- [`JS_NewBigInt64`](#js_newbigint64)
- [`JS_NewBool`](#js_newbool)
- [`JS_NewCClosure`](#js_newcclosure)
- [`JS_NewCFunction`](#js_newcfunction)
- [`JS_NewCFunction2`](#js_newcfunction2)
- [`JS_NewCFunctionData`](#js_newcfunctiondata)
- [`JS_NewCModule`](#js_newcmodule)
- [`JS_NewClass`](#js_newclass)
- [`JS_NewClassID`](#js_newclassid)
- [`JS_NewContext`](#js_newcontext)
- [`JS_NewContextRaw`](#js_newcontextraw)
- [`JS_NewDOMException`](#js_newdomexception)
- [`JS_NewFloat64`](#js_newfloat64)
- [`JS_NewInt32`](#js_newint32)
- [`JS_NewInt64`](#js_newint64)
- [`JS_NewNapiAddon`](#js_newnapiaddon)
- [`JS_NewObject`](#js_newobject)
- [`JS_NewObjectClass`](#js_newobjectclass)
- [`JS_NewObjectProtoClass`](#js_newobjectprotoclass)
- [`JS_NewPromiseCapability`](#js_newpromisecapability)
- [`JS_NewQuotaExceededError`](#js_newquotaexceedederror)
- [`JS_NewRuntime`](#js_newruntime)
- [`JS_NewRuntime3`](#js_newruntime3)
- [`JS_NewString`](#js_newstring)
- [`JS_NewStringLen`](#js_newstringlen)
- [`JS_NewUint32`](#js_newuint32)
- [`JS_ParseJSON`](#js_parsejson)
- [`JS_PromiseResult`](#js_promiseresult)
- [`JS_PromiseState`](#js_promisestate)
- [`JS_ReadObject`](#js_readobject)
- [`JS_RunGC`](#js_rungc)
- [`JS_SetClassProto`](#js_setclassproto)
- [`JS_SetConstructor`](#js_setconstructor)
- [`JS_SetContextOpaque`](#js_setcontextopaque)
- [`JS_SetHostPromiseRejectionTracker`](#js_sethostpromiserejectiontracker)
- [`JS_SetInterruptHandler`](#js_setinterrupthandler)
- [`JS_SetMaxStackSize`](#js_setmaxstacksize)
- [`JS_SetMemoryLimit`](#js_setmemorylimit)
- [`JS_SetModuleExport`](#js_setmoduleexport)
- [`JS_SetModuleExportList`](#js_setmoduleexportlist)
- [`JS_SetModuleLoaderFunc2`](#js_setmoduleloaderfunc2)
- [`JS_SetOpaque`](#js_setopaque)
- [`JS_SetProperty`](#js_setproperty)
- [`JS_SetPropertyFunctionList`](#js_setpropertyfunctionlist)
- [`JS_SetPropertyStr`](#js_setpropertystr)
- [`JS_SetPropertyUint32`](#js_setpropertyuint32)
- [`JS_SetRuntimeOpaque`](#js_setruntimeopaque)
- [`JS_Throw`](#js_throw)
- [`JS_ThrowDOMException`](#js_throwdomexception)
- [`JS_ThrowInternalError`](#js_throwinternalerror)
- [`JS_ThrowOutOfMemory`](#js_throwoutofmemory)
- [`JS_ThrowPlainError`](#js_throwplainerror)
- [`JS_ThrowQuotaExceededError`](#js_throwquotaexceedederror)
- [`JS_ThrowRangeError`](#js_throwrangeerror)
- [`JS_ThrowReferenceError`](#js_throwreferenceerror)
- [`JS_ThrowSyntaxError`](#js_throwsyntaxerror)
- [`JS_ThrowTypeError`](#js_throwtypeerror)
- [`JS_ToBigInt64`](#js_tobigint64)
- [`JS_ToBool`](#js_tobool)
- [`JS_ToCString`](#js_tocstring)
- [`JS_ToCStringLen`](#js_tocstringlen)
- [`JS_ToFloat64`](#js_tofloat64)
- [`JS_ToInt32`](#js_toint32)
- [`JS_ToInt64`](#js_toint64)
- [`JS_ToString`](#js_tostring)
- [`JS_ToUint32`](#js_touint32)
- [`JS_UNDEFINED`](#js_undefined)
- [`JS_ValueToAtom`](#js_valuetoatom)
- [`JS_WriteObject`](#js_writeobject)
- [`js_free`](#js_free)
- [`js_init_module_os`](#js_init_module_os)
- [`js_init_module_std`](#js_init_module_std)
- [`js_malloc`](#js_malloc)
- [`js_mallocz`](#js_mallocz)
- [`js_module_loader`](#js_module_loader)
- [`js_std_add_helpers`](#js_std_add_helpers)
- [`js_std_await`](#js_std_await)
- [`js_std_dump_error`](#js_std_dump_error)
- [`js_std_eval_binary`](#js_std_eval_binary)
- [`js_std_free_handlers`](#js_std_free_handlers)
- [`js_std_init_handlers`](#js_std_init_handlers)
- [`js_std_loop`](#js_std_loop)
- [`js_std_promise_rejection_tracker`](#js_std_promise_rejection_tracker)

## Reference

### JSAtom

```c
typedef uint32_t JSAtom;
```

An interned string or symbol, used as a property key. Atoms are reference
counted: free them with [`JS_FreeAtom`](#js_freeatom). `JS_ATOM_NULL`
signals an error.

### JSCFunction

```c
typedef JSValue JSCFunction(JSContext *ctx, JSValueConst this_val,
                            int argc, JSValueConst *argv);
```

A C function that JavaScript can call. `this_val` and `argv` are
borrowed. When `argc` is less than the function's declared length, `argv`
is padded with `JS_UNDEFINED` up to that length. Returns a new value, or
`JS_EXCEPTION`.

### JSCFunctionListEntry

A table entry for [`JS_SetPropertyFunctionList`](#js_setpropertyfunctionlist)
and [`JS_SetModuleExportList`](#js_setmoduleexportlist). Create entries
with these macros:

- `JS_CFUNC_DEF(name, length, func)`: a method.
- `JS_CFUNC_MAGIC_DEF(name, length, func, magic)`: a method that gets
  `magic` as an extra argument.
- `JS_CGETSET_DEF(name, getter, setter)`: an accessor property.
- `JS_CGETSET_MAGIC_DEF(name, getter, setter, magic)`
- `JS_PROP_STRING_DEF(name, str, flags)`, `JS_PROP_INT32_DEF`,
  `JS_PROP_INT64_DEF`, `JS_PROP_DOUBLE_DEF`, `JS_PROP_BOOL_DEF`: constants.
- `JS_OBJECT_DEF(name, tab, len, flags)`: a nested object.
- `JS_ALIAS_DEF(name, from)`: another name for property `from`.

```c
static const JSCFunctionListEntry point_proto_funcs[] = {
    JS_CGETSET_MAGIC_DEF("x", point_get, point_set, 0),
    JS_CGETSET_MAGIC_DEF("y", point_get, point_set, 1),
    JS_CFUNC_DEF("norm", 0, point_norm),
};
```

### JSClassDef

```c
typedef struct JSClassDef {
    const char *class_name;
    JSClassFinalizer *finalizer;
    JSClassGCMark *gc_mark;
    JSClassCall *call;
    JSClassExoticMethods *exotic;
} JSClassDef;
```

Describes a class for [`JS_NewClass`](#js_newclass). `finalizer` runs when
an object of the class is freed and must not run JavaScript. `gc_mark`
reports the `JSValue`s the object holds, with
[`JS_MarkValue`](#js_markvalue). `call` makes objects callable. `exotic`
overrides property access. Unused fields can be `NULL`.

### JSClassID

```c
typedef uint32_t JSClassID;
```

Identifies a class. Allocate one with [`JS_NewClassID`](#js_newclassid).

### JSContext

A realm: a global object and its own set of built-in objects. A context
belongs to one runtime. Contexts of the same runtime can share objects.
Reference counted, see [`JS_DupContext`](#js_dupcontext).

### JSModuleDef

An opaque handle to a module. Created by
[`JS_NewCModule`](#js_newcmodule) and returned by module loaders.

### JSPropertyEnum

```c
typedef struct JSPropertyEnum {
    bool is_enumerable;
    JSAtom atom;
} JSPropertyEnum;
```

An element of the array from
[`JS_GetOwnPropertyNames`](#js_getownpropertynames).

### JSRuntime

A heap with its garbage collector, atoms, classes and job queue. Objects
cannot move between runtimes. A runtime must only be used from one thread
at a time.

### JSRuntimeOptions

Options for [`JS_NewRuntime3`](#js_newruntime3): allocator, source of
random bytes, clocks and time zone. Set `version` to
`JS_RUNTIME_OPTIONS_VERSION` and leave unused fields zero.

### JSValue

A JavaScript value, passed by value. Strings, symbols, objects and
bigints are reference counted. Inspect values with the `JS_Is*` functions
and convert them with the `JS_To*` functions; don't read the fields.

### JSValueConst

The same type as `JSValue`. It marks a value as borrowed.

### JS_AddModuleExport

```c
int JS_AddModuleExport(JSContext *ctx, JSModuleDef *m, const char *name);
```

Declares an export of a C module. Call it right after
[`JS_NewCModule`](#js_newcmodule), before the module is imported.

### JS_AddModuleExportList

```c
int JS_AddModuleExportList(JSContext *ctx, JSModuleDef *m,
                           const JSCFunctionListEntry *tab, int len);
```

Declares an export for each entry of `tab`.

### JS_AtomToCString

```c
const char *JS_AtomToCString(JSContext *ctx, JSAtom atom);
```

Returns the atom as a C string. Free it with
[`JS_FreeCString`](#js_freecstring).

### JS_Call

```c
JSValue JS_Call(JSContext *ctx, JSValueConst func_obj, JSValueConst this_obj,
                int argc, JSValueConst *argv);
```

Calls `func_obj` with `this_obj` and the arguments in `argv`.

### JS_CallConstructor

```c
JSValue JS_CallConstructor(JSContext *ctx, JSValueConst func_obj,
                           int argc, JSValueConst *argv);
```

Same as `new func_obj(...argv)` in JavaScript.

### JS_DefinePropertyGetSet

```c
int JS_DefinePropertyGetSet(JSContext *ctx, JSValueConst this_obj,
                            JSAtom prop, JSValue getter, JSValue setter,
                            int flags);
```

Defines an accessor property. Pass `JS_UNDEFINED` for a missing getter or
setter. Takes ownership of `getter` and `setter`.

### JS_DefinePropertyValue

```c
int JS_DefinePropertyValue(JSContext *ctx, JSValueConst this_obj,
                           JSAtom prop, JSValue val, int flags);
```

Defines an own data property, like `Object.defineProperty()`. Takes
ownership of `val`. `flags` is a mix of `JS_PROP_CONFIGURABLE`,
`JS_PROP_WRITABLE` and `JS_PROP_ENUMERABLE`; `JS_PROP_C_W_E` sets all
three. Returns -1 on exception, otherwise true or false. Add
`JS_PROP_THROW` to throw instead of returning false.

### JS_DefinePropertyValueStr

```c
int JS_DefinePropertyValueStr(JSContext *ctx, JSValueConst this_obj,
                              const char *prop, JSValue val, int flags);
```

Like [`JS_DefinePropertyValue`](#js_definepropertyvalue), with the
property name as a C string.

### JS_DefinePropertyValueUint32

```c
int JS_DefinePropertyValueUint32(JSContext *ctx, JSValueConst this_obj,
                                 uint32_t idx, JSValue val, int flags);
```

Like [`JS_DefinePropertyValue`](#js_definepropertyvalue), with an array
index.

### JS_DeleteProperty

```c
int JS_DeleteProperty(JSContext *ctx, JSValueConst obj, JSAtom prop, int flags);
```

Same as `delete obj[prop]`. Returns -1 on exception, otherwise true or
false. Pass `JS_PROP_THROW` to throw instead of returning false.

### JS_DupContext

```c
JSContext *JS_DupContext(JSContext *ctx);
```

Takes a new reference to `ctx` and returns it.
[`JS_FreeContext`](#js_freecontext) drops it.

### JS_DupValue

```c
JSValue JS_DupValue(JSContext *ctx, JSValueConst v);
```

Takes a new reference to `v` and returns it. Use it to keep a borrowed
value, or to pass one to a function that takes ownership.
`JS_DupValueRT()` does the same with a `JSRuntime`.

### JS_Eval

```c
JSValue JS_Eval(JSContext *ctx, const char *input, size_t input_len,
                const char *filename, int eval_flags);
```

Compiles and runs `input`, which must have a NUL byte at
`input[input_len]`. `filename` shows up in stack traces and is the base
for relative module imports. `eval_flags`:

- `JS_EVAL_TYPE_GLOBAL`: a script (the default). Returns the value of
  the last statement.
- `JS_EVAL_TYPE_MODULE`: a module. Returns a promise that settles when
  the module has run.
- `JS_EVAL_FLAG_STRICT`: run the script in strict mode.
- `JS_EVAL_FLAG_COMPILE_ONLY`: compile only. Pass the result to
  [`JS_EvalFunction`](#js_evalfunction) or
  [`JS_WriteObject`](#js_writeobject).
- `JS_EVAL_FLAG_ASYNC`: allow top-level `await` in a script. Returns a
  promise.

### JS_EvalFunction

```c
JSValue JS_EvalFunction(JSContext *ctx, JSValue fun_obj);
```

Runs a script or module from `JS_EVAL_FLAG_COMPILE_ONLY` or
[`JS_ReadObject`](#js_readobject). Takes ownership of `fun_obj`. For a
module, returns a promise.

### JS_ExecutePendingJob

```c
int JS_ExecutePendingJob(JSRuntime *rt, JSContext **pctx);
```

Runs the next job, such as a promise reaction, from the job queue.
Returns 1 when it ran a job, 0 when the queue was empty, and -1 when the
job threw. `*pctx` is set to the job's context, which holds the
exception. Promises only make progress when something calls this:

```c
for (;;) {
    int r = JS_ExecutePendingJob(rt, &ctx1);
    if (r == 0)
        break;
    if (r < 0)
        handle_exception(ctx1);
}
```

### JS_FreeAtom

```c
void JS_FreeAtom(JSContext *ctx, JSAtom v);
```

Drops a reference to an atom. `JS_FreeAtomRT()` does the same with a
`JSRuntime`.

### JS_FreeCString

```c
void JS_FreeCString(JSContext *ctx, const char *ptr);
```

Frees a string from [`JS_ToCString`](#js_tocstring),
[`JS_ToCStringLen`](#js_tocstringlen) or
[`JS_AtomToCString`](#js_atomtocstring). `ptr` can be `NULL`.

### JS_FreeContext

```c
void JS_FreeContext(JSContext *ctx);
```

Drops a reference to `ctx`, and frees it when it was the last one.

Releasing the embedder's last reference also runs the finalizers of the
context's [Node-API addons](./intro#node-api-addons).

### JS_FreePropertyEnum

```c
void JS_FreePropertyEnum(JSContext *ctx, JSPropertyEnum *tab, uint32_t len);
```

Frees the array from [`JS_GetOwnPropertyNames`](#js_getownpropertynames)
and its atoms.

### JS_FreeRuntime

```c
void JS_FreeRuntime(JSRuntime *rt);
```

Frees the runtime. Free all contexts and values first: a leaked object
triggers an assertion failure.

### JS_FreeValue

```c
void JS_FreeValue(JSContext *ctx, JSValue v);
```

Drops a reference to `v`, and frees it when it was the last one. Safe to
call on any value, including numbers and `JS_EXCEPTION`.
`JS_FreeValues(ctx, a, b, ...)` frees up to eight values.

### JS_FreeValueRT

```c
void JS_FreeValueRT(JSRuntime *rt, JSValue v);
```

Like [`JS_FreeValue`](#js_freevalue), for places that have no context,
such as class finalizers.

### JS_GetArrayBuffer

```c
uint8_t *JS_GetArrayBuffer(JSContext *ctx, size_t *psize, JSValueConst obj);
```

Returns the contents of an `ArrayBuffer` and stores its size in
`*psize`. Throws when `obj` is not an `ArrayBuffer`.

### JS_GetClassProto

```c
JSValue JS_GetClassProto(JSContext *ctx, JSClassID class_id);
```

Returns the prototype that [`JS_SetClassProto`](#js_setclassproto) set
for `class_id` in this context.

### JS_GetContextOpaque

```c
void *JS_GetContextOpaque(JSContext *ctx);
```

Returns the pointer from [`JS_SetContextOpaque`](#js_setcontextopaque).

### JS_GetException

```c
JSValue JS_GetException(JSContext *ctx);
```

Returns the pending exception and clears it. Returns `JS_UNINITIALIZED`
when there is none. The exception is usually an `Error` object; its
`stack` property holds the stack trace.

### JS_GetGlobalObject

```c
JSValue JS_GetGlobalObject(JSContext *ctx);
```

Returns the context's global object.

### JS_GetLength

```c
int JS_GetLength(JSContext *ctx, JSValueConst obj, int64_t *pres);
```

Reads the `length` property of `obj` into `*pres`.

### JS_GetOpaque

```c
void *JS_GetOpaque(JSValueConst obj, JSClassID class_id);
```

Returns the C pointer stored in `obj`, or `NULL` when `obj` is not an
object of class `class_id`.

### JS_GetOpaque2

```c
void *JS_GetOpaque2(JSContext *ctx, JSValueConst obj, JSClassID class_id);
```

Like [`JS_GetOpaque`](#js_getopaque), but throws a `TypeError` when `obj`
is not of class `class_id`. Use it to check `this_val` in methods.

### JS_GetOwnPropertyNames

```c
int JS_GetOwnPropertyNames(JSContext *ctx, JSPropertyEnum **ptab,
                           uint32_t *plen, JSValueConst obj, int flags);
```

Lists the own property keys of `obj`. `flags` is a mix of
`JS_GPN_STRING_MASK`, `JS_GPN_SYMBOL_MASK` and `JS_GPN_ENUM_ONLY`. Free
the array with [`JS_FreePropertyEnum`](#js_freepropertyenum).

### JS_GetProperty

```c
JSValue JS_GetProperty(JSContext *ctx, JSValueConst this_obj, JSAtom prop);
```

Same as `this_obj[prop]`. Returns `JS_UNDEFINED` when there is no such
property.

### JS_GetPropertyStr

```c
JSValue JS_GetPropertyStr(JSContext *ctx, JSValueConst this_obj,
                          const char *prop);
```

Like [`JS_GetProperty`](#js_getproperty), with the property name as a C
string.

### JS_GetPropertyUint32

```c
JSValue JS_GetPropertyUint32(JSContext *ctx, JSValueConst this_obj,
                             uint32_t idx);
```

Like [`JS_GetProperty`](#js_getproperty), with an array index.

### JS_GetPrototype

```c
JSValue JS_GetPrototype(JSContext *ctx, JSValueConst val);
```

Same as `Object.getPrototypeOf(val)`.

### JS_GetRuntime

```c
JSRuntime *JS_GetRuntime(JSContext *ctx);
```

Returns the runtime that `ctx` belongs to.

### JS_GetRuntimeOpaque

```c
void *JS_GetRuntimeOpaque(JSRuntime *rt);
```

Returns the pointer from [`JS_SetRuntimeOpaque`](#js_setruntimeopaque).

### JS_GetUint8Array

```c
uint8_t *JS_GetUint8Array(JSContext *ctx, size_t *psize, JSValueConst obj);
```

Returns the contents of a `Uint8Array` and stores its length in
`*psize`. Throws when `obj` is not a `Uint8Array`.

### JS_HasException

```c
bool JS_HasException(JSContext *ctx);
```

Returns true when an exception is pending.

### JS_HasProperty

```c
int JS_HasProperty(JSContext *ctx, JSValueConst this_obj, JSAtom prop);
```

Same as `prop in this_obj`. Returns -1 on exception, otherwise true or
false.

### JS_Invoke

```c
JSValue JS_Invoke(JSContext *ctx, JSValueConst this_val, JSAtom atom,
                  int argc, JSValueConst *argv);
```

Calls method `atom` of `this_val`, like `this_val[atom](...argv)`.

### JS_IsArray

```c
bool JS_IsArray(JSValueConst val);
```

Returns true when `val` is an `Array`. A proxy of an array is not.

### JS_IsBigInt

```c
bool JS_IsBigInt(JSValueConst v);
```

Returns true when `v` is a bigint.

### JS_IsBool

```c
bool JS_IsBool(JSValueConst v);
```

Returns true when `v` is `true` or `false`.

### JS_IsError

```c
bool JS_IsError(JSValueConst val);
```

Returns true when `val` is an `Error` or `DOMException` object.

### JS_IsException

```c
bool JS_IsException(JSValueConst v);
```

Returns true when `v` is `JS_EXCEPTION`. Check every returned value with
it:

```c
JSValue val = JS_GetPropertyStr(ctx, obj, "name");
if (JS_IsException(val))
    return JS_EXCEPTION;
```

### JS_IsFunction

```c
bool JS_IsFunction(JSContext *ctx, JSValueConst val);
```

Returns true when `val` can be called.

### JS_IsJobPending

```c
bool JS_IsJobPending(JSRuntime *rt);
```

Returns true when the job queue is not empty.

### JS_IsNull

```c
bool JS_IsNull(JSValueConst v);
```

Returns true when `v` is `null`.

### JS_IsNumber

```c
bool JS_IsNumber(JSValueConst v);
```

Returns true when `v` is a number. Bigints are not numbers.

### JS_IsObject

```c
bool JS_IsObject(JSValueConst v);
```

Returns true when `v` is an object, including functions and arrays.

### JS_IsPromise

```c
bool JS_IsPromise(JSValueConst val);
```

Returns true when `val` is a promise.

### JS_IsString

```c
bool JS_IsString(JSValueConst v);
```

Returns true when `v` is a string.

### JS_IsSymbol

```c
bool JS_IsSymbol(JSValueConst v);
```

Returns true when `v` is a symbol.

### JS_IsUndefined

```c
bool JS_IsUndefined(JSValueConst v);
```

Returns true when `v` is `undefined`.

### JS_JSONStringify

```c
JSValue JS_JSONStringify(JSContext *ctx, JSValueConst obj,
                         JSValueConst replacer, JSValueConst space0);
```

Same as `JSON.stringify(obj, replacer, space0)`. Pass `JS_UNDEFINED` for
the defaults.

### JS_MarkValue

```c
void JS_MarkValue(JSRuntime *rt, JSValueConst val, JS_MarkFunc *mark_func);
```

Reports a value that a C object holds to the cycle collector. Call it
from a class's `gc_mark` method for every `JSValue` the object holds.

### JS_NewArray

```c
JSValue JS_NewArray(JSContext *ctx);
```

Returns a new, empty array.

### JS_NewArrayBufferCopy

```c
JSValue JS_NewArrayBufferCopy(JSContext *ctx, const uint8_t *buf, size_t len);
```

Returns a new `ArrayBuffer` with a copy of `buf`.

### JS_NewArrayFrom

```c
JSValue JS_NewArrayFrom(JSContext *ctx, int count, const JSValue *values);
```

Returns a new array with the elements in `values`. Takes ownership of
the values.

### JS_NewAtom

```c
JSAtom JS_NewAtom(JSContext *ctx, const char *str);
```

Returns the atom for `str`. Free it with [`JS_FreeAtom`](#js_freeatom).

### JS_NewBigInt64

```c
JSValue JS_NewBigInt64(JSContext *ctx, int64_t v);
```

Returns a bigint. `JS_NewBigUint64()` takes a `uint64_t`.

### JS_NewBool

```c
JSValue JS_NewBool(JSContext *ctx, bool val);
```

Returns `true` or `false`. `JS_TRUE` and `JS_FALSE` are constants for
the same values.

### JS_NewCClosure

```c
JSValue JS_NewCClosure(JSContext *ctx, JSCClosure *func, const char *name,
                       JSCClosureFinalizerFunc *opaque_finalize,
                       int length, int magic, void *opaque);
```

Like [`JS_NewCFunction2`](#js_newcfunction2), but `func` also gets
`opaque`. `opaque_finalize` is called with `opaque` when the function is
freed; it can be `NULL`.

### JS_NewCFunction

```c
JSValue JS_NewCFunction(JSContext *ctx, JSCFunction *func, const char *name,
                        int length);
```

Returns a function object that calls `func`. `length` becomes the
function's `length` property.

### JS_NewCFunction2

```c
JSValue JS_NewCFunction2(JSContext *ctx, JSCFunction *func, const char *name,
                         int length, JSCFunctionEnum cproto, int magic);
```

Like [`JS_NewCFunction`](#js_newcfunction), with a kind of function in
`cproto`: `JS_CFUNC_generic` for a plain function,
`JS_CFUNC_generic_magic` for one that gets `magic`, and
`JS_CFUNC_constructor` for one that must be called with `new`. A
constructor gets `new.target` in `this_val`.

### JS_NewCFunctionData

```c
JSValue JS_NewCFunctionData(JSContext *ctx, JSCFunctionData *func,
                            int length, int magic, int data_len,
                            JSValueConst *data);
```

Returns a function that holds a copy of the `data_len` values in `data`
and passes them to `func` in `func_data`.

### JS_NewCModule

```c
JSModuleDef *JS_NewCModule(JSContext *ctx, const char *name_str,
                           JSModuleInitFunc *func);
```

Creates a module implemented in C. Declare its exports with
[`JS_AddModuleExport`](#js_addmoduleexport). `func` runs when the module
is first imported and must give each export a value with
[`JS_SetModuleExport`](#js_setmoduleexport).

### JS_NewClass

```c
int JS_NewClass(JSRuntime *rt, JSClassID class_id, const JSClassDef *class_def);
```

Registers a class with the runtime. Do this once per runtime, before
creating objects of the class.

### JS_NewClassID

```c
JSClassID JS_NewClassID(JSRuntime *rt, JSClassID *pclass_id);
```

Allocates a class ID when `*pclass_id` is 0, stores it in `*pclass_id`
and returns it. Otherwise returns `*pclass_id`. Pass a pointer to a
static variable that starts at 0.

### JS_NewContext

```c
JSContext *JS_NewContext(JSRuntime *rt);
```

Creates a context with all standard built-in objects.

### JS_NewContextRaw

```c
JSContext *JS_NewContextRaw(JSRuntime *rt);
```

Creates a context without built-in objects. Add the ones you need with
`JS_AddIntrinsicBaseObjects()`, which must come first, and the other
`JS_AddIntrinsic*()` functions.

### JS_NewDOMException

```c
JSValue JS_NewDOMException(JSContext *ctx, const char *name, const char *fmt, ...);
```

Creates a `DOMException` with a name like `"AbortError"` and a
`printf`-style message, without throwing it.

### JS_NewFloat64

```c
JSValue JS_NewFloat64(JSContext *ctx, double val);
```

Returns a number.

### JS_NewInt32

```c
JSValue JS_NewInt32(JSContext *ctx, int32_t val);
```

Returns a number.

### JS_NewInt64

```c
JSValue JS_NewInt64(JSContext *ctx, int64_t val);
```

Returns a number. Values beyond ±2^53 lose precision.

### JS_NewNapiAddon

```c
typedef struct napi_value__ *JSNapiInitFunc(struct napi_env__ *env,
                                            struct napi_value__ *exports);
JSValue JS_NewNapiAddon(JSContext *ctx, JSNapiInitFunc *init);
```

Calls the init function of a Node-API addon, usually its
`napi_register_module_v1`, with a new `napi_env` and an empty exports
object. Returns what `init` returns, or the exports object if that is
`NULL`, or `JS_EXCEPTION`.

[Node-API addons](./intro#node-api-addons) explains when the addon's
finalizers run.

Throws a `TypeError` if QuickJS was built without `-DQJS_ENABLE_NAPI`.

### JS_NewObject

```c
JSValue JS_NewObject(JSContext *ctx);
```

Returns a new, empty object, like `{}`.

### JS_NewObjectClass

```c
JSValue JS_NewObjectClass(JSContext *ctx, JSClassID class_id);
```

Returns a new object of class `class_id`, with the prototype from
[`JS_SetClassProto`](#js_setclassproto).

### JS_NewObjectProtoClass

```c
JSValue JS_NewObjectProtoClass(JSContext *ctx, JSValueConst proto,
                               JSClassID class_id);
```

Returns a new object of class `class_id` with prototype `proto`.

### JS_NewPromiseCapability

```c
JSValue JS_NewPromiseCapability(JSContext *ctx, JSValue *resolving_funcs);
```

Returns a new promise, and stores its resolve and reject functions in
`resolving_funcs[0]` and `resolving_funcs[1]`. Settle the promise by
calling one of them with [`JS_Call`](#js_call). The caller owns all
three values.

### JS_NewQuotaExceededError

```c
JSValue JS_NewQuotaExceededError(JSContext *ctx, double quota, double requested, const char *fmt, ...);
```

Creates a `QuotaExceededError` with a `printf`-style message, without
throwing it. Pass a negative number to set `quota` or `requested` to
`null`. Throws a `TypeError` when either is not finite, and a `RangeError`
when both are set and `requested` is less than `quota`.

### JS_NewRuntime

```c
JSRuntime *JS_NewRuntime(void);
```

Creates a runtime with default options.

### JS_NewRuntime3

```c
JSRuntime *JS_NewRuntime3(const JSRuntimeOptions *options);
```

Creates a runtime with the options in
[`JSRuntimeOptions`](#jsruntimeoptions). `options` can be `NULL`.

### JS_NewString

```c
JSValue JS_NewString(JSContext *ctx, const char *str);
```

Returns a string with a copy of `str`.

### JS_NewStringLen

```c
JSValue JS_NewStringLen(JSContext *ctx, const char *str1, size_t len1);
```

Like [`JS_NewString`](#js_newstring), for `len1` bytes that need no NUL
terminator.

### JS_NewUint32

```c
JSValue JS_NewUint32(JSContext *ctx, uint32_t val);
```

Returns a number.

### JS_ParseJSON

```c
JSValue JS_ParseJSON(JSContext *ctx, const char *buf, size_t buf_len,
                     const char *filename);
```

Same as `JSON.parse()`. `buf` must have a NUL byte at `buf[buf_len]`.
`filename` shows up in syntax errors.

### JS_PromiseResult

```c
JSValue JS_PromiseResult(JSContext *ctx, JSValueConst promise);
```

Returns the value or rejection reason of a settled promise.

### JS_PromiseState

```c
JSPromiseStateEnum JS_PromiseState(JSContext *ctx, JSValueConst promise);
```

Returns `JS_PROMISE_PENDING`, `JS_PROMISE_FULFILLED` or
`JS_PROMISE_REJECTED`, or `JS_PROMISE_NOT_A_PROMISE` when `promise` is
not a promise.

### JS_ReadObject

```c
JSValue JS_ReadObject(JSContext *ctx, const uint8_t *buf, size_t buf_len,
                      int flags);
```

Reads a value from the output of [`JS_WriteObject`](#js_writeobject).
Pass `JS_READ_OBJ_BYTECODE` to read compiled code, which can then run
with [`JS_EvalFunction`](#js_evalfunction). Never read untrusted input:
bytecode is not checked.

### JS_RunGC

```c
void JS_RunGC(JSRuntime *rt);
```

Runs the cycle collector. Reference counting frees most values right
away; the collector only frees cycles. It also runs on its own as memory
use grows.

### JS_SetClassProto

```c
void JS_SetClassProto(JSContext *ctx, JSClassID class_id, JSValue obj);
```

Sets the prototype for new objects of class `class_id` in this context.
Takes ownership of `obj`.

### JS_SetConstructor

```c
int JS_SetConstructor(JSContext *ctx, JSValueConst func_obj,
                      JSValueConst proto);
```

Sets `func_obj.prototype` to `proto` and `proto.constructor` to
`func_obj`.

### JS_SetContextOpaque

```c
void JS_SetContextOpaque(JSContext *ctx, void *opaque);
```

Stores a pointer for the embedder in the context.

### JS_SetHostPromiseRejectionTracker

```c
void JS_SetHostPromiseRejectionTracker(JSRuntime *rt,
                                       JSHostPromiseRejectionTracker *cb,
                                       void *opaque);
```

Sets a callback for promises that are rejected without a handler.
`is_handled` is true when a handler is added later.

### JS_SetInterruptHandler

```c
void JS_SetInterruptHandler(JSRuntime *rt, JSInterruptHandler *cb,
                            void *opaque);
```

Sets a callback that the engine calls now and then while it runs code.
When it returns non-zero, the running code stops with an uncatchable
`InternalError`. Useful for timeouts.

### JS_SetMaxStackSize

```c
void JS_SetMaxStackSize(JSRuntime *rt, size_t stack_size);
```

Sets how much of the C stack the engine may use, 1 MiB by default. 0
disables the check. Call `JS_UpdateStackTop()` when the runtime moves to
another thread.

### JS_SetMemoryLimit

```c
void JS_SetMemoryLimit(JSRuntime *rt, size_t limit);
```

Limits the memory the runtime allocates. Allocations beyond it throw an
out-of-memory error. 0 removes the limit.

### JS_SetModuleExport

```c
int JS_SetModuleExport(JSContext *ctx, JSModuleDef *m, const char *export_name,
                       JSValue val);
```

Sets the value of an export of a C module. Call it from the module's
init function. Takes ownership of `val`.

### JS_SetModuleExportList

```c
int JS_SetModuleExportList(JSContext *ctx, JSModuleDef *m,
                           const JSCFunctionListEntry *tab, int len);
```

Sets an export for each entry of `tab`.

### JS_SetModuleLoaderFunc2

```c
void JS_SetModuleLoaderFunc2(JSRuntime *rt,
                             JSModuleNormalizeFunc *module_normalize,
                             JSModuleLoaderFunc2 *module_loader,
                             JSModuleCheckSupportedImportAttributes *module_check_attrs,
                             void *opaque);
```

Sets the functions that resolve and load imported modules. Without a
loader, only modules created with [`JS_NewCModule`](#js_newcmodule) can
be imported. `module_normalize` turns a specifier into a module name;
`NULL` resolves relative paths. `module_loader` returns the module, for
example by compiling its source with `JS_EVAL_TYPE_MODULE |
JS_EVAL_FLAG_COMPILE_ONLY`. [`js_module_loader`](#js_module_loader)
loads modules from files.

### JS_SetOpaque

```c
int JS_SetOpaque(JSValueConst obj, void *opaque);
```

Stores a C pointer in an object of a class from
[`JS_NewClass`](#js_newclass). Fails for other objects.

### JS_SetProperty

```c
int JS_SetProperty(JSContext *ctx, JSValueConst this_obj, JSAtom prop,
                   JSValue val);
```

Same as `this_obj[prop] = val`. Takes ownership of `val`. Returns -1 on
exception.

### JS_SetPropertyFunctionList

```c
int JS_SetPropertyFunctionList(JSContext *ctx, JSValueConst obj,
                               const JSCFunctionListEntry *tab, int len);
```

Defines a property on `obj` for each entry of `tab`. See
[`JSCFunctionListEntry`](#jscfunctionlistentry).

### JS_SetPropertyStr

```c
int JS_SetPropertyStr(JSContext *ctx, JSValueConst this_obj,
                      const char *prop, JSValue val);
```

Like [`JS_SetProperty`](#js_setproperty), with the property name as a C
string.

### JS_SetPropertyUint32

```c
int JS_SetPropertyUint32(JSContext *ctx, JSValueConst this_obj,
                         uint32_t idx, JSValue val);
```

Like [`JS_SetProperty`](#js_setproperty), with an array index.

### JS_SetRuntimeOpaque

```c
void JS_SetRuntimeOpaque(JSRuntime *rt, void *opaque);
```

Stores a pointer for the embedder in the runtime.

### JS_Throw

```c
JSValue JS_Throw(JSContext *ctx, JSValue obj);
```

Throws `obj` and returns `JS_EXCEPTION`, so a C function can end with
`return JS_Throw(ctx, obj);`. Takes ownership of `obj`.

### JS_ThrowDOMException

```c
JSValue JS_ThrowDOMException(JSContext *ctx, const char *name, const char *fmt, ...);
```

Like [`JS_NewDOMException`](#js_newdomexception), but throws the object
and returns `JS_EXCEPTION`.

### JS_ThrowInternalError

```c
JSValue JS_ThrowInternalError(JSContext *ctx, const char *fmt, ...);
```

Like [`JS_ThrowTypeError`](#js_throwtypeerror), for an `InternalError`.
JavaScript code cannot catch it. Use it for states the engine or
embedder cannot recover from.

### JS_ThrowOutOfMemory

```c
JSValue JS_ThrowOutOfMemory(JSContext *ctx);
```

Throws an out-of-memory `InternalError` and returns `JS_EXCEPTION`.
JavaScript code cannot catch it.

### JS_ThrowPlainError

```c
JSValue JS_ThrowPlainError(JSContext *ctx, const char *fmt, ...);
```

Like [`JS_ThrowTypeError`](#js_throwtypeerror), for an `Error`.

### JS_ThrowQuotaExceededError

```c
JSValue JS_ThrowQuotaExceededError(JSContext *ctx, double quota, double requested, const char *fmt, ...);
```

Like [`JS_NewQuotaExceededError`](#js_newquotaexceedederror), but throws
the object and returns `JS_EXCEPTION`.

### JS_ThrowRangeError

```c
JSValue JS_ThrowRangeError(JSContext *ctx, const char *fmt, ...);
```

Like [`JS_ThrowTypeError`](#js_throwtypeerror), for a `RangeError`.

### JS_ThrowReferenceError

```c
JSValue JS_ThrowReferenceError(JSContext *ctx, const char *fmt, ...);
```

Like [`JS_ThrowTypeError`](#js_throwtypeerror), for a `ReferenceError`.

### JS_ThrowSyntaxError

```c
JSValue JS_ThrowSyntaxError(JSContext *ctx, const char *fmt, ...);
```

Like [`JS_ThrowTypeError`](#js_throwtypeerror), for a `SyntaxError`.

### JS_ThrowTypeError

```c
JSValue JS_ThrowTypeError(JSContext *ctx, const char *fmt, ...);
```

Throws a `TypeError` with a `printf`-style message and returns
`JS_EXCEPTION`.

### JS_ToBigInt64

```c
int JS_ToBigInt64(JSContext *ctx, int64_t *pres, JSValueConst val);
```

Converts `val` to a bigint and stores its low 64 bits in `*pres`.
Strings and booleans are converted; numbers throw a `TypeError`.

### JS_ToBool

```c
int JS_ToBool(JSContext *ctx, JSValueConst val);
```

Returns 1 when `val` is truthy, 0 when it is falsy.

### JS_ToCString

```c
const char *JS_ToCString(JSContext *ctx, JSValueConst val);
```

Converts `val` to a string, like `String(val)`, and returns it as a
NUL-terminated UTF-8 string. Lone surrogates are kept as WTF-8. Free it
with [`JS_FreeCString`](#js_freecstring).

### JS_ToCStringLen

```c
const char *JS_ToCStringLen(JSContext *ctx, size_t *plen, JSValueConst val);
```

Like [`JS_ToCString`](#js_tocstring), and stores the length in bytes in
`*plen`. Use it when the string can contain NUL characters.

### JS_ToFloat64

```c
int JS_ToFloat64(JSContext *ctx, double *pres, JSValueConst val);
```

Converts `val` to a number, like `Number(val)`.

### JS_ToInt32

```c
int JS_ToInt32(JSContext *ctx, int32_t *pres, JSValueConst val);
```

Converts `val` to a number and then to an `int32_t`, the way `val | 0`
does: modulo 2^32, with `NaN` and infinities becoming 0.

### JS_ToInt64

```c
int JS_ToInt64(JSContext *ctx, int64_t *pres, JSValueConst val);
```

Like [`JS_ToInt32`](#js_toint32), for an `int64_t`.

### JS_ToString

```c
JSValue JS_ToString(JSContext *ctx, JSValueConst val);
```

Same as `String(val)`, but throws for symbols.

### JS_ToUint32

```c
int JS_ToUint32(JSContext *ctx, uint32_t *pres, JSValueConst val);
```

Like [`JS_ToInt32`](#js_toint32), for a `uint32_t`.

### JS_UNDEFINED

`JS_UNDEFINED`, `JS_NULL`, `JS_TRUE`, `JS_FALSE` and `JS_EXCEPTION` are
constant values. They are not reference counted, so they need no
[`JS_DupValue`](#js_dupvalue) or [`JS_FreeValue`](#js_freevalue).

### JS_ValueToAtom

```c
JSAtom JS_ValueToAtom(JSContext *ctx, JSValueConst val);
```

Converts `val` to a property key. Returns `JS_ATOM_NULL` on exception.

### JS_WriteObject

```c
uint8_t *JS_WriteObject(JSContext *ctx, size_t *psize, JSValueConst obj,
                        int flags);
```

Serializes `obj` into a buffer that [`JS_ReadObject`](#js_readobject)
can read back, and stores its size in `*psize`. Pass
`JS_WRITE_OBJ_BYTECODE` to write compiled code. Free the buffer with
[`js_free`](#js_free). The format can change between QuickJS versions.

### js_free

```c
void js_free(JSContext *ctx, void *ptr);
```

Frees memory from [`js_malloc`](#js_malloc) or
[`js_mallocz`](#js_mallocz). `js_free_rt()` does the same with a
`JSRuntime`, for use in finalizers.

### js_init_module_os

```c
JSModuleDef *js_init_module_os(JSContext *ctx, const char *module_name);
```

Registers the `os` module under `module_name`, usually `"qjs:os"`. Call
[`js_std_init_handlers`](#js_std_init_handlers) first.

### js_init_module_std

```c
JSModuleDef *js_init_module_std(JSContext *ctx, const char *module_name);
```

Registers the `std` module under `module_name`, usually `"qjs:std"`.

### js_malloc

```c
void *js_malloc(JSContext *ctx, size_t size);
```

Allocates memory with the runtime's allocator, so it counts toward the
memory limit. Throws an out-of-memory error and returns `NULL` on
failure. Free it with [`js_free`](#js_free).

### js_mallocz

```c
void *js_mallocz(JSContext *ctx, size_t size);
```

Like [`js_malloc`](#js_malloc), and zeroes the memory.

### js_module_loader

```c
JSModuleDef *js_module_loader(JSContext *ctx, const char *module_name,
                              void *opaque, JSValueConst attributes);
```

A module loader for
[`JS_SetModuleLoaderFunc2`](#js_setmoduleloaderfunc2) that loads
JavaScript modules from files, and native modules from shared
libraries.

### js_std_add_helpers

```c
void js_std_add_helpers(JSContext *ctx, int argc, char **argv);
```

Adds `console.log()`, `print()` and `scriptArgs` to the global object.
`scriptArgs` holds `argv`; pass -1 for `argc` to leave it out.

### js_std_await

```c
JSValue js_std_await(JSContext *ctx, JSValue obj);
```

When `obj` is a promise, runs jobs, timers and I/O until it settles, and
returns its value or throws its rejection reason. Returns other values
as is. Takes ownership of `obj`.

### js_std_dump_error

```c
void js_std_dump_error(JSContext *ctx);
```

Prints the pending exception and its stack trace to `stderr`, and
clears it.

### js_std_eval_binary

```c
void js_std_eval_binary(JSContext *ctx, const uint8_t *buf, size_t buf_len,
                        int flags);
```

Runs bytecode from `qjsc`. When `flags` is non-zero, only loads it, so
that other code can import it. On error, prints the exception with
[`js_std_dump_error`](#js_std_dump_error) and exits.

### js_std_free_handlers

```c
void js_std_free_handlers(JSRuntime *rt);
```

Frees the timers and handlers of the `std` and `os` modules. Call it
before [`JS_FreeContext`](#js_freecontext).

### js_std_init_handlers

```c
void js_std_init_handlers(JSRuntime *rt);
```

Sets up the event loop state of the `std` and `os` modules. Call it once
per runtime, before creating contexts that use them.

### js_std_loop

```c
int js_std_loop(JSContext *ctx);
```

Runs jobs, timers and I/O handlers until none are left. Returns non-zero
when it stopped because of an uncaught exception, which is then pending.

### js_std_promise_rejection_tracker

```c
void js_std_promise_rejection_tracker(JSContext *ctx, JSValueConst promise,
                                      JSValueConst reason, bool is_handled,
                                      void *opaque);
```

A callback for
[`JS_SetHostPromiseRejectionTracker`](#js_sethostpromiserejectiontracker)
that reports unhandled rejections the way `qjs` does.
