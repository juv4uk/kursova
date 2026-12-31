// Запуск модуля, згенерованого kcc, під node. Імпорти — ті самі, що на сторінці.
import { readFileSync } from "node:fs";

const bytes = readFileSync(process.argv[2]);
const mod = await WebAssembly.compile(bytes);
const out = [];
const enc = new TextEncoder();
const put = (s) => { for (const b of enc.encode(s)) out.push(b); };
const known = {
  putchar: (c) => { out.push(c & 255); return c; },
  print_i32: (v) => put(String(v)),
  print_bool: (v) => put(v ? "true" : "false"),
};
const env = {};
for (const imp of WebAssembly.Module.imports(mod)) {
  if (imp.module !== "env" || !(imp.name in known)) {
    console.error(`невідомий імпорт ${imp.module}.${imp.name}`);
    process.exit(125);
  }
  env[imp.name] = known[imp.name];
}
const inst = await WebAssembly.instantiate(mod, { env });
let ret;
try {
  ret = inst.exports.main();
} catch (e) {
  process.stdout.write(Buffer.from(out));
  console.error("пастка:", e.message);
  process.exit(134);
}
process.stdout.write(Buffer.from(out));
process.exitCode = ((ret % 256) + 256) % 256;
