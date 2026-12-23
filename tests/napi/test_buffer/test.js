'use strict';
// Flags: --expose-gc

const binding = napi(`./binding.${ext}`);
// buffers are Uint8Arrays, not node Buffers with a utf8 toString()
const text = (buf) => String.fromCharCode(...buf);

assert.strictEqual(text(binding.newBuffer()), binding.theText);
assert.strictEqual(text(binding.newExternalBuffer()), binding.theText);
console.log('gc1');
global.gc();
await null; // finalizers run from a job
assert.strictEqual(binding.getDeleterCallCount(), 1);
assert.strictEqual(text(binding.copyBuffer()), binding.theText);

let buffer = binding.staticBuffer();
assert.strictEqual(binding.bufferHasInstance(buffer), true);
assert.strictEqual(binding.bufferInfo(buffer), true);
buffer = null;
global.gc();
await null;
console.log('gc2');
assert.strictEqual(binding.getDeleterCallCount(), 2);
