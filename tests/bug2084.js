import {Worker} from "qjs:os"
const {parent} = Worker
if (parent) {
    parent.onmessage = ({data}) => parent.postMessage(data)
} else {
    const sab = new SharedArrayBuffer(42)
    const w = new Worker(__filename)
    w.onmessage = ({data}) => {
        sab.constructor = {[Symbol.species]: function() { return data }}
        sab.slice(1, 7) // should be ASan-clean
        w.onmessage = null
    }
    w.postMessage(sab)
}
