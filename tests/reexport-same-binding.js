import { assert } from "./assert.js";
import { value, ns } from "./reexport-same-binding.js";

export * from "./fixture_star_direct.js";
export * from "./fixture_star_local.js";

assert(value, 42);
assert(ns.value, value);
