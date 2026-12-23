const addon = napi(`./test_null.${ext}`)
assert.strictEqual(addon.check(), undefined)
