import { assert } from "./assert.js";

for (const Ctor of [Int8Array, Uint8Array, Uint8ClampedArray]) {
    const storage = new Ctor(514).fill(42);
    const view = storage.subarray(1, -1);
    const min = Ctor === Int8Array ? -128 : 0;

    // Two copies of each value in descending order.
    for (let i = 0; i < view.length; i++)
        view[i] = min + 255 - (i >> 1);

    const copy = view.toSorted();
    assert(copy.constructor === Ctor);
    assert(copy.buffer !== view.buffer);
    for (let i = 0; i < view.length; i++) {
        assert(copy[i], min + (i >> 1));
        assert(view[i], min + 255 - (i >> 1));
    }

    assert(view.sort(undefined) === view);
    assert(view, copy);
    assert(storage[0], 42);
    assert(storage[513], 42);

    view.sort((a, b) => b - a);
    for (let i = 0; i < view.length; i++)
        assert(view[i], min + 255 - (i >> 1));
}

// Sparse signed values on either side of the counting sort cutoff.
for (const len of [255, 256, 257]) {
    const a = new Int8Array(len);
    a[0] = 127;
    a[len - 2] = -1;
    a[len - 1] = -128;
    a.sort();
    assert(a[0], -128);
    assert(a[1], -1);
    for (let i = 2; i < len - 1; i++)
        assert(a[i], 0);
    assert(a[len - 1], 127);
}

// A single value can occur more than 65535 times.
{
    const a = new Uint8Array(65537);
    a[0] = 1;
    a.sort();
    assert(a[0], 0);
    assert(a[65536], 1);
}
