/*---
flags: [qjs:set-interrupt-handler]
negative:
  phase: runtime
  type: InternalError
---*/
var y;
for (;;) y = 3n ** 100000n;
