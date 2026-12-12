/*---
flags: [qjs:set-interrupt-handler]
negative:
  phase: runtime
  type: InternalError
---*/
var s = "9".repeat(60000), y;
for (;;) y = BigInt(s);
