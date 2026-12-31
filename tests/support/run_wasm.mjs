// Запуск модуля, згенерованого kcc, під node. Імпорти — ті самі, що на сторінці.
// Вивід програми — у stdout, код виходу — те, що повернула main (як у рідної
// програми). Помилка часу виконання: повідомлення в stderr, код 134.
// Звіт про купу (витоки) — у stderr, щоб stdout збігався з еталоном.
import { readFileSync } from "node:fs";

const RUNTIME_ERRORS = {
  1: "цикл крутиться надто довго (скінчилось паливо)",
  2: "переповнення стека (надто глибока рекурсія)",
  3: "розіменування nullptr",
  4: "подвійне звільнення: delete вже звільненого блоку",
  5: "delete адреси, яку не повертав new",
  6: "delete і delete[] не в парі з new і new[]",
  7: "від'ємний розмір масиву в new[]",
  8: "скінчилася пам'ять",
};

class RuntimeError extends Error {}
class ExitRequest extends Error {}  // exit(code): програма завершилась сама

const bytes = readFileSync(process.argv[2]);
const mod = await WebAssembly.compile(bytes);
const out = [];
const enc = new TextEncoder();
const put = (s) => { for (const b of enc.encode(s)) out.push(b); };
let input = null, inPos = 0;  // stdin читаємо лише тоді, коли програма кличе getchar
const known = {
  putchar: (c) => { out.push(c & 255); return c; },
  getchar: () => {
    if (input === null) input = readFileSync(0);
    return inPos < input.length ? input[inPos++] : -1;
  },
  print_i32: (v) => put(String(v)),
  print_bool: (v) => put(v ? "true" : "false"),
  kcc_runtime_error: (code) => { throw new RuntimeError(RUNTIME_ERRORS[code] || "помилка " + code); },
  exit: (code) => { const e = new ExitRequest("exit"); e.code = code; throw e; },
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
  if (e instanceof ExitRequest) {
    process.stdout.write(Buffer.from(out));
    process.exit(((e.code % 256) + 256) % 256);
  }
  process.stdout.write(Buffer.from(out));
  console.error((e instanceof RuntimeError ? "помилка виконання: " : "пастка: ") + e.message);
  process.exit(134);
}
process.stdout.write(Buffer.from(out));
const x = inst.exports;
if (x.__kcc_heap_live_blocks) {
  const blocks = x.__kcc_heap_live_blocks(), bytesLeft = x.__kcc_heap_live_bytes();
  console.error(`купа: виділень ${x.__kcc_heap_total_allocs()}, не звільнено ${blocks} блоків (${bytesLeft} Б)`);
}
process.exitCode = ((ret % 256) + 256) % 256;
