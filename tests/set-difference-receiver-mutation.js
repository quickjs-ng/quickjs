import { assert } from "./assert.js";

// Set.prototype.difference iterates over a copy of the receiver, so entries
// added or deleted by other.has() must not be observed.
{
    const s = new Set([1, 2]);
    const log = [];
    const other = {
        size: 2,
        has(v) {
            log.push(v);
            if (log.length === 1)
                s.add(3);
            return false;
        },
        keys() { throw new Error("keys"); },
    };
    const r = s.difference(other);
    assert(log.join(), "1,2");
    assert([...r].join(), "1,2");
}

{
    const s = new Set([1, 2]);
    const log = [];
    const other = {
        size: 2,
        has(v) {
            log.push(v);
            if (log.length === 1)
                s.delete(2);
            return false;
        },
        keys() { throw new Error("keys"); },
    };
    const r = s.difference(other);
    assert(log.join(), "1,2");
    assert([...r].join(), "1,2");
}

// elements for which has() returns true are removed, order is preserved
{
    const s = new Set([1, 2, 3]);
    const r = s.difference({ size: 3, has: (v) => v === 2, keys() {} });
    assert([...r].join(), "1,3");
}
