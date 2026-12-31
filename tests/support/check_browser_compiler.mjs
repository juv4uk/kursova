// Перевірка компілятора в браузері: kcc, зібраний у wasm32, на кожному файлі дає той самий
// результат, що й рідний kcc — однаковий модуль або однакову помилку.
// Імпорти компілятора налаштовано так само, як на сторінці.
import { readFileSync, mkdirSync } from "node:fs";
import { spawnSync } from "node:child_process";
import { basename } from "node:path";

const [compilerPath, nativeKcc, work, ...files] = process.argv.slice(2);
mkdirSync(work, { recursive: true });
const compilerModule = await WebAssembly.compile(readFileSync(compilerPath));

class KccFail extends Error {}

async function compileInWasm(src) {
  let inst = null, failure = null;
  const mem = () => new Uint8Array(inst.exports.memory.buffer);
  const text = (p, n) => new TextDecoder().decode(mem().subarray(p, p + n));
  const imports = {};
  for (const imp of WebAssembly.Module.imports(compilerModule)) {
    imports[imp.module] = imports[imp.module] || {};
    imports[imp.module][imp.name] = () => 8;
  }
  imports.env.kcc_fail = (line, col, p, n) => { failure = { line, col, msg: text(p, n) }; throw new KccFail(); };
  inst = await WebAssembly.instantiate(compilerModule, imports);
  inst.exports._initialize();
  const bytes = new TextEncoder().encode(src);
  const p = inst.exports.kcc_alloc(bytes.length + 1);
  mem().set(bytes, p);
  try {
    inst.exports.kcc_compile(p, bytes.length, 1);
  } catch (e) {
    if (failure) return { error: failure };
    throw e;
  }
  const e = inst.exports;
  return { wasm: Buffer.from(mem().slice(e.kcc_wasm_ptr(), e.kcc_wasm_ptr() + e.kcc_wasm_len())) };
}

let bad = 0;
for (const f of files) {
  const r = await compileInWasm(readFileSync(f, "utf8"));
  const out = `${work}/${basename(f)}.wasm`;
  const n = spawnSync(nativeKcc, [f, "-o", out], { encoding: "utf8" });
  if (r.error) {
    const want = `${r.error.line}:${r.error.col}: помилка: ${r.error.msg}`;
    if (n.status === 0 || !n.stderr.includes(want)) {
      console.error(`${f}: помилки різняться\n  wasm: ${want}\n  рідний: ${n.stderr.trim()}`);
      bad++;
    }
  } else if (n.status !== 0 || !readFileSync(out).equals(r.wasm)) {
    console.error(`${f}: модулі різняться (рідний: ${n.status === 0 ? "інший модуль" : n.stderr.trim()})`);
    bad++;
  } else {
    console.log(`OK ${basename(f)} (${r.wasm.length} Б)`);
  }
}
process.exit(bad ? 1 : 0);
