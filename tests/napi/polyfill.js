// Just enough of node's test environment to run its Node-API tests.

globalThis.ext = os.platform === "win32" ? "dll" : "so"

globalThis.global = globalThis

const [release, version] = navigator.userAgent.split("/")
globalThis.process = {version: `v${version}`, release: {name: release}}

// timers that haven't fired yet, see mustCall()
let pending = 0

globalThis.setImmediate = function(f, ...args) {
    pending++
    return os.setTimeout(() => {
        pending--
        f(...args)
    }, 0)
}

function inspect(v) {
    try {
        return typeof v === "string" ? JSON.stringify(v) : String(v)
    } catch {
        return Object.prototype.toString.call(v)
    }
}

function fail(message, defaultMessage) {
    if (message instanceof Error)
        throw message
    throw new Error(message ?? defaultMessage)
}

function enumerableKeys(o) {
    const {propertyIsEnumerable} = Object.prototype
    return Reflect.ownKeys(o).filter(k => propertyIsEnumerable.call(o, k))
}

function isDeepStrictEqual(a, b) {
    if (Object.is(a, b))
        return true
    if (typeof a !== "object" || typeof b !== "object" || !a || !b)
        return false
    if (Object.getPrototypeOf(a) !== Object.getPrototypeOf(b))
        return false
    // boxed primitives
    for (const C of [Boolean, Number, String, Symbol, BigInt]) {
        if (a instanceof C) {
            const v = C.prototype.valueOf
            if (!Object.is(v.call(a), v.call(b)))
                return false
        }
    }
    const ka = enumerableKeys(a)
    const kb = enumerableKeys(b)
    if (ka.length !== kb.length)
        return false
    for (const k of ka) {
        if (!kb.includes(k) || !isDeepStrictEqual(a[k], b[k]))
            return false
    }
    return true
}

// |expected| is like the second argument of node's assert.throws()
function matches(err, expected) {
    if (expected === undefined)
        return true
    if (expected instanceof RegExp)
        return expected.test(String(err))
    if (typeof expected === "function") {
        if (expected.prototype !== undefined && err instanceof expected)
            return true
        if (Error.isPrototypeOf(expected) || expected === Error)
            return false
        return expected(err) === true
    }
    for (const [k, v] of Object.entries(expected)) {
        if (k === "type") {
            if (!(err instanceof v))
                return false
        } else if (v instanceof RegExp) {
            if (!v.test(err[k]))
                return false
        } else if (!isDeepStrictEqual(err[k], v)) {
            return false
        }
    }
    return true
}

const assert = globalThis.assert = function(ok, message) {
    if (!ok)
        fail(message, "assertion failed")
}

assert.ok = assert

assert.strictEqual = function(actual, expected, message) {
    if (!Object.is(actual, expected))
        fail(message, `${inspect(actual)} !== ${inspect(expected)}`)
}

assert.notStrictEqual = function(actual, expected, message) {
    if (Object.is(actual, expected))
        fail(message, `${inspect(actual)} === ${inspect(expected)}`)
}

assert.deepStrictEqual = function(actual, expected, message) {
    if (!isDeepStrictEqual(actual, expected)) {
        fail(message,
             `${inspect(actual)} not deep-equal to ${inspect(expected)}`)
    }
}

assert.notDeepStrictEqual = function(actual, expected, message) {
    if (isDeepStrictEqual(actual, expected))
        fail(message, `${inspect(actual)} deep-equal to ${inspect(expected)}`)
}

assert.throws = function(f, expected, message) {
    try {
        f()
    } catch (e) {
        if (!matches(e, expected))
            fail(message, `unexpected exception: ${inspect(e)}`)
        return
    }
    fail(message, "missing exception")
}

// functions that must be called exactly |count| times before the test ends
const mustCallChecks = []

function checkMustCall() {
    // wait until the test's own timers have run
    if (pending > 0)
        return os.setTimeout(checkMustCall, 0)
    for (const {name, count, calls, stack} of mustCallChecks) {
        if (calls.n !== count) {
            print(`${name} called ${calls.n} times, expected ${count}`)
            print(stack)
            std.exit(1)
        }
    }
}

os.setTimeout(checkMustCall, 0)

globalThis.common = {
    expectsError(f, expected) {
        assert.throws(f, expected)
    },
    mustCall(f = () => {}, count = 1) {
        const calls = {n: 0}
        const stack = new Error().stack
        const name = f.name || "<anonymous>"
        mustCallChecks.push({name, count, calls, stack})
        return function(...args) {
            calls.n++
            return f.apply(this, args)
        }
    },
    mustNotCall(message = "function should not have been called") {
        return function() {
            fail(message)
        }
    },
    crashOnUnhandledRejection() {
        // qjs already reports unhandled rejections
    },
}
