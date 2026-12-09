import {assert, assertThrows} from "./assert.js"

const N = 64
const names = Array.from({length: N}, (_, i) => `g${i}`)
const geval = eval

// global code with more names than the lookup index threshold
geval(names.map((n, i) => `var ${n} = ${i};`).join("\n") +
      "\nfunction gf() { return g63; }\nlet gl = 1;")
assert(globalThis.g63, 63)
assert(gf(), 63)
assertThrows(SyntaxError, () => geval(names.map(n => `var ${n};`).join("\n") +
                                     "\nlet g5;"))
assertThrows(SyntaxError, () => geval(names.map(n => `let ${n};`).join("\n") +
                                     "\nvar g60;"))

// direct eval in a function with many locals
const locals = names.map((n, i) => `let ${n} = ${i};`).join("\n")
const fn = body => Function(locals + "\n" + body)
assert(fn("return eval('g40 + g63');")(), 103)
assert(fn("return eval('(function() { return g62; })()');")(), 62)
assert(fn("eval('var vx = g1'); return vx;")(), 1)
assertThrows(SyntaxError, fn("eval('var g7;');"))
assert(fn("with ({g10: 42}) { return eval('g10'); }")(), 42)
assert(Function(names.map((n, i) => `var ${n} = ${i};`).join("\n") +
                "\neval('var g3 = 33'); return g3;")(), 33)
