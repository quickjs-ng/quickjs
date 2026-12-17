import {assert} from "./assert.js"

// Capturing a stack trace took a reference to Error.prepareStackTrace and
// released it only when the value was callable.

function collected(f) {
    let o = {}
    const ref = new WeakRef(o)
    Error.prepareStackTrace = o
    f()
    Error.prepareStackTrace = undefined
    o = undefined
    gc()
    return ref.deref() === undefined
}

assert(collected(() => {}), true)
assert(collected(() => { new Error("x") }), true)
assert(collected(() => { try { null.x } catch {} }), true)
assert(collected(() => { Error.captureStackTrace({}) }), true)
assert(collected(() => {
    const limit = Error.stackTraceLimit
    Error.stackTraceLimit = 0
    Error.captureStackTrace({})
    Error.stackTraceLimit = limit
}), true)

// a callable value is called, and released afterwards
{
    let calls = 0
    let f = () => {
        calls++
        return "trace"
    }
    const ref = new WeakRef(f)
    Error.prepareStackTrace = f
    assert(new Error("x").stack, "trace")
    Error.prepareStackTrace = undefined
    f = undefined
    gc()
    assert(calls, 1)
    assert(ref.deref(), undefined)
}
