// Runs WebAssembly spec tests (.wast files) through the JS API. Covers
// the text format of Wasm 2.0 minus SIMD. Loaded as a global script by
// run-test262, which then calls runWast(source).
;(function() {

class WastError extends Error {
    constructor(line, message) {
        super(`line ${line}: ${message}`)
    }
}

// the command can't be run through the JS API and is skipped
class Unsupported extends WastError {}

const ATOM = /[^ \t\r\n()";]+/y
const STRING = /"(?:[^"\\\n]|\\.)*"/y

function tokenize(src) {
    const tokens = []
    let line = 1, i = 0
    const n = src.length
    while (i < n) {
        const c = src.charCodeAt(i)
        if (c === 0x0A) {
            line++
            i++
        } else if (c === 0x20 || c === 0x09 || c === 0x0D) {
            i++
        } else if (c === 0x3B && src.charCodeAt(i+1) === 0x3B) {
            while (i < n && src.charCodeAt(i) !== 0x0A && src.charCodeAt(i) !== 0x0D)
                i++
        } else if (c === 0x28 && src.charCodeAt(i+1) === 0x3B) {
            let depth = 0
            do {
                if (i >= n)
                    throw new WastError(line, "unterminated block comment")
                if (src.startsWith("(;", i)) {
                    depth++
                    i += 2
                } else if (src.startsWith(";)", i)) {
                    depth--
                    i += 2
                } else {
                    if (src.charCodeAt(i) === 0x0A)
                        line++
                    i++
                }
            } while (depth > 0)
        } else if (c === 0x28 || c === 0x29) {
            tokens.push({kind: c === 0x28 ? "(" : ")", line})
            i++
        } else {
            const re = c === 0x22 ? STRING : ATOM
            re.lastIndex = i
            const m = re.exec(src)
            if (!m)
                throw new WastError(line, c === 0x22 ? "bad string" : "unexpected character")
            if (c === 0x22) {
                tokens.push({kind: "string", text: m[0].slice(1, -1), line})
            } else {
                tokens.push({kind: "atom", text: m[0], line})
            }
            i += m[0].length
        }
    }
    return tokens
}

// Lists are arrays with a line property, atoms and strings are tokens.
function sexprs(tokens) {
    const stack = [[]]
    for (const t of tokens) {
        if (t.kind === "(") {
            const list = []
            list.line = t.line
            stack.push(list)
        } else if (t.kind === ")") {
            if (stack.length < 2)
                throw new WastError(t.line, "unbalanced parenthesis")
            const list = stack.pop()
            stack.at(-1).push(list)
        } else {
            stack.at(-1).push(t)
        }
    }
    if (stack.length !== 1)
        throw new WastError(stack.at(-1).line, "unbalanced parenthesis")
    return stack[0]
}

function isList(x, head) {
    return Array.isArray(x) && (head === undefined || isAtom(x[0], head))
}

function isAtom(x, text) {
    return x?.kind === "atom" && (text === undefined || x.text === text)
}

function isString(x) {
    return x?.kind === "string"
}

function isId(x) {
    return isAtom(x) && x.text[0] === "$"
}

function lineOf(x) {
    return x?.line ?? 0
}

function utf8(cp, out) {
    if (cp < 0x80) {
        out.push(cp)
    } else if (cp < 0x800) {
        out.push(0xC0 | cp >> 6, 0x80 | cp & 0x3F)
    } else if (cp < 0x10000) {
        out.push(0xE0 | cp >> 12, 0x80 | cp >> 6 & 0x3F, 0x80 | cp & 0x3F)
    } else {
        out.push(0xF0 | cp >> 18, 0x80 | cp >> 12 & 0x3F,
                 0x80 | cp >> 6 & 0x3F, 0x80 | cp & 0x3F)
    }
}

function stringBytes(tok) {
    const s = tok.text, out = []
    for (let i = 0; i < s.length;) {
        const cp = s.codePointAt(i)
        i += cp > 0xFFFF ? 2 : 1
        if (cp !== 0x5C) {
            utf8(cp, out)
            continue
        }
        const c = s[i++]
        switch (c) {
        case "t": out.push(9); break
        case "n": out.push(10); break
        case "r": out.push(13); break
        case '"': case "'": case "\\": out.push(c.charCodeAt(0)); break
        case "u": {
            const m = /^\{([0-9a-fA-F](?:_?[0-9a-fA-F])*)\}/.exec(s.slice(i))
            if (!m)
                throw new WastError(tok.line, "bad unicode escape")
            utf8(parseInt(m[1].replaceAll("_", ""), 16), out)
            i += m[0].length
            break
        }
        default: {
            const h = c + s[i++]
            if (!/^[0-9a-fA-F]{2}$/.test(h))
                throw new WastError(tok.line, "bad string escape")
            out.push(parseInt(h, 16))
        }
        }
    }
    return out
}

function decodeUtf8(bytes) {
    let s = ""
    for (let i = 0; i < bytes.length;) {
        let b = bytes[i++], cp, k
        if (b < 0x80) { cp = b; k = 0 }
        else if (b >= 0xF0) { cp = b & 7; k = 3 }
        else if (b >= 0xE0) { cp = b & 15; k = 2 }
        else { cp = b & 31; k = 1 }
        while (k-- > 0)
            cp = cp << 6 | bytes[i++] & 0x3F
        s += String.fromCodePoint(cp)
    }
    return s
}

function nameOf(tok) {
    if (!isString(tok))
        throw new WastError(lineOf(tok), "expected string")
    return decodeUtf8(stringBytes(tok))
}

const DEC = /^[0-9](?:_?[0-9])*$/
const HEX = /^0x[0-9a-fA-F](?:_?[0-9a-fA-F])*$/

// Returns the value as an unsigned BigInt of |bits| bits. Signed
// literals are stored in two's complement.
function parseInteger(tok, bits, signed = true) {
    let s = tok.text, neg = false
    if (s[0] === "+" || s[0] === "-") {
        if (!signed)
            throw new WastError(tok.line, `bad unsigned integer ${s}`)
        neg = s[0] === "-"
        s = s.slice(1)
    }
    if (!DEC.test(s) && !HEX.test(s))
        throw new WastError(tok.line, `bad integer ${tok.text}`)
    let v = BigInt(s.replaceAll("_", ""))
    const max = 1n << BigInt(bits)
    if (neg ? v > max >> 1n : v >= max)
        throw new WastError(tok.line, `integer out of range ${tok.text}`)
    if (neg)
        v = (max - v) % max
    return v
}

function parseU32(tok) {
    if (!isAtom(tok))
        throw new WastError(lineOf(tok), "expected integer")
    return Number(parseInteger(tok, 32, false))
}

function bitLength(x) {
    return x.toString(2).length
}

// Rounds the exact value |num| / |den| to nearest, ties to even, and
// returns the exponent and significand bits. Done in integer arithmetic
// because going through a double first rounds twice.
function roundFloat(num, den, mbits, ebits, line) {
    if (num === 0n)
        return 0n
    const bias = (1 << ebits - 1) - 1
    const emin = 1 - bias
    // find e with 2^e <= num/den < 2^(e+1)
    let e = bitLength(num) - bitLength(den)
    if (e >= 0 ? num < den << BigInt(e) : num << BigInt(-e) < den)
        e--
    let E = Math.max(e, emin)
    // scale so the quotient has the significand plus one guard bit
    const shift = mbits - E + 1
    let n = num, d = den
    if (shift >= 0) {
        n <<= BigInt(shift)
    } else {
        d <<= BigInt(-shift)
    }
    let q = n / d
    const sticky = n % d !== 0n
    const guard = q & 1n
    q >>= 1n
    if (guard && (sticky || q & 1n))
        q++
    const one = 1n << BigInt(mbits)
    if (q >= one << 1n) {
        q >>= 1n
        E++
    }
    const biased = q < one ? 0 : E + bias
    if (biased >= 2 * bias + 1)
        throw new WastError(line, "constant out of range")
    return BigInt(biased) << BigInt(mbits) | q & one - 1n
}

const EXP_LIMIT = 20000

function parseFloatBits(tok, bits) {
    const mbits = bits === 32 ? 23 : 52
    const ebits = bits === 32 ? 8 : 11
    const expAll = (1n << BigInt(ebits)) - 1n << BigInt(mbits)
    let s = tok.text, sign = 0n
    if (s[0] === "+" || s[0] === "-") {
        if (s[0] === "-")
            sign = 1n << BigInt(bits - 1)
        s = s.slice(1)
    }
    const bad = () => new WastError(tok.line, `bad float ${tok.text}`)
    let m
    if (s === "inf")
        return sign | expAll
    if (s === "nan")
        return sign | expAll | 1n << BigInt(mbits - 1)
    if (s.startsWith("nan:")) {
        const p = s.slice(4)
        if (!HEX.test(p))
            throw bad()
        const payload = BigInt(p.replaceAll("_", ""))
        if (payload === 0n || payload >= 1n << BigInt(mbits))
            throw bad()
        return sign | expAll | payload
    }
    const exponent = x => {
        if (x === undefined)
            return 0
        if (!/^[+-]?[0-9](?:_?[0-9])*$/.test(x))
            throw bad()
        const v = Number(x.replaceAll("_", ""))
        return Math.max(-EXP_LIMIT, Math.min(EXP_LIMIT, v))
    }
    const digits = (x, hex) => {
        if (x === undefined || x === "")
            return ""
        if (!(hex ? /^[0-9a-fA-F](?:_?[0-9a-fA-F])*$/ : /^[0-9](?:_?[0-9])*$/).test(x))
            throw bad()
        return x.replaceAll("_", "")
    }
    let num, den = 1n
    if ((m = /^0x([^.pP]+)(?:\.([^pP]*))?(?:[pP](.*))?$/.exec(s))) {
        const ip = digits(m[1], true), fp = digits(m[2], true)
        const e = exponent(m[3]) - 4 * fp.length
        num = BigInt("0x" + ip + fp)
        if (e >= 0) {
            num <<= BigInt(e)
        } else {
            den <<= BigInt(-e)
        }
    } else if ((m = /^([^.eE]+)(?:\.([^eE]*))?(?:[eE](.*))?$/.exec(s))) {
        const ip = digits(m[1], false), fp = digits(m[2], false)
        if (ip === "")
            throw bad()
        const e = exponent(m[3]) - fp.length
        num = BigInt(ip + fp)
        if (e >= 0) {
            num *= 10n ** BigInt(e)
        } else {
            den = 10n ** BigInt(-e)
        }
    } else {
        throw bad()
    }
    return sign | roundFloat(num, den, mbits, ebits, tok.line)
}

function u32leb(out, v) {
    do {
        let b = v & 0x7F
        v >>>= 7
        if (v)
            b |= 0x80
        out.push(b)
    } while (v)
}

function sleb(out, v) {
    v = BigInt(v)
    for (;;) {
        const b = Number(v & 0x7Fn)
        v >>= 7n
        if ((v === 0n && !(b & 0x40)) || (v === -1n && b & 0x40)) {
            out.push(b)
            return
        }
        out.push(b | 0x80)
    }
}

function vec(out, items, emit) {
    u32leb(out, items.length)
    for (const x of items)
        emit(out, x)
}

// not out.push(...bytes), a call takes at most 65,535 arguments
function append(out, bytes) {
    for (const b of bytes)
        out.push(b)
}

function bytesOf(out, bytes) {
    u32leb(out, bytes.length)
    append(out, bytes)
}

function nameBytes(out, tok) {
    if (!isString(tok))
        throw new WastError(lineOf(tok), "expected name")
    bytesOf(out, stringBytes(tok))
}

const VALTYPES = {
    i32: 0x7F, i64: 0x7E, f32: 0x7D, f64: 0x7C, funcref: 0x70, externref: 0x6F,
}

function valtype(tok) {
    const t = isAtom(tok) && Object.hasOwn(VALTYPES, tok.text) && VALTYPES[tok.text]
    if (!t)
        throw new WastError(lineOf(tok), "expected value type")
    return t
}

function reftype(tok) {
    if (isAtom(tok, "funcref") || isAtom(tok, "anyfunc"))
        return 0x70
    if (isAtom(tok, "externref"))
        return 0x6F
    throw new WastError(lineOf(tok), "expected reference type")
}

function heaptype(tok) {
    if (isAtom(tok, "func"))
        return 0x70
    if (isAtom(tok, "extern"))
        return 0x6F
    throw new WastError(lineOf(tok), "expected heap type")
}

const OPS = new Map()
const MEMOPS = new Map()

;(function() {
    const plain = {
        unreachable: 0x00, nop: 0x01, return: 0x0F, drop: 0x1A, select: 0x1B,
    }
    for (const k in plain)
        OPS.set(k, [plain[k]])
    const seq = (start, names) => names.split(" ").forEach((name, i) => OPS.set(name, [start + i]))
    const cmp = "eq ne lt_s lt_u gt_s gt_u le_s le_u ge_s ge_u"
    const fcmp = "eq ne lt gt le ge"
    const iun = "clz ctz popcnt"
    const ibin = "add sub mul div_s div_u rem_s rem_u and or xor shl shr_s shr_u rotl rotr"
    const fun = "abs neg ceil floor trunc nearest sqrt"
    const fbin = "add sub mul div min max copysign"
    const pre = (p, names) => names.split(" ").map(n => p + n).join(" ")
    seq(0x45, "i32.eqz " + pre("i32.", cmp))
    seq(0x50, "i64.eqz " + pre("i64.", cmp))
    seq(0x5B, pre("f32.", fcmp))
    seq(0x61, pre("f64.", fcmp))
    seq(0x67, pre("i32.", iun + " " + ibin))
    seq(0x79, pre("i64.", iun + " " + ibin))
    seq(0x8B, pre("f32.", fun + " " + fbin))
    seq(0x99, pre("f64.", fun + " " + fbin))
    seq(0xA7, "i32.wrap_i64 i32.trunc_f32_s i32.trunc_f32_u i32.trunc_f64_s " +
              "i32.trunc_f64_u i64.extend_i32_s i64.extend_i32_u i64.trunc_f32_s " +
              "i64.trunc_f32_u i64.trunc_f64_s i64.trunc_f64_u f32.convert_i32_s " +
              "f32.convert_i32_u f32.convert_i64_s f32.convert_i64_u f32.demote_f64 " +
              "f64.convert_i32_s f64.convert_i32_u f64.convert_i64_s f64.convert_i64_u " +
              "f64.promote_f32 i32.reinterpret_f32 i64.reinterpret_f64 " +
              "f32.reinterpret_i32 f64.reinterpret_i64")
    seq(0xC0, "i32.extend8_s i32.extend16_s i64.extend8_s i64.extend16_s i64.extend32_s")
    const sat = "i32.trunc_sat_f32_s i32.trunc_sat_f32_u i32.trunc_sat_f64_s " +
                "i32.trunc_sat_f64_u i64.trunc_sat_f32_s i64.trunc_sat_f32_u " +
                "i64.trunc_sat_f64_s i64.trunc_sat_f64_u"
    sat.split(" ").forEach((name, i) => OPS.set(name, [0xFC, i]))
    const mem = "i32.load:2 i64.load:3 f32.load:2 f64.load:3 i32.load8_s:0 " +
                "i32.load8_u:0 i32.load16_s:1 i32.load16_u:1 i64.load8_s:0 " +
                "i64.load8_u:0 i64.load16_s:1 i64.load16_u:1 i64.load32_s:2 " +
                "i64.load32_u:2 i32.store:2 i64.store:3 f32.store:2 f64.store:3 " +
                "i32.store8:0 i32.store16:1 i64.store8:0 i64.store16:1 i64.store32:2"
    mem.split(" ").forEach((s, i) => {
        const [name, align] = s.split(":")
        MEMOPS.set(name, [0x28 + i, +align])
    })
})()

const KINDS = {func: 0, table: 1, memory: 2, global: 3}

class Space {
    constructor(what) {
        this.what = what
        this.names = new Map()
        this.count = 0
    }

    add(tok) {
        if (isId(tok)) {
            if (this.names.has(tok.text))
                throw new WastError(tok.line, `duplicate ${this.what} ${tok.text}`)
            this.names.set(tok.text, this.count)
        }
        return this.count++
    }

    index(tok) {
        if (isId(tok)) {
            const i = this.names.get(tok.text)
            if (i === undefined)
                throw new WastError(tok.line, `unknown ${this.what} ${tok.text}`)
            return i
        }
        return parseU32(tok)
    }
}

function encodeModule(fields) {
    const types = []    // {params, results}
    const imports = [], funcs = [], tables = [], memories = [], globals = []
    const exports = [], elems = [], datas = []
    let start = null
    const space = {
        type: new Space("type"), func: new Space("function"),
        table: new Space("table"), memory: new Space("memory"),
        global: new Space("global"),
    }
    const segs = {data: new Space("data segment"), elem: new Space("elem segment")}
    let dataCount = false
    const defined = {func: false, table: false, memory: false, global: false}

    const sameType = (a, b) =>
        a.params.length === b.params.length && a.results.length === b.results.length &&
        a.params.every((t, i) => t === b.params[i]) && a.results.every((t, i) => t === b.results[i])

    // pass 1: explicit types and the index spaces
    for (const f of fields) {
        if (!isList(f))
            throw new WastError(lineOf(f), "expected module field")
        const kind = f[0].text
        if (kind === "type") {
            let i = 1
            const id = isId(f[i]) ? f[i++] : null
            const fn = f[i]
            if (!isList(fn, "func"))
                throw new WastError(f.line, "expected func type")
            const sig = {params: [], results: []}
            for (const x of fn.slice(1)) {
                if (isList(x, "param")) {
                    const ts = x.slice(1)
                    if (isId(ts[0]))
                        ts.shift()
                    sig.params.push(...ts.map(valtype))
                } else if (isList(x, "result")) {
                    sig.results.push(...x.slice(1).map(valtype))
                } else {
                    throw new WastError(lineOf(x), "bad func type")
                }
            }
            space.type.add(id)
            types.push(sig)
        } else if (kind in space) {
            const isImport = f.some(x => isList(x, "import"))
            if (isImport && defined[kind])
                throw new WastError(f.line, "import after definition")
            if (!isImport)
                defined[kind] = true
            space[kind].add(f[1])
            // inline segments take an index too
            if (kind === "memory" && f.some(x => isList(x, "data")))
                segs.data.add(null)
            if (kind === "table" && f.some(x => isList(x, "elem")))
                segs.elem.add(null)
        } else if (kind === "import") {
            const desc = f[3]
            const k = isList(desc) && desc[0].text
            if (!(k in KINDS))
                throw new WastError(f.line, "bad import")
            if (defined[k])
                throw new WastError(f.line, "import after definition")
            space[k].add(desc[1])
        } else if (kind === "data" || kind === "elem") {
            segs[kind].add(f[1])
        }
    }

    function typeUse(items, i) {
        let idx = -1
        const sig = {params: [], results: []}, names = []
        if (isList(items[i], "type"))
            idx = space.type.index(items[i++][1])
        let explicit = false
        while (isList(items[i], "param")) {
            explicit = true
            const ts = items[i++].slice(1)
            if (isId(ts[0])) {
                names.push(ts.shift())
                if (ts.length !== 1)
                    throw new WastError(lineOf(ts[0]), "bad named param")
            } else {
                for (const t of ts)
                    names.push(null)
            }
            sig.params.push(...ts.map(valtype))
        }
        while (isList(items[i], "result")) {
            explicit = true
            sig.results.push(...items[i++].slice(1).map(valtype))
        }
        if (idx >= 0) {
            // out of range is the validator's problem
            if (!types[idx])
                return {idx, names: [], next: i}
            if (explicit && !sameType(types[idx], sig))
                throw new WastError(lineOf(items[i-1]), "inline type mismatch")
            if (!explicit)
                names.length = types[idx].params.length
            return {idx, names, next: i}
        }
        idx = types.findIndex(t => sameType(t, sig))
        if (idx < 0) {
            idx = types.length
            types.push(sig)
        }
        return {idx, names, next: i}
    }

    function limits(out, items, i) {
        const min = parseU32(items[i++])
        if (isAtom(items[i]) && /^[0-9]/.test(items[i].text)) {
            out.push(1)
            u32leb(out, min)
            u32leb(out, parseU32(items[i++]))
        } else {
            out.push(0)
            u32leb(out, min)
        }
        return i
    }

    function globalType(out, tok) {
        if (isList(tok, "mut")) {
            out.push(valtype(tok[1]), 1)
        } else {
            out.push(valtype(tok), 0)
        }
    }

    function exportsAndImport(f, i, kind, index) {
        while (isList(f[i], "export")) {
            const out = []
            nameBytes(out, f[i][1])
            out.push(KINDS[kind])
            u32leb(out, index)
            exports.push(out)
            i++
        }
        let imp = null
        if (isList(f[i], "import")) {
            imp = []
            nameBytes(imp, f[i][1])
            nameBytes(imp, f[i][2])
            imp.push(KINDS[kind])
            i++
        }
        return {i, imp}
    }

    function body(items, ctx, out) {
        const labels = ctx.labels
        const label = tok => {
            if (isId(tok)) {
                const d = labels.lastIndexOf(tok.text)
                if (d < 0)
                    throw new WastError(tok.line, `unknown label ${tok.text}`)
                return labels.length - 1 - d
            }
            return parseU32(tok)
        }
        const isLabel = tok => isAtom(tok) && (isId(tok) || /^[0-9]/.test(tok.text))
        const blockType = (list, i) => {
            if (!isList(list[i], "type") && !isList(list[i], "param")) {
                const rs = []
                let j = i
                while (isList(list[j], "result"))
                    rs.push(...list[j++].slice(1).map(valtype))
                if (rs.length <= 1) {
                    out.push(rs.length ? rs[0] : 0x40)
                    return j
                }
            }
            const tu = typeUse(list, i)
            if (tu.names.some(Boolean))
                throw new WastError(lineOf(list[i]), "named parameter in block type")
            sleb(out, tu.idx)
            return tu.next
        }
        const endLabel = (tok, id) => {
            if (isId(tok)) {
                if (tok.text !== id)
                    throw new WastError(tok.line, "mismatched label")
                return true
            }
            return false
        }

        function plain(list, i) {
            const tok = list[i++]
            if (!isAtom(tok))
                throw new WastError(lineOf(tok), "expected instruction")
            const op = tok.text
            let code
            if (op === "select" && isList(list[i], "result")) {
                const ts = []
                while (isList(list[i], "result"))
                    ts.push(...list[i++].slice(1).map(valtype))
                out.push(0x1C)
                vec(out, ts, (o, t) => o.push(t))
                return i
            }
            if ((code = OPS.get(op))) {
                out.push(...code)
            } else if ((code = MEMOPS.get(op))) {
                const [opc, natural] = code
                let offset = 0, align = natural
                if (isAtom(list[i]) && list[i].text.startsWith("offset=")) {
                    offset = parseU32({text: list[i].text.slice(7), line: list[i].line, kind: "atom"})
                    i++
                }
                if (isAtom(list[i]) && list[i].text.startsWith("align=")) {
                    const a = parseU32({text: list[i].text.slice(6), line: list[i].line, kind: "atom"})
                    if (a === 0 || a & a - 1)
                        throw new WastError(list[i].line, "alignment must be a power of two")
                    align = Math.log2(a)
                    i++
                }
                out.push(opc)
                u32leb(out, align)
                u32leb(out, offset)
            } else {
                switch (op) {
                case "i32.const":
                    out.push(0x41)
                    sleb(out, BigInt.asIntN(32, parseInteger(list[i++], 32)))
                    break
                case "i64.const":
                    out.push(0x42)
                    sleb(out, BigInt.asIntN(64, parseInteger(list[i++], 64)))
                    break
                case "f32.const": {
                    out.push(0x43)
                    const b = Number(parseFloatBits(list[i++], 32))
                    out.push(b & 0xFF, b >>> 8 & 0xFF, b >>> 16 & 0xFF, b >>> 24)
                    break
                }
                case "f64.const": {
                    out.push(0x44)
                    const b = parseFloatBits(list[i++], 64)
                    for (let k = 0n; k < 64n; k += 8n)
                        out.push(Number(b >> k & 0xFFn))
                    break
                }
                case "local.get": case "local.set": case "local.tee": {
                    out.push({"local.get": 0x20, "local.set": 0x21, "local.tee": 0x22}[op])
                    const t = list[i++]
                    let idx
                    if (isId(t)) {
                        idx = ctx.locals.get(t.text)
                        if (idx === undefined)
                            throw new WastError(t.line, `unknown local ${t.text}`)
                    } else {
                        idx = parseU32(t)
                    }
                    u32leb(out, idx)
                    break
                }
                case "global.get": case "global.set":
                    out.push(op === "global.get" ? 0x23 : 0x24)
                    u32leb(out, space.global.index(list[i++]))
                    break
                case "call":
                    out.push(0x10)
                    u32leb(out, space.func.index(list[i++]))
                    break
                case "call_indirect": {
                    let table = 0
                    if (isLabel(list[i]))
                        table = space.table.index(list[i++])
                    const tu = typeUse(list, i)
                    if (tu.names.some(Boolean))
                        throw new WastError(tok.line, "named parameter in call_indirect")
                    i = tu.next
                    out.push(0x11)
                    u32leb(out, tu.idx)
                    u32leb(out, table)
                    break
                }
                case "memory.init":
                    out.push(0xFC, 8)
                    u32leb(out, segs.data.index(list[i++]))
                    out.push(0)
                    dataCount = true
                    break
                case "data.drop":
                    out.push(0xFC, 9)
                    u32leb(out, segs.data.index(list[i++]))
                    dataCount = true
                    break
                case "memory.copy":
                    out.push(0xFC, 10, 0, 0)
                    break
                case "memory.fill":
                    out.push(0xFC, 11, 0)
                    break
                case "table.init": {
                    let table = 0
                    if (isLabel(list[i]) && isLabel(list[i+1]))
                        table = space.table.index(list[i++])
                    out.push(0xFC, 12)
                    u32leb(out, segs.elem.index(list[i++]))
                    u32leb(out, table)
                    break
                }
                case "elem.drop":
                    out.push(0xFC, 13)
                    u32leb(out, segs.elem.index(list[i++]))
                    break
                case "table.copy": {
                    let dst = 0, src = 0
                    if (isLabel(list[i]) && isLabel(list[i+1])) {
                        dst = space.table.index(list[i++])
                        src = space.table.index(list[i++])
                    }
                    out.push(0xFC, 14)
                    u32leb(out, dst)
                    u32leb(out, src)
                    break
                }
                case "br": case "br_if":
                    out.push(op === "br" ? 0x0C : 0x0D)
                    u32leb(out, label(list[i++]))
                    break
                case "br_table": {
                    const ls = []
                    while (isLabel(list[i]))
                        ls.push(label(list[i++]))
                    if (!ls.length)
                        throw new WastError(tok.line, "br_table needs a label")
                    out.push(0x0E)
                    vec(out, ls.slice(0, -1), u32leb)
                    u32leb(out, ls.at(-1))
                    break
                }
                case "memory.size": case "memory.grow":
                    out.push(op === "memory.size" ? 0x3F : 0x40, 0)
                    break
                case "ref.func":
                    out.push(0xD2)
                    u32leb(out, space.func.index(list[i++]))
                    break
                case "ref.null":
                    out.push(0xD0, heaptype(list[i++]))
                    break
                case "ref.is_null":
                    out.push(0xD1)
                    break
                case "table.get": case "table.set":
                case "table.size": case "table.grow": case "table.fill": {
                    let table = 0
                    if (isLabel(list[i]))
                        table = space.table.index(list[i++])
                    const opc = {"table.get": [0x25], "table.set": [0x26],
                                 "table.grow": [0xFC, 15], "table.size": [0xFC, 16],
                                 "table.fill": [0xFC, 17]}[op]
                    out.push(...opc)
                    u32leb(out, table)
                    break
                }
                default:
                    throw new WastError(tok.line, `unknown instruction ${op}`)
                }
            }
            return i
        }

        function seq(list, i, stop) {
            while (i < list.length) {
                const x = list[i]
                if (isList(x)) {
                    folded(x)
                    i++
                    continue
                }
                if (!isAtom(x))
                    throw new WastError(lineOf(x), "expected instruction")
                const op = x.text
                if (stop && stop.includes(op))
                    return i
                if (op === "block" || op === "loop" || op === "if") {
                    i++
                    const id = isId(list[i]) ? list[i++].text : null
                    out.push({block: 0x02, loop: 0x03, if: 0x04}[op])
                    i = blockType(list, i)
                    labels.push(id)
                    i = seq(list, i, op === "if" ? ["else", "end"] : ["end"])
                    if (op === "if" && isAtom(list[i], "else")) {
                        i++
                        if (endLabel(list[i], id))
                            i++
                        out.push(0x05)
                        i = seq(list, i, ["end"])
                    }
                    if (!isAtom(list[i], "end"))
                        throw new WastError(x.line, `unterminated ${op}`)
                    i++
                    if (endLabel(list[i], id))
                        i++
                    labels.pop()
                    out.push(0x0B)
                    continue
                }
                if (op === "end" || op === "else")
                    throw new WastError(x.line, `unexpected ${op}`)
                i = plain(list, i)
            }
            if (stop)
                throw new WastError(lineOf(list.at(-1)), "unterminated block")
            return i
        }

        function folded(list) {
            const head = list[0]
            if (!isAtom(head))
                throw new WastError(list.line, "expected instruction")
            const op = head.text
            if (op === "block" || op === "loop") {
                let i = 1
                const id = isId(list[i]) ? list[i++].text : null
                out.push(op === "block" ? 0x02 : 0x03)
                i = blockType(list, i)
                labels.push(id)
                seq(list, i)
                labels.pop()
                out.push(0x0B)
            } else if (op === "if") {
                let i = 1
                const id = isId(list[i]) ? list[i++].text : null
                // the condition is evaluated before the block type matters
                const bt = []
                const save = out.length
                i = blockType(list, i)
                bt.push(...out.splice(save))
                while (i < list.length && !isList(list[i], "then"))
                    folded(list[i++])
                if (!isList(list[i], "then"))
                    throw new WastError(list.line, "if needs then")
                out.push(0x04, ...bt)
                labels.push(id)
                seq(list[i++], 1)
                // an empty else can go, like wabt does
                if (isList(list[i], "else")) {
                    if (list[i].length > 1) {
                        out.push(0x05)
                        seq(list[i], 1)
                    }
                    i++
                }
                if (i !== list.length)
                    throw new WastError(list.line, "junk after if")
                labels.pop()
                out.push(0x0B)
            } else {
                // immediates come first, then the folded operands
                const save = out.length
                const next = plain(list, 0)
                const code = out.splice(save)
                for (let i = next; i < list.length; i++) {
                    if (!isList(list[i]))
                        throw new WastError(lineOf(list[i]), "expected folded instruction")
                    folded(list[i])
                }
                out.push(...code)
            }
        }

        seq(items, 0)
        return out
    }

    function constExpr(items) {
        const out = []
        body(items, {labels: [], locals: new Map()}, out)
        out.push(0x0B)
        return out
    }

    function elemExpr(x) {
        const items = isList(x, "item") ? x.slice(1) : [x]
        const out = []
        body(items, {labels: [], locals: new Map()}, out)
        out.push(0x0B)
        return out
    }

    // `func x*`, `funcref expr*`, or just `x*` in active segments
    function elemList(items, bare) {
        let exprs = false, i = 0, type = 0x70
        if (items[0] === "func" || isAtom(items[0], "func")) {
            i = 1
        } else if (items[0] === "funcref" || isAtom(items[0], "funcref") ||
                   isAtom(items[0], "externref")) {
            type = items[0] === "funcref" ? 0x70 : reftype(items[0])
            exprs = true
            i = 1
        } else if (!bare) {
            throw new WastError(lineOf(items[0]), "expected element list")
        }
        const rest = items.slice(i)
        const bytes = []
        if (exprs) {
            vec(bytes, rest, (o, x) => o.push(...elemExpr(x)))
        } else {
            vec(bytes, rest.map(x => space.func.index(x)), u32leb)
        }
        return {exprs, type, bytes, count: rest.length}
    }

    function offsetExpr(f, i) {
        const x = f[i]
        if (isList(x, "offset"))
            return {expr: constExpr(x.slice(1)), next: i + 1}
        if (!isList(x))
            throw new WastError(f.line, "expected offset")
        return {expr: constExpr([x]), next: i + 1}
    }

    // pass 2: everything else, in text order so implicit types get
    // appended in the order the spec says
    const counters = {func: 0, table: 0, memory: 0, global: 0}
    for (const f of fields)
        field(f, f[0].text)

    function field(f, kind) {
        switch (kind) {
        case "type":
            break
        case "import": {
            const desc = f[3]
            const k = desc[0].text
            const out = []
            nameBytes(out, f[1])
            nameBytes(out, f[2])
            out.push(KINDS[k])
            let i = isId(desc[1]) ? 2 : 1
            if (k === "func") {
                const tu = typeUse(desc, i)
                i = tu.next
                u32leb(out, tu.idx)
            } else if (k === "table") {
                const lim = []
                i = limits(lim, desc, i)
                out.push(reftype(desc[i++]), ...lim)
            } else if (k === "memory") {
                i = limits(out, desc, i)
            } else {
                globalType(out, desc[i++])
            }
            if (i !== desc.length)
                throw new WastError(desc.line, "junk in import")
            counters[k]++
            imports.push(out)
            break
        }
        case "func": {
            const index = counters.func++
            let i = isId(f[1]) ? 2 : 1
            const ei = exportsAndImport(f, i, "func", index)
            i = ei.i
            const tu = typeUse(f, i)
            i = tu.next
            if (ei.imp) {
                if (i !== f.length)
                    throw new WastError(f.line, "imported function has a body")
                u32leb(ei.imp, tu.idx)
                imports.push(ei.imp)
                break
            }
            const locals = new Map()
            tu.names.forEach((n, k) => {
                if (n) {
                    if (locals.has(n.text))
                        throw new WastError(n.line, `duplicate local ${n.text}`)
                    locals.set(n.text, k)
                }
            })
            let nlocals = types[tu.idx]?.params.length ?? 0
            const decls = []
            while (isList(f[i], "local")) {
                const ts = f[i++].slice(1)
                if (isId(ts[0])) {
                    const n = ts.shift()
                    if (ts.length !== 1)
                        throw new WastError(n.line, "bad named local")
                    if (locals.has(n.text))
                        throw new WastError(n.line, `duplicate local ${n.text}`)
                    locals.set(n.text, nlocals)
                }
                for (const t of ts) {
                    const vt = valtype(t)
                    nlocals++
                    if (decls.length && decls.at(-1)[1] === vt) {
                        decls.at(-1)[0]++
                    } else {
                        decls.push([1, vt])
                    }
                }
            }
            const code = []
            vec(code, decls, (o, [n, t]) => { u32leb(o, n); o.push(t) })
            body(f.slice(i), {labels: [], locals}, code)
            code.push(0x0B)
            funcs.push({type: tu.idx, code})
            break
        }
        case "table": {
            const index = counters.table++
            let i = isId(f[1]) ? 2 : 1
            const ei = exportsAndImport(f, i, "table", index)
            i = ei.i
            const out = ei.imp ?? []
            if (!isList(f[i+1], "elem")) {
                const lim = []
                i = limits(lim, f, i)
                out.push(reftype(f[i++]), ...lim)
            } else {
                const type = reftype(f[i])
                if (ei.imp)
                    throw new WastError(f.line, "bad table")
                const items = f[i+1].slice(1)
                const el = elemList(items.length && isList(items[0]) ? [f[i], ...items] : ["func", ...items], false)
                out.push(type, 1)
                u32leb(out, el.count)
                u32leb(out, el.count)
                // flags 0/4 imply table 0 and funcref, 2/6 don't
                const seg = []
                u32leb(seg, (el.exprs ? 4 : 0) | 2)
                u32leb(seg, index)
                seg.push(0x41, 0, 0x0B, el.exprs ? type : 0x00, ...el.bytes)
                elems.push(seg)
                i += 2
            }
            if (i !== f.length)
                throw new WastError(f.line, "junk in table")
            ;(ei.imp ? imports : tables).push(out)
            break
        }
        case "memory": {
            const index = counters.memory++
            let i = isId(f[1]) ? 2 : 1
            const ei = exportsAndImport(f, i, "memory", index)
            i = ei.i
            const out = ei.imp ?? []
            if (isList(f[i], "data")) {
                if (ei.imp)
                    throw new WastError(f.line, "bad memory")
                const bytes = f[i++].slice(1).flatMap(stringBytes)
                const pages = Math.ceil(bytes.length / 65536)
                out.push(1)
                u32leb(out, pages)
                u32leb(out, pages)
                const seg = [0, 0x41, 0, 0x0B]
                bytesOf(seg, bytes)
                datas.push(seg)
            } else {
                i = limits(out, f, i)
            }
            if (i !== f.length)
                throw new WastError(f.line, "junk in memory")
            ;(ei.imp ? imports : memories).push(out)
            break
        }
        case "global": {
            const index = counters.global++
            let i = isId(f[1]) ? 2 : 1
            const ei = exportsAndImport(f, i, "global", index)
            i = ei.i
            const out = ei.imp ?? []
            globalType(out, f[i++])
            if (ei.imp) {
                if (i !== f.length)
                    throw new WastError(f.line, "imported global has an initializer")
                imports.push(out)
            } else {
                out.push(...constExpr(f.slice(i)))
                globals.push(out)
            }
            break
        }
        case "export": {
            const desc = f[2]
            if (!isList(desc) || !(desc[0].text in KINDS) || f.length !== 3)
                throw new WastError(f.line, "bad export")
            const out = []
            nameBytes(out, f[1])
            out.push(KINDS[desc[0].text])
            const index = space[desc[0].text].index(desc[1])
            u32leb(out, index)
            exports.push(out)
            break
        }
        case "start":
            if (start !== null)
                throw new WastError(f.line, "multiple start sections")
            start = space.func.index(f[1])
            break
        case "elem": {
            let i = isId(f[1]) ? 2 : 1, table = 0, off = null, mode = "active"
            if (isAtom(f[i], "declare")) {
                mode = "declare"
                i++
            } else {
                if (isList(f[i], "table")) {
                    table = space.table.index(f[i++][1])
                } else if (isAtom(f[i]) && isList(f[i+1]) && !/^(func|funcref|externref)$/.test(f[i].text)) {
                    table = space.table.index(f[i++])
                }
                if (isList(f[i]) && !isList(f[i], "item")) {
                    off = offsetExpr(f, i)
                    i = off.next
                } else {
                    mode = "passive"
                }
            }
            // bit 0: passive or declarative, bit 1: table index or
            // declarative, bit 2: expressions
            const el = elemList(f.slice(i), mode === "active")
            let flags = mode === "passive" ? 1 : mode === "declare" ? 3 : table || el.type !== 0x70 ? 2 : 0
            if (el.exprs)
                flags |= 4
            const seg = []
            u32leb(seg, flags)
            if (flags & 2 && !(flags & 1))
                u32leb(seg, table)
            if (off)
                seg.push(...off.expr)
            if (flags & 3)
                seg.push(el.exprs ? el.type : 0x00)
            append(seg, el.bytes)
            elems.push(seg)
            break
        }
        case "data": {
            let i = isId(f[1]) ? 2 : 1, mem = 0, off = null
            if (isList(f[i], "memory")) {
                mem = space.memory.index(f[i++][1])
            } else if (isAtom(f[i])) {
                mem = space.memory.index(f[i++])
            }
            if (isList(f[i])) {
                off = offsetExpr(f, i)
                i = off.next
            }
            const seg = []
            if (!off) {
                seg.push(1)
            } else if (mem) {
                seg.push(2)
                u32leb(seg, mem)
            } else {
                seg.push(0)
            }
            if (off)
                seg.push(...off.expr)
            bytesOf(seg, f.slice(i).flatMap(x => {
                if (!isString(x))
                    throw new WastError(lineOf(x), "expected data string")
                return stringBytes(x)
            }))
            datas.push(seg)
            break
        }
        default:
            throw new WastError(f.line, `unknown module field ${kind}`)
        }
    }

    const out = [0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00]
    const section = (id, items, emit) => {
        if (!items.length)
            return
        const s = []
        vec(s, items, emit)
        out.push(id)
        bytesOf(out, s)
    }
    const raw = append
    section(1, types, (o, t) => {
        o.push(0x60)
        vec(o, t.params, (o, v) => o.push(v))
        vec(o, t.results, (o, v) => o.push(v))
    })
    section(2, imports, raw)
    section(3, funcs, (o, f) => u32leb(o, f.type))
    section(4, tables, raw)
    section(5, memories, raw)
    section(6, globals, raw)
    section(7, exports, raw)
    if (start !== null) {
        const s = []
        u32leb(s, start)
        out.push(8)
        bytesOf(out, s)
    }
    section(9, elems, raw)
    if (dataCount) {
        const s = []
        u32leb(s, datas.length)
        out.push(12)
        bytesOf(out, s)
    }
    section(10, funcs, (o, f) => bytesOf(o, f.code))
    section(11, datas, raw)
    return new Uint8Array(out)
}

// returns {name, bytes}, or {name, text} for (module quote ...)
function parseModule(m) {
    let i = 1
    const name = isId(m[i]) ? m[i++].text : null
    if (isAtom(m[i], "binary")) {
        const bytes = m.slice(i + 1).flatMap(x => {
            if (!isString(x))
                throw new WastError(lineOf(x), "expected string")
            return stringBytes(x)
        })
        return {name, bytes: new Uint8Array(bytes), line: m[0].line}
    }
    if (isAtom(m[i], "quote")) {
        const text = m.slice(i + 1).map(x => decodeUtf8(stringBytes(x))).join(" ")
        return {name, text, line: m[0].line}
    }
    return {name, bytes: encodeModule(m.slice(i)), line: m[0].line}
}

function quoteBytes(mod) {
    const fields = sexprs(tokenize(mod.text))
    return encodeModule(fields)
}

// Expected results can also be nan:canonical and nan:arithmetic.
function parseConst(x, result = false) {
    const head = isList(x) && isAtom(x[0]) ? x[0].text : ""
    if (head === "ref.null" && x.length === 2)
        return {type: heaptype(x[1]) === 0x70 ? "funcref" : "externref", ref: null}
    // without an index: any non-null reference
    if ((head === "ref.extern" || head === "ref.func") && x.length <= 2) {
        const type = head === "ref.func" ? "funcref" : "externref"
        if (x.length === 1 || head === "ref.func") {
            if (!result)
                throw new WastError(x.line, "bad constant")
            return {type, ref: "any"}
        }
        return {type, ref: parseU32(x[1])}
    }
    if (!isList(x) || x.length !== 2)
        throw new WastError(lineOf(x), "expected constant")
    const type = x[0].text, tok = x[1]
    if (result && /^f(32|64)\.const$/.test(type) && /^nan:(canonical|arithmetic)$/.test(tok.text))
        return {type: type.slice(0, 3), nan: tok.text.slice(4)}
    switch (type) {
    case "i32": case "i64":
        throw new WastError(x.line, "bad constant")
    case "i32.const": return {type: "i32", bits: parseInteger(tok, 32)}
    case "i64.const": return {type: "i64", bits: parseInteger(tok, 64)}
    case "f32.const": return {type: "f32", bits: parseFloatBits(tok, 32)}
    case "f64.const": return {type: "f64", bits: parseFloatBits(tok, 64)}
    }
    throw new WastError(x.line, `unknown constant ${type}`)
}

function parseAction(x) {
    if (!isList(x, "invoke") && !isList(x, "get"))
        throw new WastError(lineOf(x), "expected action")
    let i = 1
    const module = isId(x[i]) ? x[i++].text : null
    const field = nameOf(x[i++])
    const args = x.slice(i).map(parseConst)
    return {kind: x[0].text, module, field, args, line: x.line}
}

const COMMANDS = new Set([
    "module", "register", "invoke", "get", "assert_return",
    "assert_return_canonical_nan", "assert_return_arithmetic_nan",
    "assert_trap", "assert_exhaustion", "assert_malformed", "assert_invalid",
    "assert_unlinkable", "assert_uninstantiable",
])

function parseScript(src) {
    const cmds = []
    let script = sexprs(tokenize(src))
    // a file with just module fields is one module
    if (script.length && isList(script[0]) && !COMMANDS.has(script[0][0]?.text)) {
        const m = [{kind: "atom", text: "module", line: 1}, ...script]
        m.line = 1
        script = [m]
    }
    for (const x of script) {
        if (!isList(x))
            throw new WastError(lineOf(x), "expected command")
        parseCommand(cmds, x)
    }
    return cmds
}

function parseCommand(cmds, x) {
    {
        const cmd = x[0].text, line = x.line
        switch (cmd) {
        case "module":
            cmds.push({cmd, line, module: parseModule(x)})
            break
        case "register":
            cmds.push({cmd, line, as: nameOf(x[1]), name: isId(x[2]) ? x[2].text : null})
            break
        case "invoke": case "get":
            cmds.push({cmd: "action", line, action: parseAction(x)})
            break
        case "assert_return":
            cmds.push({cmd, line, action: parseAction(x[1]),
                       expected: x.slice(2).map(c => parseConst(c, true))})
            break
        case "assert_return_canonical_nan": case "assert_return_arithmetic_nan":
            cmds.push({cmd: "assert_return_nan", line, action: parseAction(x[1]),
                       nan: cmd.includes("canonical") ? "canonical" : "arithmetic"})
            break
        case "assert_trap":
            if (isList(x[1], "module")) {
                cmds.push({cmd: "assert_uninstantiable", line, module: parseModule(x[1])})
            } else {
                cmds.push({cmd, line, action: parseAction(x[1])})
            }
            break
        case "assert_exhaustion":
            cmds.push({cmd, line, action: parseAction(x[1])})
            break
        case "assert_malformed": case "assert_invalid":
        case "assert_unlinkable": case "assert_uninstantiable": {
            let module
            try {
                module = parseModule(x[1])
            } catch (e) {
                if (!(e instanceof WastError))
                    throw e
                // a text module that's malformed on purpose is fine
                module = cmd === "assert_malformed" ? {text: "", line} : {error: e.message}
            }
            cmds.push({cmd, line, module})
            break
        }
        default:
            throw new WastError(line, `unknown command ${cmd}`)
        }
    }
}

const SPECTEST = `
    (func (export "print"))
    (func (export "print_i32") (param i32))
    (func (export "print_i64") (param i64))
    (func (export "print_f32") (param f32))
    (func (export "print_f64") (param f64))
    (func (export "print_i32_f32") (param i32 f32))
    (func (export "print_f64_f64") (param f64 f64))
    (global (export "global_i32") i32 (i32.const 666))
    (global (export "global_i64") i64 (i64.const 666))
    (global (export "global_f32") f32 (f32.const 666.6))
    (global (export "global_f64") f64 (f64.const 666.6))
    (table (export "table") 10 20 funcref)
    (memory (export "memory") 1 2)
`

const view = new DataView(new ArrayBuffer(8))

// ref.extern N is the same object everywhere
const externs = new Map()

function externref(n) {
    if (!externs.has(n))
        externs.set(n, {externref: n})
    return externs.get(n)
}

function toJS(c) {
    if (c.nan)
        return NaN
    if (c.ref === null)
        return null
    if (c.ref !== undefined)
        return externref(c.ref)
    switch (c.type) {
    case "i32": return Number(BigInt.asIntN(32, c.bits))
    case "i64": return BigInt.asIntN(64, c.bits)
    case "f32": view.setUint32(0, Number(c.bits)); return view.getFloat32(0)
    case "f64": view.setBigUint64(0, c.bits); return view.getFloat64(0)
    }
}

// For calls without a float signature to go by. NaN payloads and sign
// bits may not survive the trip into wasm, depending on the build.
function representable(c) {
    switch (c.type) {
    case "f32": return !Number.isNaN(toJS(c)) || c.bits === 0x7FC00000n
    case "f64": return !Number.isNaN(toJS(c)) || c.bits === 0x7FF8000000000000n
    }
    return true
}

function sameValue(c, v) {
    if (c.nan)
        return Number.isNaN(v)
    if (c.ref === "any")
        return c.type === "funcref" ? typeof v === "function" : v !== null
    if (c.ref !== undefined)
        return toJS(c) === v
    const want = toJS(c)
    // NaN results lose their payload on the way out
    if (Number.isNaN(want))
        return Number.isNaN(v)
    return Object.is(want, v)
}

// Floats cross the JS boundary as numbers, which can lose NaN payloads
// and sign bits. Calls that pass or return floats go through a wasm
// wrapper that takes and returns their bits instead.
const BITS = {f32: "i32", f64: "i64"}
const wrappers = new WeakMap()
const TYPENAMES = {0x7F: "i32", 0x7E: "i64", 0x7D: "f32", 0x7C: "f64",
                   0x70: "funcref", 0x6F: "externref"}

// |bytes| must be a valid module, nothing is checked
function exportTypes(bytes) {
    let p = 8
    const u32 = () => {
        let v = 0, shift = 0, b
        do {
            b = bytes[p++]
            v += (b & 0x7F) * 2 ** shift
            shift += 7
        } while (b & 0x80)
        return v
    }
    const name = () => {
        const n = u32()
        const s = decodeUtf8(bytes.subarray(p, p + n))
        p += n
        return s
    }
    const types = [], funcs = [], result = new Map()
    while (p < bytes.length) {
        const id = bytes[p++], size = u32(), end = p + size
        if (id === 1) {
            for (let n = u32(); n > 0; n--) {
                p++ // 0x60
                const params = Array.from({length: u32()}, () => TYPENAMES[bytes[p++]])
                const results = Array.from({length: u32()}, () => TYPENAMES[bytes[p++]])
                types.push({params, results})
            }
        } else if (id === 2) {
            for (let n = u32(); n > 0; n--) {
                name()
                name()
                const kind = bytes[p++]
                if (kind === 0) {
                    funcs.push(types[u32()])
                } else if (kind === 1 || kind === 2) {
                    if (kind === 1)
                        p++
                    const flags = bytes[p++]
                    u32()
                    if (flags & 1)
                        u32()
                } else {
                    p += 2
                }
            }
        } else if (id === 3) {
            for (let n = u32(); n > 0; n--)
                funcs.push(types[u32()])
        } else if (id === 7) {
            for (let n = u32(); n > 0; n--) {
                const s = name(), kind = bytes[p++], idx = u32()
                if (kind === 0)
                    result.set(s, funcs[idx])
            }
        }
        p = end
    }
    return result
}

function wrapperOf(fn, params, results) {
    const key = `${params}:${results}`
    let cache = wrappers.get(fn)
    if (!cache)
        wrappers.set(fn, cache = new Map())
    let w = cache.get(key)
    if (w)
        return w
    const bits = t => BITS[t] ?? t
    const n = params.length
    const code = [
        ...params.map((t, i) => `local.get ${i}` + (BITS[t] ? ` ${t}.reinterpret_${BITS[t]}` : "")),
        "call $f",
        ...results.map((t, i) => `local.set ${n + results.length - 1 - i}`),
        ...results.map((t, i) => `local.get ${n + i}` + (BITS[t] ? ` ${BITS[t]}.reinterpret_${t}` : "")),
    ]
    const text = `
        (import "m" "f" (func $f (param ${params.join(" ")}) (result ${results.join(" ")})))
        (func (export "w") (param ${params.map(bits).join(" ")})
                           (result ${results.map(bits).join(" ")})
                           (local ${results.join(" ")})
            ${code.join("\n")})`
    const m = new WebAssembly.Module(encodeModule(sexprs(tokenize(text))))
    w = new WebAssembly.Instance(m, {m: {f: fn}}).exports.w
    cache.set(key, w)
    return w
}

function toBits(c) {
    switch (c.type) {
    case "f32": return Number(BigInt.asIntN(32, c.bits))
    case "f64": return BigInt.asIntN(64, c.bits)
    }
    return toJS(c)
}

function sameBits(c, v) {
    if (!BITS[c.type])
        return sameValue(c, v)
    const n = c.type === "f32" ? 32 : 64
    const mbits = BigInt(n === 32 ? 23 : 52)
    const bits = BigInt.asUintN(n, BigInt(v))
    const sign = 1n << BigInt(n - 1)
    const quiet = 1n << mbits - 1n
    const exp = sign - 1n - ((1n << mbits) - 1n)
    switch (c.nan) {
    case "canonical": return (bits & ~sign) === (exp | quiet)
    case "arithmetic": return (bits & (exp | quiet)) === (exp | quiet)
    }
    return bits === c.bits
}

function showBits(c) {
    if (c.nan)
        return `${c.type}:nan:${c.nan}`
    return BITS[c.type] ? `${c.type}:0x${c.bits.toString(16)}` : String(toJS(c))
}

function runWast(src) {
    const cmds = parseScript(src)
    const spectest = new WebAssembly.Instance(
        new WebAssembly.Module(encodeModule(sexprs(tokenize(SPECTEST))))).exports
    const registry = {spectest}
    const named = new Map()
    const failures = []
    let current = null
    let line = 0

    const fail = msg => failures.push(`line ${line}: ${msg}`)
    const sigs = new WeakMap()
    const moduleBytes = mod => {
        if (mod.error)
            throw new Error(mod.error)
        return mod.bytes ?? quoteBytes(mod)
    }
    const instantiate = mod => {
        const m = new WebAssembly.Module(moduleBytes(mod))
        const exports = new WebAssembly.Instance(m, registry).exports
        sigs.set(exports, exportTypes(moduleBytes(mod)))
        return exports
    }
    const exportsOf = name => {
        const e = name === null ? current : named.get(name)
        if (!e)
            throw new WastError(line, `unknown module ${name}`)
        return e
    }
    // null unless |a| calls a function that takes or returns floats
    const sigOf = a => {
        const sig = a.kind === "invoke" && sigs.get(exportsOf(a.module))?.get(a.field)
        return sig && [...sig.params, ...sig.results].some(t => BITS[t]) ? sig : null
    }
    const act = a => {
        const e = exportsOf(a.module)
        if (a.kind === "get") {
            const g = e[a.field]
            return g instanceof WebAssembly.Global ? g.value : g
        }
        const sig = sigOf(a)
        if (sig)
            return wrapperOf(e[a.field], sig.params, sig.results)(...a.args.map(toBits))
        if (!a.args.every(representable))
            throw new Unsupported(line, "NaN argument")
        return e[a.field](...a.args.map(toJS))
    }
    const expectError = (fn, ctor) => {
        try {
            fn()
        } catch (e) {
            if (e instanceof Unsupported)
                throw e
            if (!(e instanceof ctor))
                fail(`expected ${ctor.name}, got ${e}`)
            return
        }
        fail(`expected ${ctor.name}, got no error`)
    }

    for (const c of cmds) {
        line = c.line
        try {
            switch (c.cmd) {
            case "module":
                current = instantiate(c.module)
                if (c.module.name)
                    named.set(c.module.name, current)
                break
            case "register":
                registry[c.as] = c.name === null ? current : named.get(c.name)
                break
            case "action":
                act(c.action)
                break
            case "assert_return_nan":
                c.expected = [{type: sigOf(c.action)?.results[0], nan: c.nan}]
                // fall through
            case "assert_return": {
                const floats = !!sigOf(c.action)
                const r = act(c.action)
                const got = r === undefined ? [] : c.expected.length > 1 ? [...r] : [r]
                const same = floats ? sameBits : sameValue
                if (got.length !== c.expected.length ||
                    !c.expected.every((w, i) => same(w, got[i]))) {
                    const show = (v, i) => {
                        const t = c.expected[i]?.type, n = t === "f32" ? 32 : 64
                        return floats && BITS[t] ? `${t}:0x${BigInt.asUintN(n, BigInt(v)).toString(16)}` : v
                    }
                    fail(`got ${got.map(show)}, expected ${c.expected.map(floats ? showBits : toJS)}`)
                }
                break
            }
            case "assert_trap":
                expectError(() => act(c.action), WebAssembly.RuntimeError)
                break
            case "assert_exhaustion":
                expectError(() => act(c.action), RangeError)
                break
            case "assert_uninstantiable":
                expectError(() => instantiate(c.module), WebAssembly.RuntimeError)
                break
            case "assert_unlinkable":
                expectError(() => instantiate(c.module), WebAssembly.LinkError)
                break
            case "assert_malformed":
            case "assert_invalid":
                // malformed text is the text parser's business, not ours
                if (c.module.error)
                    fail(c.module.error)
                if (!c.module.bytes)
                    break
                expectError(() => new WebAssembly.Module(c.module.bytes), WebAssembly.CompileError)
                if (WebAssembly.validate(c.module.bytes))
                    fail("validate() returned true")
                break
            }
        } catch (e) {
            if (!(e instanceof Unsupported))
                fail(String(e))
        }
    }
    if (failures.length)
        throw new Error(`${failures.length} failures\n${failures.join("\n")}`)
}

globalThis.runWast = runWast

})()
