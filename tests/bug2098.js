import {assert} from "./assert.js"

// rope strings and flat strings must compare equal, strict and loose
const N = 13337
let a = ""
let b = "x".repeat(N)
for (let i = 0; i < N; i++) a += "x"
assert(a === b)
assert(a == b)
