import { assert, assertArrayEquals, assertThrows } from "./assert.js";

for (const check of [Object.isFrozen, Object.isSealed]) {
    const log = [];
    const target = { x: 1 };
    const proxy = new Proxy(target, {
        isExtensible(t) {
            log.push("isExtensible");
            return Reflect.isExtensible(t);
        },
        ownKeys(t) {
            log.push("ownKeys");
            return Reflect.ownKeys(t);
        },
        getOwnPropertyDescriptor(t, key) {
            log.push(key);
            return Reflect.getOwnPropertyDescriptor(t, key);
        },
    });

    assert(check(proxy), false);
    assertArrayEquals(log, ["isExtensible"]);

    log.length = 0;
    Object.freeze(target);
    assert(check(proxy), true);
    assertArrayEquals(log, ["isExtensible", "ownKeys", "x"]);

    assertThrows(RangeError, () => check(new Proxy({ x: 1 }, {
        isExtensible() { throw new RangeError(); },
    })));
}
