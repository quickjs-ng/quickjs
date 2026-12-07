import {assert} from "./assert.js"

// `import()` in eval and Function code resolves against the script or module
// that created the code (ECMA-262 PerformEval, CreateDynamicFunction), and
// not against the file name of the eval code. The specifier goes through the
// parent directory so that it contains a slash: run-test262 resolves names
// without a slash against the test file, which would hide the difference.

const specifier = "../tests/fixture_eval_import.js"

async function check(label, promise) {
    const m = await promise
    assert(m.value, 42, label)
}

await check("import()", import(specifier))
await check("direct eval", eval("import(specifier)"))
await check("indirect eval", (0, eval)(`import("${specifier}")`))
await check("Function", new Function("s", "return import(s)")(specifier))
await check("AsyncFunction",
            (async function(){}).constructor("s", "return import(s)")(specifier))
await check("nested eval", eval("eval('import(specifier)')"))
await check("function created by eval", eval("(s) => import(s)")(specifier))
await check("Function created by Function",
            new Function("s", "return new Function('s', 'return import(s)')(s)")(specifier))
