/*---
flags: [qjs:set-interrupt-handler]
negative:
  phase: runtime
  type: InternalError
---*/
var x = 2n**65536n - 1n, y;
for (;;) y = x * x;
