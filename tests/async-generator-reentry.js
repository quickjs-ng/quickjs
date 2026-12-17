import {assert} from "./assert.js"

// When an async generator yields, the promise of the pending request is
// resolved with a result object. That looks up "then" on the object, which
// can run a getter. The generator was already marked as suspended at that
// point: a call from the getter resumed it, and when that left it waiting in
// an await, the interrupted caller resumed it once more straight away.

let reenter
Object.defineProperty(Object.prototype, "then", {
    configurable: true,
    get() {
        const f = reenter
        reenter = undefined
        if (f)
            f()
        return undefined
    },
})

async function settle() {
    for (let i = 0; i < 10; i++)
        await null
}

// next(): the await waits for its promise
{
    const log = []
    let resolve
    const pending = new Promise((r) => { resolve = r })
    async function* gen() {
        log.push("yield:" + (yield 1))
        log.push("await:" + (await pending))
    }
    const it = gen()
    let second
    reenter = () => { second = it.next("a") }
    const first = it.next()
    await settle()
    assert(log.join(), "yield:a")
    resolve("b")
    await settle()
    assert(log.join(), "yield:a,await:b")
    assert((await first).value, 1)
    assert((await second).done, true)
}

// throw(): the exception is delivered once
{
    const log = []
    async function* gen() {
        try {
            yield 1
        } catch (e) {
            log.push("catch:" + e)
        }
        try {
            await new Promise(() => {})
            log.push("resumed")
        } catch (e) {
            log.push("catch:" + typeof e)
        }
    }
    const it = gen()
    reenter = () => { it.throw("a") }
    it.next()
    await settle()
    assert(log.join(), "catch:a")
}

// return(): the finally block stops at its await
{
    const log = []
    async function* gen() {
        try {
            yield 1
        } finally {
            log.push("finally")
            await new Promise(() => {})
            log.push("resumed")
        }
    }
    const it = gen()
    reenter = () => { it.return(2) }
    it.next()
    await settle()
    assert(log.join(), "finally")
}

// yield*: the result of the inner iterator is awaited
{
    const result = Promise.resolve({ value: 1, done: false })
    const inner = {
        [Symbol.asyncIterator]() { return this },
        next() { return result },
    }
    async function* gen() {
        yield* inner
    }
    const it = gen()
    let second
    reenter = () => { second = it.next() }
    const first = it.next()
    await settle()
    assert((await first).value, 1)
    assert((await second).value, 1)
}

delete Object.prototype.then
