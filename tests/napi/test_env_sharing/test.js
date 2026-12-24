'use strict';

const storeEnv = napi(`./store_env.${ext}`);
const compareEnv = napi(`./compare_env.${ext}`);

// every addon has an env of its own, like in node 12 and newer
assert.strictEqual(compareEnv(storeEnv), false,
                   'N-API environment pointers in two different modules have ' +
                   'different values');
