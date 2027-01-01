const addon = napi(`./test_api.${ext}`)

// an addon can be loaded more than once, each time with new exports
// and instance data of its own
{
    const other = napi(`./test_api.${ext}`)
    assert.notStrictEqual(addon, other)
    assert.strictEqual(addon.instanceCalls(), 1)
    assert.strictEqual(addon.instanceCalls(), 2)
    assert.strictEqual(other.instanceCalls(), 1)
    assert.strictEqual(addon.instanceCalls(), 3)
}

// traps must not observe wraps and type tags
function proxy(target) {
    const trap = () => { throw new Error("trap called") }
    return new Proxy(target, {
        defineProperty: trap,
        deleteProperty: trap,
        get: trap,
        getOwnPropertyDescriptor: trap,
        has: trap,
        isExtensible: trap,
        ownKeys: trap,
        preventExtensions: trap,
        set: trap,
    })
}

// type tags
{
    const M = 2n**64n - 1n
    const tags = [[0n, 0n], [1n, 0n], [0n, 1n], [M, M], [0n, 2n**63n],
                  [0x0123456789ABCDEFn, 0xFEDCBA9876543210n]]
    for (const tag of tags) {
        const target = {}
        const objects = [{}, [], () => {}, Object.freeze({}), proxy(target)]
        for (const obj of objects) {
            assert.strictEqual(addon.checkTypeTag(obj, ...tag), false)
            addon.typeTag(obj, ...tag)
            for (const other of tags) {
                const same = addon.checkTypeTag(obj, ...other)
                assert.strictEqual(same, other === tag)
            }
            assert.throws(() => addon.typeTag(obj, ...tag), /Invalid argument/)
        }
        assert.strictEqual(addon.checkTypeTag(target, ...tag), false)
        assert.deepStrictEqual(Reflect.ownKeys(objects[0]), [])
    }
    assert.throws(() => addon.typeTag(42, 0n, 0n), /An object was expected/)
    assert.throws(() => addon.checkTypeTag(42, 0n, 0n),
                  /An object was expected/)
}

// wraps and finalizers on objects that can't take new properties
{
    const target = {}
    const objects = [Object.freeze({}), proxy(target)]
    for (const obj of objects) {
        addon.wrap(obj, 42)
        assert.strictEqual(addon.unwrap(obj), 42)
        assert.throws(() => addon.wrap(obj, 43), /Invalid argument/)
        addon.addFinalizer(obj)
    }
    assert.throws(() => addon.unwrap(target), /Invalid argument/)
    assert.strictEqual(addon.finalizedCount(), 0)
    ;(function() {
        addon.addFinalizer(Object.freeze({}))
        addon.wrap(Object.freeze({}), 1)
    })()
    gc()
    assert.strictEqual(addon.finalizedCount(), 0)
    await null // finalizers run from a job
    assert.strictEqual(addon.finalizedCount(), 2)
}

// dates
{
    const d = addon.createDate(1549183351)
    assert(d instanceof Date)
    assert.strictEqual(d.getTime(), 1549183351)
    assert.strictEqual(addon.isDate(d), true)
    assert.strictEqual(addon.isDate(1549183351), false)
    assert.strictEqual(addon.isDate({}), false)
    assert.strictEqual(addon.getDateValue(d), 1549183351)
    assert.strictEqual(addon.getDateValue(new Date(NaN)), NaN)
    assert.strictEqual(addon.createDate(8.64e15 + 1).getTime(), NaN)
    assert.throws(() => addon.getDateValue({}), /A date was expected/)
}

// ArrayBuffer detach
{
    const ab = new ArrayBuffer(8)
    const ta = new Uint8Array(ab)
    assert.strictEqual(addon.isDetached(ab), false)
    addon.detach(ab)
    assert.strictEqual(addon.isDetached(ab), true)
    assert.strictEqual(ab.byteLength, 0)
    assert.strictEqual(ta.length, 0)
    addon.detach(ab) // no-op
    assert.strictEqual(addon.isDetached({}), false)
    assert.strictEqual(addon.isDetached(42), false)
    assert.throws(() => addon.detach(42), /An object was expected/)
    assert.throws(() => addon.detach({}), /An arraybuffer was expected/)
    assert.throws(() => addon.detach(new SharedArrayBuffer(8)),
                  /An arraybuffer was expected/)
}

// freeze and seal
{
    const frozen = addon.freeze({a: 1})
    assert(Object.isFrozen(frozen))
    const sealed = addon.seal({a: 1})
    assert(Object.isSealed(sealed))
    assert(!Object.isFrozen(sealed))
    assert.strictEqual(addon.freeze(42), 42)
    assert.throws(() => addon.freeze(null), /An object was expected/)
    assert.throws(() => addon.seal(undefined), /An object was expected/)
    const p = new Proxy({}, {
        preventExtensions() {
            throw new RangeError("no")
        },
    })
    assert.throws(() => addon.freeze(p), RangeError)
}

// Symbol.for
{
    assert.strictEqual(addon.symbolFor("foo", false), Symbol.for("foo"))
    assert.strictEqual(addon.symbolFor("foo", true), Symbol.for("foo"))
    assert.strictEqual(addon.symbolFor("", false), Symbol.for(""))
    assert.strictEqual(addon.symbolFor("123", false), Symbol.for("123"))
    assert.strictEqual(addon.symbolFor("a\0b", false), Symbol.for("a\0b"))
    assert.strictEqual(addon.symbolFor("a\0b", true), Symbol.for("a"))
    assert.strictEqual(addon.symbolFor("caf\xE9", false), Symbol.for("caf\xE9"))
}

// syntax errors
{
    const e = addon.createSyntaxError("ERR_X", "msg")
    assert(e instanceof SyntaxError)
    assert.strictEqual(e.message, "msg")
    assert.strictEqual(e.code, "ERR_X")
    assert.throws(() => addon.createSyntaxError("ERR_X", 42),
                  /A string was expected/)
    assert.throws(() => addon.throwSyntaxError(),
                  {type: SyntaxError, message: "boom", code: "ERR_BOOM"})
}

// external strings are copied and the finalizer runs immediately
assert.deepStrictEqual(addon.externalStrings(),
                       ["caf\xE9", true, 1, "caf\xE9", true, 1])

assert.deepStrictEqual(addon.propertyKeys(), ["caf\xE9", "caf\xE9", "caf\xE9"])

// napi_get_all_property_names
{
    const [PROTOTYPES, OWN] = [0, 1]
    const [ALL, WRITABLE, ENUMERABLE, CONFIGURABLE, NO_STRINGS, NO_SYMBOLS] =
        [0, 1, 2, 4, 8, 16]
    const [NUMBERS, STRINGS] = [0, 1]
    const names = addon.getAllPropertyNames
    const sym = Symbol("sym")
    const proto = {inherited: 1, shadowed: 1, 7: 1}
    const obj = Object.create(proto, {
        2: {value: 1, enumerable: true, writable: true, configurable: true},
        x: {value: 1, enumerable: true, writable: true, configurable: true},
        readonly: {value: 1, enumerable: true, configurable: true},
        hidden: {value: 1, writable: true, configurable: true},
        fixed: {value: 1, enumerable: true, writable: true},
        accessor: {get() {}, enumerable: true, configurable: true},
        shadowed: {value: 1, writable: true, configurable: true},
        [sym]: {value: 1, enumerable: true, writable: true, configurable: true},
    })
    const own = [2, "x", "readonly", "hidden", "fixed", "accessor", "shadowed"]
    assert.deepStrictEqual(names(obj, OWN, ALL, NUMBERS), [...own, sym])
    assert.deepStrictEqual(names(obj, OWN, ALL, STRINGS),
                           ["2", ...own.slice(1), sym])
    assert.deepStrictEqual(names(obj, OWN, NO_SYMBOLS, NUMBERS), own)
    assert.deepStrictEqual(names(obj, OWN, NO_STRINGS, NUMBERS), [sym])
    assert.deepStrictEqual(names(obj, OWN, NO_STRINGS|NO_SYMBOLS, NUMBERS), [])
    assert.deepStrictEqual(names(obj, OWN, ENUMERABLE|NO_SYMBOLS, NUMBERS),
                           [2, "x", "readonly", "fixed", "accessor"])
    assert.deepStrictEqual(names(obj, OWN, WRITABLE|NO_SYMBOLS, NUMBERS),
                           [2, "x", "hidden", "fixed", "accessor", "shadowed"])
    assert.deepStrictEqual(names(obj, OWN, CONFIGURABLE|NO_SYMBOLS, NUMBERS),
                           [2, "x", "readonly", "hidden", "accessor",
                            "shadowed"])
    assert.deepStrictEqual(names(obj, OWN, WRITABLE|ENUMERABLE|CONFIGURABLE,
                                 NUMBERS),
                           [2, "x", "accessor", sym])
    // a non-enumerable own property hides the inherited one
    assert.deepStrictEqual(names(obj, PROTOTYPES, ENUMERABLE|NO_SYMBOLS,
                                 STRINGS),
                           ["2", "x", "readonly", "fixed", "accessor", "7",
                            "inherited"])
    assert.deepStrictEqual(names([1, 2], OWN, ENUMERABLE, NUMBERS), [0, 1])
    assert.deepStrictEqual(names([1, 2], OWN, ALL, STRINGS),
                           ["0", "1", "length"])
    const proxy = new Proxy({a: 1, b: 2}, {})
    assert.deepStrictEqual(names(proxy, OWN, ENUMERABLE, NUMBERS), ["a", "b"])
    assert.throws(() => names(42, OWN, ALL, NUMBERS), /An object was expected/)
}

// BigInt words
{
    const M = 2n**64n
    const cases = [
        [0n, 0, []],
        [1n, 0, [1n]],
        [-1n, 1, [1n]],
        [2n**31n, 0, [2n**31n]],
        [-(2n**31n), 1, [2n**31n]],
        [2n**32n - 1n, 0, [2n**32n - 1n]],
        [2n**63n, 0, [2n**63n]],
        [-(2n**63n), 1, [2n**63n]],
        [M - 1n, 0, [M - 1n]],
        [-(M - 1n), 1, [M - 1n]],
        [M, 0, [0n, 1n]],
        [-M, 1, [0n, 1n]],
        [M**2n - 1n, 0, [M - 1n, M - 1n]],
        [-(M**2n - 1n), 1, [M - 1n, M - 1n]],
        [-(M**2n), 1, [0n, 0n, 1n]],
        [0x0123456789ABCDEF_FEDCBA9876543210_0F1E2D3C4B5A6978n, 0,
         [0x0F1E2D3C4B5A6978n, 0xFEDCBA9876543210n, 0x0123456789ABCDEFn]],
    ]
    for (const [value, sign, words] of cases) {
        assert.strictEqual(addon.bigintFromWords(sign, words), value)
        assert.deepStrictEqual(addon.bigintToWords(value, 8),
                               [words.length, sign, ...words])
        assert.deepStrictEqual(addon.bigintToWords(value, -1), [words.length])
        // a short buffer gets the low words and the full count
        assert.deepStrictEqual(addon.bigintToWords(value, 1),
                               [words.length, sign, ...words.slice(0, 1)])
    }
    // leading zero words and the sign of zero don't matter
    assert.strictEqual(addon.bigintFromWords(0, [5n, 0n, 0n]), 5n)
    assert.strictEqual(addon.bigintFromWords(1, [0n, 0n]), 0n)
    assert.strictEqual(addon.bigintFromWords(1, []), 0n)
    assert.throws(() => addon.bigintToWords(42, 8), /A bigint was expected/)
}

// finalizers don't run inside the garbage collector but from a job,
// with a handle scope open, and they can call into JS
{
    let calls = 0
    ;(function() {
        addon.onFinalize({}, () => {
            calls++
            gc()
            return Array.from({length: 100}, () => ({}))
        })
    })()
    gc()
    assert.strictEqual(calls, 0)
    await null
    assert.strictEqual(calls, 1)
}

// external ArrayBuffers
{
    const before = addon.finalizerCalls()
    ;(function() {
        const ab = addon.externalBuffer()
        assert.strictEqual(ab.byteLength, 16)
    })()
    gc()
    await null
    assert.strictEqual(addon.finalizerCalls(), before + 1)
    // transfer() moves the memory to the new buffer
    let ab = addon.externalBuffer().transfer()
    await null
    assert.strictEqual(addon.finalizerCalls(), before + 1)
    ab = null
    gc()
    await null
    assert.strictEqual(addon.finalizerCalls(), before + 2)
    addon.detach(addon.externalBuffer())
    await null
    assert.strictEqual(addon.finalizerCalls(), before + 3)
}

{
    const before = addon.finalizerCalls()
    let ab = addon.emptyExternalBuffer()
    assert.strictEqual(ab.byteLength, 0)
    assert.strictEqual(addon.isDetached(ab), false)
    addon.detach(ab)
    assert.strictEqual(addon.isDetached(ab), true)
    await null
    assert.strictEqual(addon.finalizerCalls(), before + 1)
    ab = addon.emptyExternalBuffer().transfer()
    assert.strictEqual(ab.byteLength, 0)
    await null
    assert.strictEqual(addon.finalizerCalls(), before + 2)
    ab = addon.emptyExternalBuffer().transfer(16)
    assert.strictEqual(ab.byteLength, 16)
    assert.strictEqual(new Uint8Array(ab)[0], 0)
    gc()
    await null
    assert.strictEqual(addon.finalizerCalls(), before + 2)
    ab = null
    addon.emptyExternalBuffer()
    gc()
    await null
    assert.strictEqual(addon.finalizerCalls(), before + 4)
}

// napi_get_dataview_info() on buffers that shrink or go away
{
    const rab = new ArrayBuffer(16, {maxByteLength: 32})
    const fixed = new DataView(rab, 4, 8)
    const tracking = new DataView(rab, 4)
    assert.deepStrictEqual(addon.dataviewInfo(fixed), [8, 4])
    assert.deepStrictEqual(addon.dataviewInfo(tracking), [12, 4])
    rab.resize(32)
    assert.deepStrictEqual(addon.dataviewInfo(fixed), [8, 4])
    assert.deepStrictEqual(addon.dataviewInfo(tracking), [28, 4])
    rab.resize(8)
    assert.throws(() => addon.dataviewInfo(fixed), TypeError)
    assert.deepStrictEqual(addon.dataviewInfo(tracking), [4, 4])
    rab.resize(2)
    assert.throws(() => addon.dataviewInfo(tracking), TypeError)
    const ab = new ArrayBuffer(16)
    const dv = new DataView(ab)
    addon.detach(ab)
    assert.throws(() => addon.dataviewInfo(dv), TypeError)
}

// objects that are still alive when the context is freed: their finalizers
// run then, with a working env. The addon aborts if one doesn't run
{
    globalThis.wrapped = {}
    addon.wrap(globalThis.wrapped, 1)
    globalThis.buffer = addon.externalBuffer()
    globalThis.emptyBuffer = addon.emptyExternalBuffer()
    globalThis.alive = {}
    addon.onFinalize(globalThis.alive, () => {
        // finalized before |alive| and no longer wrapped
        let ok = false
        try {
            addon.unwrap(globalThis.wrapped)
        } catch {
            ok = true
        }
        if (!ok)
            addon.abort()
    })
}
