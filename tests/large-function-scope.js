import {assert, assertThrows} from "./assert.js"

// more scoped names in one function than the scope chain index threshold
const N = 100
const lets = Array.from({length: N}, (_, i) => `let s${i} = ${i};`).join("\n")
const fn = body => Function(lets + "\n" + body) // sloppy mode

// references from nested functions resolve through the parent's chain
assert(fn("return (function() { return s0 + s99; })();")(), 99)
assert(fn("return (() => () => s50)()();")(), 50)
assert(fn("{ let s3 = 'inner'; return (() => s3)(); }")(), "inner")
assert(fn("try { throw 7; } catch (s4) { return (() => s4)(); }")(), 7)
assert(fn("return (() => typeof s100)();")(), "undefined")
assert(fn("return (() => { s5 = 55; return s5; })();")(), 55)

// const assignment through the index
assertThrows(TypeError, fn("const c0 = 1; (() => { c0 = 2; })();"))
assertThrows(TypeError, fn("const c0 = 1; c0 = 2;"))

// a with statement on a long chain
assert(fn("with ({s7: 'w'}) { return (() => s7)(); }")(), "w")
assert(fn("with ({}) { return (() => s8)(); }")(), 8)
assert(fn("var o = {s9: 1}; with (o) { s9 = 2; } return o.s9 + s9;")(), 11)
assert(fn("var o = {}; with (o) { s9 = 2; } return s9;")(), 2)
assert(fn("var o = {f() { return 'm'; }}; with (o) { return f(); }")(), "m")

// redeclarations are still found
assertThrows(SyntaxError, () => fn("let s42;"))
assertThrows(SyntaxError, () => fn("{ var s42; }"))
assert(fn("{ let s42 = 'b'; return s42; }")(), "b")
