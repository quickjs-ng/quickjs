/*---
flags: [qjs:set-interrupt-handler]
negative:
  phase: runtime
  type: InternalError
---*/
var x = 2n**200000n - 1n, y = 2n**100000n - 1n, z;
for (;;) z = x / y;
