import { assert, assertThrows } from "./assert.js";

// TypedArray [[DefineOwnProperty]] propagates an abrupt completion from the
// value conversion when the index is valid, and only returns false for an
// invalid index.

const thrower = { valueOf() { throw new RangeError("x"); } };

for (const TA of [Int8Array, Uint8Array, Uint8ClampedArray, Int16Array,
                  Uint32Array, Float32Array, Float64Array]) {
    const ta = new TA(1);
    assertThrows(RangeError, () => Reflect.defineProperty(ta, 0, { value: thrower }));
    assertThrows(RangeError, () => Object.defineProperty(ta, 0, { value: thrower }));
    // invalid index: returns false, does not throw
    assert(Reflect.defineProperty(ta, 1, { value: thrower }), false);
    assert(Reflect.defineProperty(ta, -1, { value: thrower }), false);
}

const big = new BigInt64Array(1);
assertThrows(TypeError, () => Reflect.defineProperty(big, 0, { value: 1 }));
assert(Reflect.defineProperty(big, 1, { value: 1 }), false);
assert(Reflect.defineProperty(big, 0, { value: 1n }), true);

// an index that was valid when [[DefineOwnProperty]] checked it still
// propagates the error if the conversion detaches the buffer first
const ta2 = new Uint8Array(1);
assertThrows(RangeError, () => Reflect.defineProperty(ta2, 0,
    { value: { valueOf() { ta2.buffer.transfer(); throw new RangeError("x"); } } }));
