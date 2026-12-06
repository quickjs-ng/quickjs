import { assert, assertThrows } from "./assert.js";


function bigint_pow(a, n)
{
    var r, i;
    r = 1n;
    for(i = 0n; i < n; i++)
        r *= a;
    return r;
}

/* a must be < b */
function test_less(a, b)
{
    assert(a < b);
    assert(!(b < a));
    assert(a <= b);
    assert(!(b <= a));
    assert(b > a);
    assert(!(a > b));
    assert(b >= a);
    assert(!(a >= b));
    assert(a != b);
    assert(!(a == b));
}

/* a must be numerically equal to b */
function test_eq(a, b)
{
    assert(a == b);
    assert(b == a);
    assert(!(a != b));
    assert(!(b != a));
    assert(a <= b);
    assert(b <= a);
    assert(!(a < b));
    assert(a >= b);
    assert(b >= a);
    assert(!(a > b));
}

function test_bigint1()
{
    var a, r;

    test_less(2n, 3n);
    test_eq(3n, 3n);

    test_less(2, 3n);
    test_eq(3, 3n);

    test_less(2.1, 3n);
    test_eq(Math.sqrt(4), 2n);

    // different binary exponents
    test_less(7.25, 14n);
    test_less(7n, 15.5);
    test_less(-14n, -7.25);
    test_less(-15.5, -7n);
    test_less(-1n, -0.5);
    test_less(-(1n << 64n), -1.5);

    a = bigint_pow(3n, 100n);
    assert((a - 1n) != a);
    assert(a, 515377520732011331036461129765621272702107522001n);
    assert(a, 0x5a4653ca673768565b41f775d6947d55cf3813d1n);

    r = 1n << 31n;
    assert(r, 2147483648n, "1 << 31n === 2147483648n");

    r = 1n << 32n;
    assert(r, 4294967296n, "1 << 32n === 4294967296n");

    assert(String(-9223372036854775808n), "-9223372036854775808");
}

function test_bigint2()
{
    assert(BigInt(""), 0n);
    assert(BigInt("  123"), 123n);
    assert(BigInt("  123   "), 123n);
    assertThrows(SyntaxError, () => { BigInt("+") } );
    assertThrows(SyntaxError, () => { BigInt("-") } );
    assertThrows(SyntaxError, () => { BigInt("\x00a") } );
    assertThrows(SyntaxError, () => { BigInt("  123  r") } );
}

function test_bigint_map()
{
    var m = new Map();
    assert(m.size, 0);

    for (let i = 0n; i < 1337n; i++) {
        const r = m.set(i, i.toString());
        assert(r, m);
    }
    assert(m.size, 1337);

    for (let i = 0n; i < 1337n; i++) {
        const r = m.get(i);
        assert(r, i.toString());
    }
    assert(m.get(1337n), undefined);
    assert(m.size, 1337);

    for (let i = 0n; i < 1337n; i++)
        assert(m.delete(i));
    assert(!m.delete(1337n));
    assert(m.size, 0);
}

function test_bigint_asintn()
{
    /* BigInt.asIntN */
    assert(BigInt.asIntN(0, -1n), 0n);
    assert(BigInt.asIntN(1, -1n), -1n);
    assert(BigInt.asIntN(8, 128n), -128n);
    assert(BigInt.asIntN(8, 127n), 127n);
    assert(BigInt.asIntN(64, -1n), -1n);
    assert(BigInt.asIntN(64, 0x8000000000000000n), -0x8000000000000000n);
    assert(BigInt.asIntN(128, -1n), -1n);

    /* BigInt.asUintN: wrapping a negative value when the requested width is a
       multiple of the internal limb size used to return the value unchanged. */
    assert(BigInt.asUintN(0, -1n), 0n);
    assert(BigInt.asUintN(1, -1n), 1n);
    assert(BigInt.asUintN(8, -1n), 0xffn);
    assert(BigInt.asUintN(64, -1n), 0xffffffffffffffffn);
    assert(BigInt.asUintN(64, -2n), 0xfffffffffffffffen);
    assert(BigInt.asUintN(64, 0x8000000000000000n), 0x8000000000000000n);
    assert(BigInt.asUintN(128, -1n), (1n << 128n) - 1n);
    assert(BigInt.asUintN(192, -1n), (1n << 192n) - 1n);
    assert(BigInt.asUintN(64, -(1n << 64n)), 0n);
    assert(BigInt.asUintN(64, 1n << 64n), 0n);

    /* non-negative values are returned unchanged */
    assert(BigInt.asUintN(64, 123n), 123n);
    assert(BigInt.asIntN(64, 123n), 123n);
}

test_bigint1();
test_bigint2();
test_bigint_map();
test_bigint_asintn();
