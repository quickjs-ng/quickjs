import {assert, assertThrows} from "./assert.js"

function test_class() {
    assert(QuotaExceededError.length, 0)
    assert(QuotaExceededError.name, "QuotaExceededError")
    assert(Object.getPrototypeOf(QuotaExceededError), DOMException)
    assert(Object.getPrototypeOf(QuotaExceededError.prototype), DOMException.prototype)
    assertThrows(TypeError, () => QuotaExceededError())
    const desc = Object.getOwnPropertyDescriptor(globalThis, "QuotaExceededError")
    assert(desc.writable, true)
    assert(desc.enumerable, false)
    assert(desc.configurable, true)
    for (const name of ["quota", "requested"]) {
        const desc = Object.getOwnPropertyDescriptor(QuotaExceededError.prototype, name)
        assert(typeof desc.get, "function")
        assert(desc.set, undefined)
        assert(desc.enumerable, true)
        assert(desc.configurable, true)
        assertThrows(TypeError, () => desc.get.call(new DOMException("", "QuotaExceededError")))
    }
}

function test_instance() {
    const ex = new QuotaExceededError()
    assert(ex instanceof QuotaExceededError)
    assert(ex instanceof DOMException)
    assert(ex instanceof Error)
    assert(Error.isError(ex))
    assert(Object.prototype.toString.call(ex), "[object QuotaExceededError]")
    assert(ex.name, "QuotaExceededError")
    assert(ex.message, "")
    assert(ex.code, 22)
    assert(ex.code, QuotaExceededError.QUOTA_EXCEEDED_ERR)
    assert(ex.quota, null)
    assert(ex.requested, null)
    assert(Object.getOwnPropertyNames(ex), ["stack"])
    assert(String(new QuotaExceededError("test")), "QuotaExceededError: test")
}

function test_options() {
    const make = options => new QuotaExceededError("", options)
    for (const options of [undefined, null, {}, {quota: undefined}]) {
        assert(make(options).quota, null)
        assert(make(options).requested, null)
    }
    let ex = make({quota: 1.5, requested: "2"})
    assert(ex.quota, 1.5)
    assert(ex.requested, 2)
    ex = make({quota: 3})
    assert(ex.quota, 3)
    assert(ex.requested, null)
    ex = make({requested: 0})
    assert(ex.quota, null)
    assert(ex.requested, 0)
    ex = make({quota: 1, requested: 1})
    assert(ex.quota, ex.requested)
    assertThrows(TypeError, () => make(42))
    assertThrows(TypeError, () => make({quota: NaN}))
    assertThrows(TypeError, () => make({requested: Infinity}))
    assertThrows(RangeError, () => make({quota: -1}))
    assertThrows(RangeError, () => make({requested: -1}))
    assertThrows(RangeError, () => make({quota: 2, requested: 1}))
}

function test_subclass() {
    class C extends QuotaExceededError {}
    const ex = new C("test", {quota: 1})
    assert(ex instanceof C)
    assert(ex.quota, 1)
    assert(ex.name, "QuotaExceededError")
}

function test_legacy_name() {
    const ex = new DOMException("", "QuotaExceededError")
    assert(!(ex instanceof QuotaExceededError))
    assert(ex.code, 22)
}

test_class()
test_instance()
test_options()
test_subclass()
test_legacy_name()
