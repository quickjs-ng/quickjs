import {assert} from "./assert.js"

{
    const source = {
        get x() {
            delete this.y
            return 1
        },
        y: 2,
    }
    const copy = {...source}
    assert(copy.x, 1)
    assert(!Object.hasOwn(copy, "y"))
}

{
    const key = Symbol()
    const source = {
        get x() {
            Object.defineProperty(this, "y", {enumerable: false})
            Object.defineProperty(this, key, {enumerable: true})
        },
        y: 2,
    }
    Object.defineProperty(source, key, {value: 3, configurable: true})
    const { ...rest } = source
    assert(!Object.hasOwn(rest, "y"))
    assert(rest[key], 3)
}

{
    const source = [1, 2]
    const target = {
        set 0(value) {
            source.length = 1
        },
    }
    Object.assign(target, source)
    assert(!Object.hasOwn(target, 1))
}

{
    const source = {x: 1}
    Object.defineProperty(source, "y", {value: 2, configurable: true})
    const target = {
        set x(value) {
            Object.defineProperty(source, "y", {enumerable: true})
        },
    }
    Object.assign(target, source)
    assert(target.y, 2)
}
