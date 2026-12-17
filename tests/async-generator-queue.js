import {assert} from "./assert.js"

// Requests made while an async generator is busy are queued. Once the
// generator had completed, only the first queued request was answered; the
// promises of the others never settled.

async function settle() {
    for (let i = 0; i < 30; i++)
        await null
}

async function* empty() {
    await null
}

async function* thrower() {
    await null
    throw "error"
}

// calls is a list of [method, argument]; returns how each promise settled
async function run(gen, calls) {
    const it = gen()
    const log = []
    for (const [method, arg] of calls) {
        it[method](arg).then(
            (r) => log.push(`${method}:${r.value}:${r.done}`),
            (e) => log.push(`${method}:throws:${e}`))
    }
    await settle()
    return log.join(" ")
}

assert(await run(empty, [["next"], ["next"], ["next"], ["next"]]),
       "next:undefined:true next:undefined:true " +
       "next:undefined:true next:undefined:true")

assert(await run(empty, [["next"], ["return", 1], ["return", 2], ["return", 3]]),
       "next:undefined:true return:1:true return:2:true return:3:true")

assert(await run(empty, [["next"], ["throw", 1], ["throw", 2], ["throw", 3]]),
       "next:undefined:true throw:throws:1 throw:throws:2 throw:throws:3")

assert(await run(empty, [["next"], ["return", 1], ["next"], ["throw", 2],
                         ["return", 3], ["next"]]),
       "next:undefined:true return:1:true next:undefined:true " +
       "throw:throws:2 return:3:true next:undefined:true")

// the generator completes by throwing
assert(await run(thrower, [["next"], ["next"], ["return", 1], ["next"]]),
       "next:throws:error next:undefined:true return:1:true " +
       "next:undefined:true")

// the generator is completed by the first request, before it has started
assert(await run(empty, [["return", 1], ["next"], ["next"]]),
       "return:1:true next:undefined:true next:undefined:true")

assert(await run(empty, [["throw", 1], ["next"], ["return", 2], ["next"]]),
       "throw:throws:1 next:undefined:true return:2:true next:undefined:true")

// the value passed to return() is a promise that rejects
assert(await run(empty, [["next"], ["return", Promise.reject(1)], ["next"],
                         ["next"]]),
       "next:undefined:true return:throws:1 next:undefined:true " +
       "next:undefined:true")

// a request made while the queue is being served is served as well
{
    const it = empty()
    const log = []
    let pending = 3
    Object.defineProperty(Object.prototype, "then", {
        configurable: true,
        get() {
            if (pending > 0) {
                const n = pending--
                it.next().then(() => log.push(n))
            }
            return undefined
        },
    })
    it.next().then(() => log.push(0))
    await settle()
    delete Object.prototype.then
    assert(pending, 0)
    assert(log.sort().join(), "0,1,2,3")
}
