const addon = napi(`./test_register.${ext}`)
assert.strictEqual(addon.answer, 42)

// the constructor function only runs the first time
assert.throws(() => napi(`./test_register.${ext}`), /did not self-register/)
