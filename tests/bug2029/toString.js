/*---
flags: [qjs:set-interrupt-handler]
negative:
  phase: runtime
  type: InternalError
---*/
var x = 2n**200000n - 1n, y;
for (;;) y = x.toString();
