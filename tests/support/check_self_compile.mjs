// Ланцюг самозбірки: Stage 0 -> Stage 1 -> Stage 2 -> Stage 3.
//
//   Stage 0 (kcc на C++) збирає self/kcc.cpp у kcc-stage1.wasm;
//   Stage 1 (той .wasm) збирає той самий self/kcc.cpp у kcc-stage2.wasm;
//   Stage 2 збирає його ж у kcc-stage3.wasm;
//   Stage 2 і Stage 3 мусять збігтися байт у байт (нерухома точка).
//
// Самозбірку досягнуто (31.12.2026), тож поблажливого шляху більше немає:
// якщо Stage 1 не збирає self/kcc.cpp, це FAIL. Тест проходить ланцюг до
// Stage 3 і вимагає Stage 2 == Stage 3 байт у байт.
import { readFileSync, existsSync, readdirSync, mkdtempSync, rmSync, appendFileSync } from "node:fs";
import { spawnSync } from "node:child_process";
import { tmpdir } from "node:os";
import { join } from "node:path";

function report(message) {
  console.log(message);
  const summaryPath = process.env.GITHUB_STEP_SUMMARY;
  if (summaryPath) {
    appendFileSync(summaryPath, `\n### Ланцюг самозбірки\n\n${message}\n`, "utf8");
  }
}

const [kcc, source, runner, hello, stage1Tests] = process.argv.slice(2);
if (!kcc || !source || !runner) {
  console.error("вжиток: check_self_compile.mjs <kcc stage 0> <self/kcc.cpp> <run_wasm.mjs> [hello.cpp] [тека tests/stage1]");
  process.exit(2);
}

const work = mkdtempSync(join(tmpdir(), "kcc-self-compile-"));
const cleanup = () => rmSync(work, { recursive: true, force: true });
const sourceText = readFileSync(source);

function build(compiler, input, out) {
  // compiler - або шлях до рідного kcc (Stage 0), або шлях до .wasm (Stage 1/2).
  if (compiler.endsWith(".wasm")) {
    const r = spawnSync(process.execPath, [runner, compiler], { input, maxBuffer: 64 * 1024 * 1024 });
    if (r.status === 0 && r.stdout) {
      // stdout — .wasm; записуємо через обгортку нижче
      return { status: 0, out: r.stdout };
    }
    return { status: r.status, out: r.stdout || Buffer.alloc(0), stderr: (r.stderr || Buffer.alloc(0)).toString("utf8") };
  }
  const r = spawnSync(compiler, ["-", "-o", out], { input, maxBuffer: 64 * 1024 * 1024 });
  return { status: r.status, stderr: (r.stderr || Buffer.alloc(0)).toString("utf8") };
}

function describeFailure(bytes) {
  const text = bytes.slice(Math.max(0, bytes.length - 400)).toString("utf8");
  const at = text.lastIndexOf("self:");
  return at >= 0 ? text.slice(at).trim().split("\n")[0] : "вивід без діагностики Stage 1";
}

// Stage 0 -> Stage 1
const stage1 = join(work, "kcc-stage1.wasm");
const s0 = spawnSync(kcc, [source, "-o", stage1], { maxBuffer: 64 * 1024 * 1024 });
if (s0.status !== 0 || !existsSync(stage1)) {
  console.error(`FAIL: Stage 0 не зібрав ${source} (код ${s0.status})`);
  console.error((s0.stderr || Buffer.alloc(0)).toString("utf8"));
  cleanup();
  process.exit(1);
}

// Stage 1 -> Stage 2
const r1 = spawnSync(process.execPath, [runner, stage1], { input: sourceText, maxBuffer: 64 * 1024 * 1024 });
if (r1.status !== 0) {
  console.error(`FAIL: Stage 1 не збирає self/kcc.cpp (код ${r1.status}): ${describeFailure(r1.stdout || Buffer.alloc(0))}`);
  cleanup();
  process.exit(1);
}
const stage2Bytes = r1.stdout || Buffer.alloc(0);
if (stage2Bytes.length < 8 || stage2Bytes.readUInt32LE(0) !== 0x6d736100) {
  console.error(`FAIL: Stage 1 завершився з кодом 0, але вивід не .wasm (${stage2Bytes.length} Б)`);
  cleanup();
  process.exit(1);
}
report(`Stage 1 зібрав self/kcc.cpp у Stage 2 (${stage2Bytes.length} Б)`);
const stage2 = join(work, "kcc-stage2.wasm");
const fs = await import("node:fs");
fs.writeFileSync(stage2, stage2Bytes);

// Stage 2 -> Stage 3
const r2 = spawnSync(process.execPath, [runner, stage2], { input: sourceText, maxBuffer: 64 * 1024 * 1024 });
if (r2.status !== 0) {
  console.error(`FAIL: Stage 2 не зібрав self/kcc.cpp (код ${r2.status}): ${describeFailure(r2.stdout || Buffer.alloc(0))}`);
  cleanup();
  process.exit(1);
}
const stage3Bytes = r2.stdout || Buffer.alloc(0);
if (!stage2Bytes.equals(stage3Bytes)) {
  console.error(`FAIL: Stage 2 (${stage2Bytes.length} Б) і Stage 3 (${stage3Bytes.length} Б) різні`);
  cleanup();
  process.exit(1);
}

// Поведінкова звірка: Stage 2 і Stage 0 на hello.cpp дають однаковий вивід.
if (hello && existsSync(hello)) {
  const helloText = readFileSync(hello);
  const run = (wasm) => {
    const r = spawnSync(process.execPath, [runner, wasm], { input: helloText, maxBuffer: 64 * 1024 * 1024 });
    return { status: r.status, out: r.stdout || Buffer.alloc(0) };
  };
  const h0 = join(work, "hello-stage0.wasm");
  const b0 = spawnSync(kcc, [hello, "-o", h0], { maxBuffer: 64 * 1024 * 1024 });
  if (b0.status !== 0) {
    console.error(`FAIL: Stage 0 не зібрав ${hello}`);
    cleanup();
    process.exit(1);
  }
  const r0 = run(h0);
  const h2 = join(work, "hello-stage2.wasm");
  const c2 = spawnSync(process.execPath, [runner, stage2], { input: helloText, maxBuffer: 64 * 1024 * 1024 });
  if (c2.status !== 0) {
    console.error(`FAIL: Stage 2 не зібрав hello.cpp (код ${c2.status}): ${describeFailure(c2.stdout || Buffer.alloc(0))}`);
    cleanup();
    process.exit(1);
  }
  fs.writeFileSync(h2, c2.stdout || Buffer.alloc(0));
  const r2h = run(h2);
  if (r0.status !== r2h.status || !r0.out.equals(r2h.out)) {
    console.error(`FAIL: hello.cpp: Stage 0 (код ${r0.status}) і Stage 2 (код ${r2h.status}) різні`);
    cleanup();
    process.exit(1);
  }
}

// Корпус: самозібраний Stage 2 мусить так само, як Stage 1, збирати всі тести
// Stage 1 — позитивні байт у байт, негативні з тією самою діагностикою.
if (stage1Tests && existsSync(stage1Tests)) {
  const compileWith = (compiler, input) => {
    const r = spawnSync(process.execPath, [runner, compiler], { input, maxBuffer: 64 * 1024 * 1024 });
    return { status: r.status, out: r.stdout || Buffer.alloc(0) };
  };
  const files = readdirSync(stage1Tests).filter((f) => f.endsWith(".cpp")).sort();
  let positive = 0;
  let negative = 0;
  for (const name of files) {
    const input = readFileSync(join(stage1Tests, name));
    const a = compileWith(stage1, input);
    const b = compileWith(stage2, input);
    const runtimeError = /^\\/\\/\\s*stage1-runtime-error:/m.test(input.toString("utf8"));
    if (name.startsWith("error_") && !runtimeError) {
      if (a.status === 0 || b.status === 0 || !a.out.equals(b.out)) {
        console.error(`FAIL: ${name}: Stage 1 (код ${a.status}) і Stage 2 (код ${b.status}) розійшлися`);
        cleanup();
        process.exit(1);
      }
      negative++;
      continue;
    }
    if (a.status !== 0 || b.status !== 0) {
      console.error(`FAIL: ${name}: не зібрано (Stage 1 код ${a.status}, Stage 2 код ${b.status})`);
      cleanup();
      process.exit(1);
    }
    if (!a.out.equals(b.out)) {
      console.error(`FAIL: ${name}: .wasm Stage 1 (${a.out.length} Б) і Stage 2 (${b.out.length} Б) різні`);
      cleanup();
      process.exit(1);
    }
    positive++;
  }
  report(`Корпус Stage 1 через Stage 2: ${positive} позитивних байт у байт, ${negative} негативних із тією самою діагностикою`);
}

report(`SELF-COMPILE-OK: Stage 2 == Stage 3 (${stage2Bytes.length} Б, байт у байт)`);
cleanup();
process.exit(0);
