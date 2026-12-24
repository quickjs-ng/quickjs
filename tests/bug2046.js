import * as os from "qjs:os"

const {parent} = os.Worker
if (parent) {
    // big enough to trigger a gc cycle in the receiver
    parent.postMessage(Array.from({length: 1e4}, () => ({})))
} else {
    // only reachable through itself
    const w = new os.Worker("./bug2046.js")
    w.self = w
    w.onmessage = () => {}
}
