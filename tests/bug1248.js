import {assert} from "./assert.js"

// Stack traces include the async functions that are suspended in an await
// on the promise of the function that threw.

async function caught(promise) {
    try {
        await promise
    } catch (e) {
        return e
    }
    throw Error("expected rejection")
}

function frames(stack) {
    return stack.split("\n").filter(Boolean).map(s => s.trim())
}

// the example from the issue
async function f() {
    await g()
}

async function g() {
    await 42
    throw Error("boom")
}

{
    const e = await caught(f())
    const s = frames(e.stack)
    assert(s[0].startsWith("at g ("))
    assert(s[1].startsWith("at async f ("))
    assert(s[1].endsWith("bug1248.js:21:11)")) // the await in f
    assert(s[2].startsWith("at async caught ("))
}

// resumed by something other than a promise that is already resolved,
// and with an unrelated async function running in between
{
    let resolve1, resolve2
    async function sleep1() { await new Promise(r => resolve1 = r) }
    async function sleep2() { await new Promise(r => resolve2 = r) }
    async function a() { await b() }
    async function b() { await sleep1(); throw Error("poof") }
    async function c() { await sleep2(); return Error("c") }
    const pa = caught(a())
    const pc = c()
    resolve2()
    resolve1()
    const s = frames((await pa).stack)
    assert(s[0].startsWith("at b ("))
    assert(s[1].startsWith("at async a ("))
    assert(s[2].startsWith("at async caught ("))
    assert(!s.some(s => s.includes(" c ")))
    const t = frames((await pc).stack)
    assert(t[0].startsWith("at c ("))
    assert(!t.some(s => s.includes(" a ") || s.includes(" b ")))
}

// the async callers of a function that was called synchronously
{
    function sync() { return Error("sync") }
    async function inner() { await null; return sync() }
    async function outer() { return await inner() }
    const s = frames((await outer()).stack)
    assert(s[0].startsWith("at sync ("))
    assert(s[1].startsWith("at inner ("))
    assert(s[2].startsWith("at async outer ("))
}

// an async function that throws before its first await has no async callers
// yet; its caller is still on the synchronous stack
{
    async function early() { throw Error("early") }
    async function caller() { await early() }
    const s = frames((await caught(caller())).stack)
    assert(s[0].startsWith("at early ("))
    assert(s[1].startsWith("at caller ("))
    assert(!s.some(s => s.startsWith("at async caller ")))
}

// a promise with more than one waiting party has no single async caller
{
    let resolve
    async function leaf() { await new Promise(r => resolve = r); throw Error("x") }
    const p = leaf()
    async function waiter() { await p }
    const both = Promise.all([caught(waiter()), caught(waiter())])
    resolve()
    const [e1, e2] = await both
    assert(e1 === e2)
    const s = frames(e1.stack)
    assert(s[0].startsWith("at leaf ("))
    assert(!s.some(s => s.startsWith("at async ")))
}

// Error.stackTraceLimit counts the async frames
{
    async function r(n) {
        await null
        if (n > 0)
            return await r(n - 1)
        throw Error("deep")
    }
    for (const limit of [0, 1, 2, 5, 10]) {
        Error.stackTraceLimit = limit
        const e = await caught(r(20))
        assert(frames(e.stack).length, limit)
    }
    Error.stackTraceLimit = 10
}

// Error.prepareStackTrace sees the async frames as call sites
{
    let callsites
    Error.prepareStackTrace = (_, cs) => callsites = cs
    await caught(f())
    Error.prepareStackTrace = undefined
    assert(callsites[0].getFunctionName(), "g")
    assert(callsites[1].getFunctionName(), "f")
    assert(callsites[1].getLineNumber(), 21)
    assert(callsites[1].getColumnNumber(), 11)
    assert(callsites[2].getFunctionName(), "caught")
}

// Error.captureStackTrace() includes them too
{
    async function capture() {
        await null
        const o = {}
        Error.captureStackTrace(o)
        return o
    }
    async function wrapper() { return await capture() }
    const s = frames((await wrapper()).stack)
    assert(s[0].startsWith("at capture ("))
    assert(s[1].startsWith("at async wrapper ("))
}
