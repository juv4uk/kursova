// Міра самозбірки: до якого рядка Stage 1 приймає власний self/kcc.cpp.
//
// Stage 1 (self/kcc.cpp, зібраний Stage 0 у kcc-stage1.wasm) читає джерело з
// вводу й пише .wasm на вивід. Поки він не приймає весь self/kcc.cpp, вивід
// обривається текстом помилки "self: рядок N: …". Число N — це і є поточна
// стіна самозбірки. Воно може лише зростати: менше за базове — регресія, і
// тест падає. Коли Stage 1 збере весь файл (код 0 і повний .wasm), друкуємо
// SELF-COMPILE-OK і тест проходить.
import { readFileSync, existsSync, mkdtempSync, rmSync, appendFileSync } from "node:fs";
import { spawnSync } from "node:child_process";
import { tmpdir } from "node:os";
import { join } from "node:path";

function reportProgress(message) {
  console.log(message);
  const summaryPath = process.env.GITHUB_STEP_SUMMARY;
  if (summaryPath) {
    appendFileSync(summaryPath, `\n### Самозбірка Stage 1\n\n${message}\n`, "utf8");
  }
}

const [kcc, source, baselinePath, runner] = process.argv.slice(2);
if (!kcc || !source || !baselinePath || !runner) {
  console.error("вжиток: check_self_progress.mjs <kcc stage 0> <self/kcc.cpp> <база.txt> <run_wasm.mjs>");
  process.exit(2);
}

const baselineText = readFileSync(baselinePath, "utf8");
const baselineMatch = baselineText.match(/^\s*line\s*=\s*(\d+)/m);
if (!baselineMatch) {
  console.error(`FAIL: у ${baselinePath} немає рядка "line=N"`);
  process.exit(1);
}
const baseline = Number(baselineMatch[1]);

// Stage 1 збирає сам Stage 0 — так само, як у run_stage1.cmake, бо ціль
// kcc-stage1 не входить у збірку за замовчуванням і до ctest її може ще не бути.
const work = mkdtempSync(join(tmpdir(), "kcc-self-progress-"));
const stage1 = join(work, "kcc-stage1.wasm");
const built = spawnSync(kcc, [source, "-o", stage1], { maxBuffer: 64 * 1024 * 1024 });
if (built.status !== 0 || !existsSync(stage1)) {
  console.error(`FAIL: Stage 0 не зібрав ${source}: код ${built.status}`);
  console.error((built.stderr || Buffer.alloc(0)).toString("utf8"));
  rmSync(work, { recursive: true, force: true });
  process.exit(1);
}
const r = spawnSync(process.execPath, [runner, stage1], {
  input: readFileSync(source),
  maxBuffer: 64 * 1024 * 1024,
});
const out = r.stdout || Buffer.alloc(0);

if (r.status === 0) {
  // Stage 1 прийняв увесь self/kcc.cpp і віддав .wasm: стіни більше немає.
  if (out.length < 8 || out.readUInt32LE(0) !== 0x6d736100) {
    console.error(`FAIL: Stage 1 завершився з кодом 0, але вивід не .wasm (${out.length} Б)`);
    rmSync(work, { recursive: true, force: true });
    process.exit(1);
  }
  reportProgress(`SELF-COMPILE-OK: Stage 1 зібрав self/kcc.cpp (${out.length} Б .wasm)`);
  rmSync(work, { recursive: true, force: true });
  process.exit(0);
}

// Останнє "self: рядок N" у виводі — та сама діагностика Stage 1.
const marker = Buffer.from("self: рядок ", "utf8");
let at = -1;
let from = 0;
for (;;) {
  const i = out.indexOf(marker, from);
  if (i < 0) break;
  // Маркер може трапитись і в тексті самої помилки (Stage 1 друкує текст
  // токена в лапках: "(біля 'self: рядок ')" для рядкового літерала), тож
  // беремо лише ті входження, за якими справді йде число.
  const after = i + marker.length;
  if (after < out.length && out[after] >= 0x30 && out[after] <= 0x39) at = i;
  from = i + marker.length;
}
if (at < 0) {
  const tail = out.slice(Math.max(0, out.length - 300)).toString("utf8");
  const stderr = (r.stderr || Buffer.alloc(0)).toString("utf8");
  const stderrTail = stderr.slice(Math.max(0, stderr.length - 2000));
  const spawnError = r.error ? String(r.error) : "none";
  const signal = r.signal || "none";
  console.error(
    `FAIL: Stage 1 спинився з кодом ${r.status}, signal=${signal}, spawnError=${spawnError}, ` +
    `але рядка "self: рядок N" у stdout немає.\nstdout:\n${tail}\nstderr:\n${stderrTail}`
  );
  rmSync(work, { recursive: true, force: true });
  process.exit(1);
}
let end = at + marker.length;
let digits = "";
while (end < out.length && out[end] >= 0x30 && out[end] <= 0x39) {
  digits += String.fromCharCode(out[end]);
  end++;
}
const line = Number(digits);
if (!digits || !Number.isFinite(line)) {
  console.error("FAIL: не вдалося прочитати номер рядка з діагностики Stage 1");
  rmSync(work, { recursive: true, force: true });
  process.exit(1);
}
const message = out.slice(end, Math.min(out.length, end + 200)).toString("utf8").split("\n")[0].replace(/^: /, "");
reportProgress(`SELF-PROGRESS: Stage 1 спиняється на рядку ${line} з ${baseline} (${message})`);
rmSync(work, { recursive: true, force: true });
if (line < baseline) {
  console.error(`FAIL: регресія самозбірки — Stage 1 приймає лише до рядка ${line}, а база ${baseline}`);
  process.exit(1);
}
if (line > baseline) {
  console.log(`ПРОГРЕС: рядок ${line} > бази ${baseline}; онови ${baselinePath} (line=${line})`);
}
process.exit(0);
