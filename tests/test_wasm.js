import {assert, assertThrows} from "./assert.js"

// (module
//   (type $t (func (param i32 i32) (result i32)))
//   (import "env" "log" (func $log (param i32 i64 f64)))
//   (import "env" "throws" (func $throws))
//   (import "env" "g" (global $g i32))
//   (memory (export "mem") 1 2)
//   (table (export "tab") 3 funcref)
//   (global $cnt (export "cnt") (mut i32) (i32.const 0))
//   (elem (i32.const 0) $add $fail $throws)
//   (data (i32.const 0) "hi")
//   (export "throws" (func $throws))
//   (export "g" (global $g))
//   (func $add (export "add") (type $t)
//     (call $log (local.get 0) (i64.const -1) (f64.const 1.5))
//     (global.set $cnt (i32.add (global.get $cnt) (i32.const 1)))
//     (i32.add (i32.add (local.get 0) (local.get 1)) (global.get $g)))
//   (func $fail (export "fail") unreachable)
//   (func (export "callThrows") (call $throws))
//   (func (export "grow") (param i32) (result i32) (memory.grow (local.get 0)))
//   (func (export "load") (param i32) (result i32) (i32.load8_u (local.get 0)))
//   (func (export "big") (param i64) (result i64) (i64.mul (local.get 0) (i64.const 2)))
//   (func (export "id32") (param f32) (result f32) (local.get 0))
//   (func $recurse (export "recurse") (call $recurse))
//   (func (export "callIndirect") (param i32) (result i32)
//     (call_indirect (type $t) (i32.const 1) (i32.const 2) (local.get 0))))
const mainBytes = Uint8Array.fromHex(
    "0061736D01000000011F0660027F7F017F60037F7E7C0060000060017F017F60" +
    "017E017E60017D017D02210303656E76036C6F67000103656E76067468726F77" +
    "73000203656E760167037F00030A090002020303040502030404017000030504" +
    "010101020606017F0141000B076E0E036D656D020003746162010003636E7403" +
    "01067468726F7773000101670300036164640002046661696C00030A63616C6C" +
    "5468726F777300040467726F770005046C6F6164000603626967000704696433" +
    "320008077265637572736500090C63616C6C496E646972656374000A09090100" +
    "41000B030203010A580920002000427F44000000000000F83F1000230141016A" +
    "2401200020016A23006A0B0300000B040010010B0600200040000B070020002D" +
    "00000B0700200042027E0B040020000B040010090B0B00410141022000110000" +
    "0B0B08010041000B026869")

// (module
//   (type $t (func (result i32)))
//   (import "env" "tab" (table 1 funcref))
//   (import "env" "mem" (memory 1))
//   (import "env" "glob" (global $glob (mut i32)))
//   (import "env" "f" (func $f (result i32)))
//   (elem (i32.const 0) $f)
//   (export "glob" (global $glob))
//   (export "tab" (table 0))
//   (export "mem" (memory 0))
//   (export "f" (func $f))
//   (func (export "call") (param i32) (result i32) (call_indirect (type $t) (local.get 0)))
//   (func (export "inc") (global.set $glob (i32.add (global.get $glob) (i32.const 1))))
//   (func (export "store") (param i32 i32) (i32.store8 (local.get 0) (local.get 1))))
const linkBytes = Uint8Array.fromHex(
    "0061736D010000000112046000017F60017F017F60000060027F7F00022C0403" +
    "656E76037461620170000103656E76036D656D02000103656E7604676C6F6203" +
    "7F0103656E7601660000030403010203072D0704676C6F620300037461620100" +
    "036D656D0200016600000463616C6C000103696E6300020573746F7265000309" +
    "07010041000B01000A1D03070020001100000B0900230041016A24000B090020" +
    "0020013A00000B")

// (module (func (export "seven") (result i32) (i32.const 7)))
const sevenBytes = Uint8Array.fromHex(
    "0061736D010000000105016000017F0302010007090105736576656E00000A06" +
    "01040041070B")

// (module (import "env" "g" (global funcref)) (export "g" (global 0)))
const funcGlobalBytes = Uint8Array.fromHex(
    "0061736D01000000020A0103656E76016703700007050101670300")

// (module (import "env" "tab" (table 1 4294967295 funcref)))
const maxTableBytes = Uint8Array.fromHex(
    "0061736D0100000002120103656E760374616201700101FFFFFFFF0F")

// (module (import "env" "mem" (memory 1 65536)))
const maxBytes = Uint8Array.fromHex(
    "0061736D01000000020F0103656E76036D656D020101808004")

// (module
//   (import "env" "tab" (table 1 funcref))
//   (elem (i32.const 0) $seven)
//   (func $seven (result i32) (i32.const 7))
//   (func $start unreachable)
//   (start $start))
const startBytes = Uint8Array.fromHex(
    "0061736D010000000108026000017F600000020D0103656E7603746162017000" +
    "0103030200010801010907010041000B01000A0A02040041070B0300000B")

// (module
//   (import "env" "f" (func $f (param i32) (result i32)))
//   (func (export "call") (param i32) (result i32) (call $f (local.get 0))))
const jsBytes = Uint8Array.fromHex(
    "0061736D0100000001060160017F017F02090103656E76016600000302010007" +
    "08010463616C6C00010A08010600200010000B")
// (module
//   (import "env" "grow" (func $grow))
//   (memory (export "mem") 1)
//   (func (export "f") (result i32)
//     (i32.store (i32.const 0) (i32.const 1))
//     (call $grow)
//     (i32.store (i32.const 65536) (i32.const 42))
//     (i32.add (i32.load (i32.const 0)) (i32.load (i32.const 65536)))))
const growBytes = Uint8Array.fromHex(
    "0061736D010000000108026000006000017F020C0103656E760467726F770000" +
    "030201010503010001070B02036D656D0200016600010A230121004100410136" +
    "0200100041808004412A3602004100280200418080042802006A0B")

// (module
//   (import "env" "pair" (func $pair (param i32) (result i32 i64)))
//   (func (export "swap") (param i32 i64) (result i64 i32) (local.get 1) (local.get 0))
//   (func (export "viaHost") (param i32) (result i32 i64) (call $pair (local.get 0)))
//   (func (export "block") (result i32)
//     (block (result i32 i32) (i32.const 3) (i32.const 4))
//     (i32.add)))
const multiBytes = Uint8Array.fromHex(
    "0061736D0100000001170460017F027F7E60027F7E027E7F6000017F6000027F" +
    "7F020C0103656E7604706169720000030403010002071A030473776170000107" +
    "766961486F7374000205626C6F636B00030A1A030600200120000B0600200010" +
    "000B0A000203410341040B6A0B")

// (module
//   (import "env" "tab" (table 4 funcref))
//   (memory (export "mem") 1)
//   (data $d "hello")
//   (elem $e func $seven $eight)
//   (func $seven (result i32) (i32.const 7))
//   (func $eight (result i32) (i32.const 8))
//   (func (export "init") (param i32 i32 i32) (memory.init $d (local.get 0) (local.get 1) (local.get 2)))
//   (func (export "dropData") (data.drop $d))
//   (func (export "copy") (param i32 i32 i32) (memory.copy (local.get 0) (local.get 1) (local.get 2)))
//   (func (export "fill") (param i32 i32 i32) (memory.fill (local.get 0) (local.get 1) (local.get 2)))
//   (func (export "tableInit") (param i32 i32 i32) (table.init $e (local.get 0) (local.get 1) (local.get 2)))
//   (func (export "dropElem") (elem.drop $e))
//   (func (export "tableCopy") (param i32 i32 i32) (table.copy (local.get 0) (local.get 1) (local.get 2))))
const bulkBytes = Uint8Array.fromHex(
    "0061736D01000000010E036000017F60037F7F7F00600000020D0103656E7603" +
    "74616201700004030A090000010201010102010503010001074A08036D656D02" +
    "0004696E697400020864726F7044617461000304636F707900040466696C6C00" +
    "05097461626C65496E697400060864726F70456C656D0007097461626C65436F" +
    "7079000809060101000200010C01010A5709040041070B040041080B0C002000" +
    "20012002FC0800000B0500FC09000B0C00200020012002FC0A00000B0B002000" +
    "20012002FC0B000B0C00200020012002FC0C00000B0500FC0D000B0C00200020" +
    "012002FC0E00000B0B0801010568656C6C6F")

// (module
//   (import "env" "mem" (memory 1))
//   (data (i32.const 0) "a")
//   (data (i32.const 65536) "b"))
const segmentsBytes = Uint8Array.fromHex(
    "0061736D01000000020C0103656E76036D656D0200010B0F020041000B016100" +
    "418080040B0162")

// custom sections "foo" [1 2], "bar" [3], "foo" [4]
const customBytes = Uint8Array.fromHex(
    "0061736D01000000000603666F6F010200050362617203000503666F6F04")

// (module
//   (type $v (func (result i32)))
//   (import "env" "host" (func $host (param externref) (result externref)))
//   (import "env" "clear" (func $clear))
//   (table $ext (export "ext") 2 externref)
//   (table $fn (export "fn") 2 funcref)
//   (global $g (export "g") (mut externref) (ref.null extern))
//   (global (export "gf") (mut funcref) (ref.func $seven))
//   (func $seven (export "seven") (type $v) (i32.const 7))
//   (func (export "isNull") (param externref) (result i32) (ref.is_null (local.get 0)))
//   (func (export "roundtrip") (param externref) (result externref) (call $host (local.get 0)))
//   (func (export "set") (param i32 externref) (table.set $ext (local.get 0) (local.get 1)))
//   (func (export "get") (param i32) (result externref) (table.get $ext (local.get 0)))
//   (func (export "getAndClear") (param i32) (result externref)
//     (table.get $ext (local.get 0)) (call $clear))
//   (func (export "grow") (param externref i32) (result i32) (table.grow $ext (local.get 0) (local.get 1)))
//   (func (export "size") (result i32) (table.size $ext))
//   (func (export "fill") (param i32 externref i32) (table.fill $ext (local.get 0) (local.get 1) (local.get 2)))
//   (func (export "setGlobal") (param externref) (global.set $g (local.get 0)))
//   (func (export "putFunc") (param i32) (table.set $fn (local.get 0) (ref.func $seven)))
//   (func (export "callFn") (param i32) (result i32) (call_indirect $fn (type $v) (local.get 0)))
//   (func (export "pick") (param externref externref i32) (result externref)
//     (select (result externref) (local.get 0) (local.get 1) (local.get 2))))
const refsBytes = Uint8Array.fromHex(
    "0061736D01000000013C0C6000017F60016F016F60000060016F017F60027F6F" +
    "0060017F016F60026F7F017F60037F6F7F0060016F0060017F0060017F017F60" +
    "036F6F7F016F02180203656E7604686F7374000103656E7605636C6561720002" +
    "030E0D00030104050506000708090A0B0407026F0002700002060B026F01D06F" +
    "0B7001D2020B0787011103657874010002666E01010167030002676603010573" +
    "6576656E00020669734E756C6C000309726F756E647472697000040373657400" +
    "050367657400060B676574416E64436C65617200070467726F7700080473697A" +
    "6500090466696C6C000A09736574476C6F62616C000B0770757446756E63000C" +
    "0663616C6C466E000D047069636B000E0A6C0D040041070B05002000D10B0600" +
    "200010000B08002000200126000B0600200025000B08002000250010010B0900" +
    "20002001FC0F000B0500FC10000B0B00200020012002FC11000B060020002400" +
    "0B08002000D20226010B070020001100010B0B002000200120021C016F0B")

// (module
//   (type $t (func (result i32)))
//   (import "env" "make" (func $make (result externref)))
//   (import "env" "hook" (func $hook))
//   (import "env" "use" (func $use (param externref)))
//   (import "env" "table" (table 2 funcref))
//   (func (export "keep") (result externref) (local externref i32)
//     (local.set 0 (call $make))
//     (local.set 1 (i32.const 1000))
//     (loop
//       (drop (call $make))
//       (br_if 0 (local.tee 1 (i32.sub (local.get 1) (i32.const 1)))))
//     (local.get 0))
//   (func (export "pass") (param i32)
//     (loop
//       (call $use (call $make))
//       (br_if 0 (local.tee 0 (i32.sub (local.get 0) (i32.const 1))))))
//   (func (export "first") (param externref i32) (result externref)
//     (local.get 0))
//   (func (export "call") (result i32)
//     (call_indirect (type $t) (i32.const 0)))
//   (func $rec (export "rec") (param i32) (result i32)
//     (if (result i32) (local.get 0)
//       (then (i32.add (call $rec (i32.sub (local.get 0) (i32.const 1)))
//                      (i32.const 1)))
//       (else (i32.const 0))))
//   (func (export "outer") (param i32) (result i32) (local i32)
//     (local.set 1 (i32.const 7))
//     (call $hook)
//     (i32.add (local.get 0) (local.get 1))))
const stackBytes = Uint8Array.fromHex(
    "0061736D01000000011F076000017F6000016F60000060016F0060017F006002" +
    "6F7F016F60017F017F022F0403656E76046D616B65000103656E7604686F6F6B" +
    "000203656E7603757365000303656E76057461626C6501700002030706010405" +
    "000606072C06046B65657000030470617373000405666972737400050463616C" +
    "6C0006037265630007056F7574657200080A67062002016F017F1000210041E8" +
    "072101034010001A200141016B22010D000B20000B1200034010001002200041" +
    "016B22000D000B0B040020000B070041001100000B14002000047F200041016B" +
    "100741016A0541000B0B0F01017F410721011001200020016A0B")

// (module
//   (type $t (func (result i32)))
//   (import "env" "table" (table 2 funcref))
//   (global $g (mut i32) (i32.const 42))
//   (func $f (type $t) (local i32)
//     (table.set (i32.const 0) (ref.null func))
//     (local.set 0 (i32.const 1000))
//     (loop
//       (table.set (i32.const 1) (ref.func $h))
//       (table.set (i32.const 1) (ref.null func))
//       (br_if 0 (local.tee 0 (i32.sub (local.get 0) (i32.const 1)))))
//     (global.get $g))
//   (func $h)
//   (elem (i32.const 0) $f)
//   (elem declare func $h))
const selfBytes = Uint8Array.fromHex(
    "0061736D010000000108026000017F600000020F0103656E76057461626C6501" +
    "70000203030200010606017F01412A0B090B020041000B0100030001010A2E02" +
    "2901017F4100D070260041E807210003404101D20126004101D0702600200041" +
    "016B22000D000B23000B02000B")

// (module
//   (import "env" "h" (func $h (result i32)))
//   (import "env" "table" (table 2 funcref))
//   (elem (i32.const 0) $h))
const hostBytes = Uint8Array.fromHex(
    "0061736D010000000105016000017F02170203656E760168000003656E760574" +
    "61626C65017000020907010041000B0100")

function mainImports(log = [], g = 100) {
    return {
        env: {
            log(...args) { log.push(args) },
            throws() { throw new SyntaxError("from host") },
            g,
        },
    }
}

function test_namespace() {
    assert(Object.prototype.toString.call(WebAssembly), "[object WebAssembly]")
    for (const name of ["Module", "Instance", "Memory", "Table", "Global"]) {
        const ctor = WebAssembly[name]
        assert(typeof ctor, "function")
        assert(ctor.name, name)
        assert(ctor.prototype[Symbol.toStringTag], "WebAssembly." + name)
        assertThrows(TypeError, () => ctor({}))
    }
    for (const name of ["CompileError", "LinkError", "RuntimeError"]) {
        const ctor = WebAssembly[name]
        assert(Object.getPrototypeOf(ctor), Error)
        assert(Object.getPrototypeOf(ctor.prototype), Error.prototype)
        assert(ctor.prototype.name, name)
        let e = new ctor("msg", {cause: 42})
        assert(e instanceof ctor && e instanceof Error)
        assert(e.message, "msg")
        assert(e.cause, 42)
        e = ctor("x")
        assert(e instanceof ctor)
        assert(String(e), name + ": x")
        class Sub extends ctor {}
        assert(new Sub() instanceof ctor)
    }
}

function test_validate() {
    assert(WebAssembly.validate(mainBytes))
    assert(WebAssembly.validate(mainBytes.buffer))
    assert(WebAssembly.validate(new DataView(mainBytes.buffer)))
    assert(!WebAssembly.validate(mainBytes.subarray(0, 20)))
    assert(!WebAssembly.validate(new ArrayBuffer(0)))
    // a table with bad limits flags; MSan checks that the limits aren't used
    const badLimits = Uint8Array.fromHex("0061736D010000000403017002")
    assert(!WebAssembly.validate(badLimits))
    assertThrows(TypeError, () => WebAssembly.validate([0, 97, 115, 109]))
}

function test_module() {
    const m = new WebAssembly.Module(mainBytes)
    assert(m instanceof WebAssembly.Module)
    assert(JSON.stringify(WebAssembly.Module.imports(m)),
           JSON.stringify([
               {module: "env", name: "log", kind: "function"},
               {module: "env", name: "throws", kind: "function"},
               {module: "env", name: "g", kind: "global"},
           ]))
    const exports = WebAssembly.Module.exports(m).map(e => e.name + ":" + e.kind)
    assert(exports.join(), "mem:memory,tab:table,cnt:global,throws:function," +
           "g:global,add:function,fail:function,callThrows:function," +
           "grow:function,load:function,big:function,id32:function," +
           "recurse:function,callIndirect:function")
    assertThrows(TypeError, () => WebAssembly.Module.imports({}))
    let err
    try {
        new WebAssembly.Module(mainBytes.subarray(0, 40))
    } catch (e) {
        err = e
    }
    assert(err instanceof WebAssembly.CompileError)
    assert(err.message.length > 0)
    const c = new WebAssembly.Module(customBytes)
    const foo = WebAssembly.Module.customSections(c, "foo")
    assert(foo.length, 2)
    assert(foo[0] instanceof ArrayBuffer)
    assert([...new Uint8Array(foo[0])].join(), "1,2")
    assert([...new Uint8Array(foo[1])].join(), "4")
    assert(WebAssembly.Module.customSections(c, "bar").length, 1)
    assert(WebAssembly.Module.customSections(c, "baz").length, 0)
    assertThrows(TypeError, () => WebAssembly.Module.customSections(c))
    // new.target.prototype is looked up before the bytes are read
    const ab = new ArrayBuffer(customBytes.length,
                               {maxByteLength: customBytes.length})
    new Uint8Array(ab).set(customBytes)
    const newTarget = new Proxy(function() {}, {
        get(target, key) {
            if (key === "prototype")
                ab.resize(8)
            return target[key]
        },
    })
    const d = Reflect.construct(WebAssembly.Module, [ab], newTarget)
    assert(ab.byteLength, 8)
    assert(WebAssembly.Module.customSections(d, "foo").length, 0)
}

function test_instance() {
    const m = new WebAssembly.Module(mainBytes)
    assertThrows(TypeError, () => new WebAssembly.Instance(m))
    assertThrows(TypeError, () => new WebAssembly.Instance(m, 42))
    assertThrows(TypeError, () => new WebAssembly.Instance(m, {}))
    assertThrows(TypeError, () => new WebAssembly.Instance({}, {}))
    let imports = mainImports()
    imports.env.log = 42
    assertThrows(WebAssembly.LinkError, () => new WebAssembly.Instance(m, imports))
    imports = mainImports([], 1n)
    assertThrows(WebAssembly.LinkError, () => new WebAssembly.Instance(m, imports))
    imports = mainImports([], new WebAssembly.Global({value: "i64"}))
    assertThrows(WebAssembly.LinkError, () => new WebAssembly.Instance(m, imports))

    const log = []
    imports = mainImports(log)
    const i = new WebAssembly.Instance(m, imports)
    const e = i.exports
    assert(i.exports === e)
    assert(Object.getPrototypeOf(e), null)
    assert(Object.isFrozen(e))
    assert(e.add.name, "2")
    assert(e.add.length, 2)
    assert(e.add, e.add)
    assertThrows(TypeError, () => new e.add())
    assert(e.add(1, 2), 103)
    assert(e.add(), 100)
    assert(e.add("3", 2.9), 105)
    assert(e.add(0x7FFFFFFF, 0), -2147483549)
    assert(log.length, 4)
    assert(log[0].join(), "1,-1,1.5")
    assert(typeof log[0][1], "bigint")
    assert(e.cnt.value, 4)
    assert(e.g.value, 100)
    assert(e.big(2n ** 62n), -(2n ** 63n))
    assertThrows(TypeError, () => e.big(1))
    assert(e.id32(0.1), Math.fround(0.1))
    // an imported JS function is exported as a wrapper
    assert(e.throws !== imports.env.throws)
    assertThrows(SyntaxError, () => e.throws())
    let err
    try {
        e.fail()
    } catch (ex) {
        err = ex
    }
    assert(err instanceof WebAssembly.RuntimeError)
    assert(err.message, "unreachable")
    assertThrows(SyntaxError, () => e.callThrows())
    assertThrows(RangeError, () => e.recurse())
    assert(e.callIndirect(0), 103)
    assertThrows(WebAssembly.RuntimeError, () => e.callIndirect(1))
    assertThrows(WebAssembly.RuntimeError, () => e.callIndirect(2))
    assertThrows(WebAssembly.RuntimeError, () => e.callIndirect(3))
    assert(e.tab.get(0), e.add)
    assert(e.tab.get(1), e.fail)
    assert(e.tab.get(2), e.throws)
}

function test_memory() {
    assertThrows(TypeError, () => new WebAssembly.Memory())
    assertThrows(TypeError, () => new WebAssembly.Memory({}))
    assertThrows(TypeError, () => new WebAssembly.Memory({initial: -1}))
    assertThrows(RangeError, () => new WebAssembly.Memory({initial: 2, maximum: 1}))
    assertThrows(RangeError, () => new WebAssembly.Memory({initial: 1, maximum: 65537}))
    assertThrows(RangeError, () => new WebAssembly.Memory({initial: 65537}))
    const m = new WebAssembly.Memory({initial: 0, maximum: 2})
    let b = m.buffer
    assert(b.byteLength, 0)
    assert(m.buffer === b)
    assert(m.grow(1), 0)
    assert(b.detached)
    b = m.buffer
    assert(b.byteLength, 65536)
    assertThrows(TypeError, () => b.transfer())
    assertThrows(TypeError, () => b.transferToFixedLength())
    assertThrows(RangeError, () => m.grow(2))
    assert(m.grow(0), 1)
    assert(b.detached)

    const e = new WebAssembly.Instance(new WebAssembly.Module(mainBytes),
                                       mainImports()).exports
    b = e.mem.buffer
    const u8 = new Uint8Array(b)
    assert(String.fromCharCode(u8[0], u8[1]), "hi")
    u8[2] = 42
    assert(e.load(2), 42)
    assert(e.grow(1), 1)
    assert(b.detached)
    assert(u8.length, 0)
    assert(e.mem.buffer.byteLength, 131072)
    assert(e.grow(1), -1)
    assert(e.mem.buffer.byteLength, 131072)
    // a host function grows the memory while wasm code is running
    let mem
    const g = new WebAssembly.Instance(new WebAssembly.Module(growBytes),
                                       {env: {grow() { mem.grow(1) }}}).exports
    mem = g.mem
    b = mem.buffer
    assert(g.f(), 43)
    assert(b.detached)
    assert(new Uint32Array(mem.buffer)[16384], 42)
    // the buffer keeps the memory alive
    b = new WebAssembly.Memory({initial: 1}).buffer
    gc()
    new Uint8Array(b).fill(1)
}

function test_table() {
    assertThrows(TypeError, () => new WebAssembly.Table({initial: 1}))
    assertThrows(TypeError, () => new WebAssembly.Table({element: "i32", initial: 1}))
    assertThrows(RangeError, () => new WebAssembly.Table({element: "anyfunc", initial: 2, maximum: 1}))
    // only the initial size has a limit
    assertThrows(RangeError, () => new WebAssembly.Table({element: "anyfunc", initial: 2 ** 24}))
    new WebAssembly.Table({element: "anyfunc", initial: 1, maximum: 2 ** 24})
    const t = new WebAssembly.Table({element: "anyfunc", initial: 1, maximum: 3})
    assert(t.length, 1)
    assert(t.get(0), null)
    assertThrows(RangeError, () => t.get(1))
    assertThrows(TypeError, () => t.set(0, () => 1))
    const seven = new WebAssembly.Instance(new WebAssembly.Module(sevenBytes)).exports.seven
    t.set(0, seven)
    assert(t.get(0), seven)
    assert(t.grow(1, seven), 1)
    assert(t.get(1), seven)
    assert(t.grow(1), 2)
    assert(t.get(2), null)
    assertThrows(RangeError, () => t.grow(1))
    t.set(0, null)
    assert(t.get(0), null)
    t.set(2)
    assert(t.get(2), null)
    const t2 = new WebAssembly.Table({element: "funcref", initial: 2}, seven)
    assert(t2.get(1), seven)
}

function test_global() {
    assertThrows(TypeError, () => new WebAssembly.Global({value: "x"}))
    const g = new WebAssembly.Global({value: "i32", mutable: true}, 42)
    assert(g.value, 42)
    assert(g.valueOf(), 42)
    g.value = 2 ** 32 + 1
    assert(g.value, 1)
    const c = new WebAssembly.Global({value: "i32"}, 42)
    assertThrows(TypeError, () => { c.value = 1 })
    const big = new WebAssembly.Global({value: "i64"}, 5n)
    assert(big.value, 5n)
    assertThrows(TypeError, () => new WebAssembly.Global({value: "i64"}, 5))
    assert(new WebAssembly.Global({value: "f32"}, 0.1).value, Math.fround(0.1))
    assert(new WebAssembly.Global({value: "f64"}).value, 0)
}

function test_linking() {
    const tab = new WebAssembly.Table({element: "anyfunc", initial: 2})
    const mem = new WebAssembly.Memory({initial: 1})
    const glob = new WebAssembly.Global({value: "i32", mutable: true}, 1)
    const f = () => 5
    const env = {tab, mem, glob, f}
    const link = new WebAssembly.Module(linkBytes)
    const e = new WebAssembly.Instance(link, {env}).exports
    assert(e.tab === tab)
    assert(e.mem === mem)
    assert(e.glob === glob)
    // an imported JS function is exported as a wrapper
    assert(e.f !== f)
    assert(e.f(), 5)
    assert(e.f.name, "0")
    assert(tab.get(0), e.f)
    tab.set(1, tab.get(0))
    assert(e.call(1), 5)
    tab.set(1, null)
    const again = new WebAssembly.Instance(link, {env: {...env, f: e.f}})
    assert(again.exports.f, e.f)
    assert(e.call(0), 5)
    e.inc()
    assert(glob.value, 2)
    glob.value = 10
    e.inc()
    assert(glob.value, 11)
    e.store(3, 99)
    assert(new Uint8Array(mem.buffer)[3], 99)
    assertThrows(WebAssembly.RuntimeError, () => e.call(1))
    assertThrows(WebAssembly.RuntimeError, () => e.call(2))
    // a function from another instance, in a table it didn't create
    const m = new WebAssembly.Module(sevenBytes)
    tab.set(1, new WebAssembly.Instance(m).exports.seven)
    gc()
    assert(e.call(1), 7)
    // the start function traps after the elements segment was applied
    assertThrows(WebAssembly.RuntimeError,
                 () => new WebAssembly.Instance(new WebAssembly.Module(startBytes),
                                                {env: {tab}}))
    gc()
    assert(e.call(0), 7)
    assert(tab.get(0)(), 7)
    // a maximum of 65536 pages is not the same as no maximum
    const max = new WebAssembly.Module(maxBytes)
    const full = new WebAssembly.Memory({initial: 1, maximum: 65536})
    new WebAssembly.Instance(max, {env: {mem: full}})
    assertThrows(WebAssembly.LinkError,
                 () => new WebAssembly.Instance(max, {env: {mem}}))
    // nor is a maximum of 2**32 - 1 elements
    const maxTable = new WebAssembly.Module(maxTableBytes)
    const big = new WebAssembly.Table({element: "anyfunc", initial: 1,
                                       maximum: 2 ** 32 - 1})
    new WebAssembly.Instance(maxTable, {env: {tab: big}})
    assertThrows(WebAssembly.LinkError,
                 () => new WebAssembly.Instance(maxTable, {env: {tab}}))
}

function test_link_messages() {
    // (module (import <mod> <name> (func)))
    const module = (mod, name) => new WebAssembly.Module(Uint8Array.from([
        0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00,
        0x01, 0x04, 0x01, 0x60, 0x00, 0x00,
        0x02, mod.length + name.length + 5, 0x01,
        mod.length, ...mod, name.length, ...name, 0x00, 0x00,
    ]))
    const message = (m, imports) => {
        try {
            new WebAssembly.Instance(m, imports)
        } catch (e) {
            return e.message
        }
    }
    // "a\0b" and "\x1B[1m\u00E9"
    let m = module([0x61, 0x00, 0x62], [0x1B, 0x5B, 0x31, 0x6D, 0xC3, 0xA9])
    assert(message(m, {}), "import module 'a\\x00b' is not an object")
    assert(message(m, {"a\0b": {}}),
           "import 'a\\x00b.\\x1B[1m\u00E9' must be a function")
    const seven = new WebAssembly.Module(sevenBytes)
    const f = new WebAssembly.Instance(seven).exports.seven
    assert(message(m, {"a\0b": {"\x1B[1m\u00E9": f}}),
           "incompatible import type for a\\x00b.\\x1B[1m\u00E9")
    // a long name is not cut in the middle of a character
    m = module([0x6D], Array(40).fill([0xC3, 0xA9]).flat())
    let msg = message(m, {m: {}})
    let n = /^import 'm\.(\u00E9+)' must be a function$/.exec(msg)[1].length
    assert(n < 40)
    msg = message(m, {m: {["\u00E9".repeat(40)]: f}})
    n = /^incompatible import type for m\.(\u00E9+)$/.exec(msg)[1].length
    assert(n < 40)
}

function test_reentry() {
    const m = new WebAssembly.Module(jsBytes)
    let e
    e = new WebAssembly.Instance(m, {env: {f: n => n > 0 ? e.call(n - 1) + 1 : 0}}).exports
    // not deeper: a level takes 200 KiB of the 1 MiB stack in an
    // unoptimized clang ASan build
    assert(e.call(2), 2)
    assertThrows(RangeError, () => e.call(1e6))
    const f = new WebAssembly.Instance(m, {env: {f: e.call}}).exports
    assert(f.call(2), 2)
}

function test_multi_value() {
    let ret = [5, 6n]
    const e = new WebAssembly.Instance(new WebAssembly.Module(multiBytes),
                                       {env: {pair: () => ret}}).exports
    let r = e.swap(1, 2n)
    assert(Array.isArray(r))
    assert(r.length, 2)
    assert(r[0], 2n)
    assert(r[1], 1)
    assert(e.block(), 7)
    r = e.viaHost(0)
    assert(r[0], 5)
    assert(r[1], 6n)
    ret = (function*() { yield 7; yield 8n })()
    r = e.viaHost(0)
    assert(r[0], 7)
    assert(r[1], 8n)
    ret = [1]
    assertThrows(TypeError, () => e.viaHost(0))
    ret = [1, 2n, 3]
    assertThrows(TypeError, () => e.viaHost(0))
    ret = [1, 2]
    assertThrows(TypeError, () => e.viaHost(0))
    ret = 42
    assertThrows(TypeError, () => e.viaHost(0))
}

function test_bulk_memory() {
    const tab = new WebAssembly.Table({element: "anyfunc", initial: 4})
    let e = new WebAssembly.Instance(new WebAssembly.Module(bulkBytes),
                                     {env: {tab}}).exports
    const u8 = new Uint8Array(e.mem.buffer)
    // passive segments aren't written at instantiation
    assert(u8[0], 0)
    e.init(10, 1, 3)
    assert(String.fromCharCode(...u8.subarray(10, 13)), "ell")
    assertThrows(WebAssembly.RuntimeError, () => e.init(0, 3, 3))
    assertThrows(WebAssembly.RuntimeError, () => e.init(65535, 0, 2))
    e.copy(11, 10, 3)
    assert(String.fromCharCode(...u8.subarray(10, 14)), "eell")
    e.copy(10, 11, 3)
    assert(String.fromCharCode(...u8.subarray(10, 14)), "elll")
    assertThrows(WebAssembly.RuntimeError, () => e.copy(65535, 0, 2))
    e.fill(20, 0x1FF, 3)
    assert(u8.subarray(19, 24).join(), "0,255,255,255,0")
    assertThrows(WebAssembly.RuntimeError, () => e.fill(65536, 0, 1))
    e.fill(65536, 0, 0)
    e.dropData()
    e.dropData()
    e.init(0, 0, 0)
    assertThrows(WebAssembly.RuntimeError, () => e.init(0, 0, 1))
    assert(tab.get(0), null)
    e.tableInit(1, 0, 2)
    assert(tab.get(1)(), 7)
    assert(tab.get(2)(), 8)
    assertThrows(WebAssembly.RuntimeError, () => e.tableInit(3, 0, 2))
    e.tableCopy(0, 1, 2)
    assert(tab.get(0)(), 7)
    assert(tab.get(1)(), 8)
    assertThrows(WebAssembly.RuntimeError, () => e.tableCopy(3, 0, 2))
    e.dropElem()
    assertThrows(WebAssembly.RuntimeError, () => e.tableInit(0, 0, 1))
    // the table keeps the instance of the functions that table.init put there alive
    e = new WebAssembly.Instance(new WebAssembly.Module(bulkBytes), {env: {tab}}).exports
    e.tableInit(3, 1, 1)
    e = null
    gc()
    assert(tab.get(3)(), 8)
}

function test_segments() {
    // segments are written in order until one doesn't fit
    const mem = new WebAssembly.Memory({initial: 1})
    const m = new WebAssembly.Module(segmentsBytes)
    assertThrows(WebAssembly.RuntimeError, () => new WebAssembly.Instance(m, {env: {mem}}))
    assert(new Uint8Array(mem.buffer)[0], 97)
}

// Only the most used constants of a function get a frame slot.
function test_constants() {
    // (func (export "f") (result i32 i64)
    //   (i32.const 0) (i32.const 1) i32.add ... (i32.const 40) i32.add
    //   (i64.const 0) (i64.const 0x800000000) i64.add ...
    //   (i64.const 0x14000000000) i64.add)
    const code = [0x00, 0x41, 0x00]
    for (let i = 1; i <= 40; i++)
        code.push(0x41, i, 0x6A)
    code.push(0x42, 0x00)
    for (let i = 1; i <= 40; i++)
        code.push(0x42, 0x80, 0x80, 0x80, 0x80, 0x80, i, 0x7C)
    code.push(0x0B)
    const leb = n => [n & 0x7F | 0x80, n >> 7]
    const bytes = Uint8Array.from([
        0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00,
        0x01, 0x06, 0x01, 0x60, 0x00, 0x02, 0x7F, 0x7E,
        0x03, 0x02, 0x01, 0x00,
        0x07, 0x05, 0x01, 0x01, 0x66, 0x00, 0x00,
        0x0A, ...leb(code.length + 3), 0x01, ...leb(code.length), ...code,
    ])
    const {f} = new WebAssembly.Instance(new WebAssembly.Module(bytes)).exports
    const r = f()
    assert(r[0], 820)
    assert(r[1], 820n << 35n)
}

async function test_cycles() {
    // instances, tables and functions referring to each other
    const refs = []
    ;(function() {
        for (let n = 0; n < 10; n++) {
            const tab = new WebAssembly.Table({element: "anyfunc", initial: 2})
            const mem = new WebAssembly.Memory({initial: 1})
            const glob = new WebAssembly.Global({value: "i32", mutable: true})
            const env = {tab, mem, glob, f: () => env}
            const i = new WebAssembly.Instance(new WebAssembly.Module(linkBytes), {env})
            const s = new WebAssembly.Instance(new WebAssembly.Module(sevenBytes))
            tab.set(0, s.exports.seven)
            tab.set(1, i.exports.call)
            env.self = i
            for (const o of [i, s, tab, mem, mem.buffer, glob, i.exports.call])
                refs.push(new WeakRef(o))
        }
    })()
    await 0 // WeakRef targets stay alive until the end of the job
    gc()
    assert(refs.filter(r => r.deref()).length, 0)
}

function test_reference_types() {
    let cleared = []
    const env = {
        host: x => x,
        clear() {
            // the wasm operand stack has the only reference
            e.ext.set(0, null)
            gc()
            cleared.push(e.ext.get(0))
        },
    }
    let e = new WebAssembly.Instance(new WebAssembly.Module(refsBytes), {env}).exports
    const o = {}
    for (const v of [o, "str", 42, 1n, undefined, Symbol.iterator, true])
        assert(e.roundtrip(v) === v)
    assert(e.roundtrip(null), null)
    assert(e.isNull(null), 1)
    assert(e.isNull(undefined), 0)
    assert(e.isNull(0), 0)
    assert(e.ext instanceof WebAssembly.Table)
    assert(e.ext.length, 2)
    assert(e.get(0), null)
    e.set(1, o)
    assert(e.get(1) === o)
    assert(e.ext.get(1) === o)
    e.ext.set(0, "x".repeat(32))
    assert(e.get(0), "x".repeat(32))
    // a missing externref is undefined, not null
    e.ext.set(0)
    assert(e.ext.get(0), undefined)
    assert(e.grow({}, 3), 2)
    assert(e.size(), 5)
    assert(e.get(4) === e.get(2))
    e.fill(1, "y", 4)
    assert(e.ext.get(4), "y")
    assertThrows(WebAssembly.RuntimeError, () => e.fill(4, "z", 2))
    assert(e.ext.grow(1, 7), 5)
    assert(e.get(5), 7)
    assert(e.pick(o, 1, 1) === o)
    assert(e.pick(o, 1, 0), 1)
    // the table and global live on after the wasm frame that read from them
    e.ext.set(0, "z".repeat(32))
    assert(e.getAndClear(0), "z".repeat(32))
    e.ext.set(0, {key: 1})
    assert(e.getAndClear(0).key, 1)
    assert(cleared.join(), ",")
    assert(e.g.value, null)
    e.setGlobal(o)
    assert(e.g.value === o)
    e.g.value = "s"
    assert(e.g.value, "s")
    assert(e.gf.value, e.seven)
    assert(e.gf.value(), 7)
    e.gf.value = null
    assert(e.gf.value, null)
    assertThrows(TypeError, () => { e.gf.value = () => 7 })
    assertThrows(WebAssembly.RuntimeError, () => e.callFn(0))
    e.putFunc(0)
    assert(e.callFn(0), 7)
    assert(e.fn.get(0), e.seven)
    assertThrows(TypeError, () => e.fn.set(1, () => 7))
    const tab = new WebAssembly.Table({element: "externref", initial: 2})
    assert(tab.get(0), undefined)
    const tab2 = new WebAssembly.Table({element: "externref", initial: 2}, null)
    assert(tab2.get(0), null)
    tab2.set(0, o)
    assert(tab2.grow(2, "s"), 2)
    assert(tab2.get(3), "s")
    const g = new WebAssembly.Global({value: "externref", mutable: true})
    assert(g.value, undefined)
    const g2 = new WebAssembly.Global({value: "externref"}, o)
    assert(g2.value === o)
    const g3 = new WebAssembly.Global({value: "anyfunc", mutable: true}, e.seven)
    assert(g3.value(), 7)
    const g4 = new WebAssembly.Global({value: "funcref"})
    assert(g4.value, null)
    assertThrows(TypeError, () => new WebAssembly.Global({value: "funcref"}, {}))
    // a funcref global import that is not a function fails to link
    const m = new WebAssembly.Module(funcGlobalBytes)
    const link = g => new WebAssembly.Instance(m, {env: {g}}).exports.g
    for (const g of [1, "s", {}, () => 7, undefined])
        assertThrows(WebAssembly.LinkError, () => link(g))
    assert(link(null).value, null)
    assert(link(e.seven).value, e.seven)
    assert(link(g4) === g4)
}

// Refs on the wasm stack aren't counted. A reference that is given up
// must not free a ref that is still on the stack.
function test_stack_refs() {
    const table = new WebAssembly.Table({element: "anyfunc", initial: 2})
    let n, make, hook
    const instantiate = (bytes, env) =>
        new WebAssembly.Instance(new WebAssembly.Module(bytes), {env}).exports
    const use = o => assert(typeof o.n, "number")
    const env = {table, use, make: () => make(), hook: () => hook()}
    const {keep, pass, first, call, rec, outer} = instantiate(stackBytes, env)
    // only a local holds the first of these
    n = 0
    make = () => ({n: n++})
    assert(keep().n, 0)
    // or an operand, from the moment that a host function returns it
    pass(1000)
    n = 0
    make = () => "x" + n++
    assert(keep(), "x0")
    // an argument, while the conversion of the next one runs wasm code
    assert(first("y", {valueOf() { keep(); return 0 }}), "y")
    // a function that takes itself out of the table, nothing else refers
    // to its instance
    instantiate(selfBytes, env)
    assert(call(), 42)
    assert(table.get(0), null)
    // likewise for an imported function
    const h = () => {
        table.set(0, null)
        for (let i = 0; i < 1000; i++) {
            table.set(1, rec)
            table.set(1, null)
        }
        return 43
    }
    instantiate(hostBytes, {table, h})
    assert(call(), 43)
    // the stack moves when a host function runs code that makes it grow
    hook = () => assert(rec(10000), 10000)
    assert(outer(35), 42)
}

async function test_reference_cycles() {
    const refs = []
    ;(function() {
        // tables and globals of refs to objects that refer back to them
        for (let n = 0; n < 10; n++) {
            const env = {host: x => x, clear() {}}
            const i = new WebAssembly.Instance(new WebAssembly.Module(refsBytes), {env})
            const o = {i}
            i.exports.set(0, o)
            i.exports.setGlobal(o)
            i.exports.putFunc(1)
            const tab = new WebAssembly.Table({element: "externref", initial: 1})
            const glob = new WebAssembly.Global({value: "externref", mutable: true})
            const p = {tab, glob}
            tab.set(0, p)
            glob.value = p
            const fns = new WebAssembly.Table({element: "anyfunc", initial: 1})
            fns.set(0, i.exports.seven)
            o.fns = fns
            for (const x of [i, o, tab, glob, p, fns])
                refs.push(new WeakRef(x))
        }
    })()
    // funcrefs keep their instance alive
    let keep
    ;(function() {
        const env = {host: x => x, clear() {}}
        const i = new WebAssembly.Instance(new WebAssembly.Module(refsBytes), {env})
        keep = new WebAssembly.Global({value: "anyfunc", mutable: true}, i.exports.seven)
        refs.push(new WeakRef(i))
    })()
    await 0 // WeakRef targets stay alive until the end of the job
    gc()
    assert(refs.filter(r => r.deref()).length, 1)
    assert(keep.value(), 7)
    keep = null
    await 0
    gc()
    assert(refs.filter(r => r.deref()).length, 0)
}

async function test_async() {
    const m = await WebAssembly.compile(sevenBytes)
    assert(m instanceof WebAssembly.Module)
    let r = await WebAssembly.instantiate(sevenBytes)
    assert(r.module instanceof WebAssembly.Module)
    assert(r.instance.exports.seven(), 7)
    r = await WebAssembly.instantiate(m)
    assert(r instanceof WebAssembly.Instance)
    let err
    await WebAssembly.compile(mainBytes.subarray(0, 40)).catch(e => { err = e })
    assert(err instanceof WebAssembly.CompileError)
    err = undefined
    await WebAssembly.instantiate(mainBytes).catch(e => { err = e })
    assert(err instanceof TypeError)
    err = undefined
    await WebAssembly.instantiate(mainBytes, {env: {}}).catch(e => { err = e })
    assert(err instanceof WebAssembly.LinkError)
    err = undefined
    await WebAssembly.compile(42).catch(e => { err = e })
    assert(err instanceof TypeError)
}

// WebAssembly is optional, embedders have to enable it
if (typeof WebAssembly !== "undefined") {
    test_namespace()
    test_validate()
    test_module()
    test_instance()
    test_memory()
    test_table()
    test_global()
    test_linking()
    test_link_messages()
    test_reentry()
    test_multi_value()
    test_bulk_memory()
    test_segments()
    test_constants()
    test_reference_types()
    test_stack_refs()
    await test_cycles()
    await test_reference_cycles()
    await test_async()
}
