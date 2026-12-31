#include "html_page.hpp"

namespace kcc {

namespace {

std::string base64(const std::vector<std::uint8_t>& data) {
    static const char* abc = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);
    std::size_t i = 0;
    for (; i + 2 < data.size(); i += 3) {
        std::uint32_t v = (data[i] << 16) | (data[i + 1] << 8) | data[i + 2];
        out += abc[v >> 18];
        out += abc[(v >> 12) & 63];
        out += abc[(v >> 6) & 63];
        out += abc[v & 63];
    }
    if (i < data.size()) {
        std::uint32_t v = data[i] << 16;
        if (i + 1 < data.size()) v |= data[i + 1] << 8;
        out += abc[v >> 18];
        out += abc[(v >> 12) & 63];
        out += i + 1 < data.size() ? abc[(v >> 6) & 63] : '=';
        out += '=';
    }
    return out;
}

// JSON-рядок, безпечний усередині <script>: '<' пишемо як \u003c.
std::string json_str(std::string_view s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '<': out += "\\u003c"; break;
            case '>': out += "\\u003e"; break;
            case '&': out += "\\u0026"; break;
            default:
                if (c < 0x20) {
                    static const char* hex = "0123456789abcdef";
                    out += "\\u00";
                    out += hex[c >> 4];
                    out += hex[c & 15];
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out + "\"";
}

const char* kPageHead = R"HTML(<!DOCTYPE html>
<html lang="uk">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>kcc — компілятор підмножини C++ у WebAssembly</title>
<style>
  :root { color-scheme: light dark; --bg:#f6f5f1; --fg:#1d1d1b; --muted:#6b6a65; --card:#fff; --line:#d8d6cf; --acc:#2f5d8a; --err:#b3261e; }
  @media (prefers-color-scheme: dark) { :root { --bg:#151514; --fg:#ecebe6; --muted:#9a998f; --card:#1f1f1d; --line:#3a3936; --acc:#7fb0e0; --err:#f2b8b5; } }
  * { box-sizing: border-box; }
  body { margin:0; background:var(--bg); color:var(--fg); font:16px/1.45 system-ui, sans-serif; }
  main { max-width: 820px; margin: 0 auto; padding: 14px; }
  h1 { font-size: 1.15rem; margin: 4px 0 2px; }
  .sub { color: var(--muted); font-size: .9rem; margin-bottom: 12px; }
  .card { background: var(--card); border: 1px solid var(--line); border-radius: 10px; padding: 10px; margin: 10px 0; }
  .card h2 { font-size: .8rem; text-transform: uppercase; letter-spacing: .05em; color: var(--muted); margin: 0 0 6px; }
  textarea, pre { width: 100%; font: 14px/1.4 ui-monospace, Menlo, Consolas, monospace; color: var(--fg); background: transparent; margin: 0; white-space: pre; overflow-x: auto; }
  textarea { min-height: 260px; border: none; resize: vertical; tab-size: 4; outline: none; }
  textarea.small { min-height: 60px; }
  .row { display: flex; gap: 8px; flex-wrap: wrap; align-items: center; }
  button, select { font: inherit; padding: 10px 14px; border-radius: 8px; border: 1px solid var(--line); background: var(--card); color: var(--fg); }
  button.primary { background: var(--acc); border-color: var(--acc); color: var(--bg); font-weight: 600; flex: 1; }
  .err { color: var(--err); }
  .ret { font-weight: 600; }
  details summary { cursor: pointer; color: var(--muted); }
  .stats { color: var(--muted); font-size: .85rem; }
</style>
</head>
<body>
<main>
  <h1>kcc — підмножина C++ → WebAssembly</h1>
  <div class="sub">Курсова з ООП, тема 29: дерево розбору в Arena, символи в Pool&lt;T&gt;.</div>
  <div class="sub" id="build" hidden></div>
  <div class="card">
    <h2 id="src-title">Програма</h2>
    <div class="row" id="examples-row" hidden><select id="examples"></select></div>
    <textarea id="source" spellcheck="false" autocapitalize="off" autocomplete="off" hidden></textarea>
    <pre id="source-view" hidden></pre>
  </div>
  <div class="card">
    <h2>Ввід програми (getchar)</h2>
    <textarea id="stdin" class="small" spellcheck="false" autocapitalize="off" autocomplete="off"></textarea>
  </div>
  <div class="row"><button class="primary" id="go">Запустити</button></div>
  <div class="card">
    <h2>Вивід</h2>
    <pre id="output"></pre>
    <div id="status"></div>
    <div class="stats" id="heap"></div>
    <div class="stats" id="stats"></div>
  </div>
  <div class="card"><details><summary>WebAssembly (текст, WAT)</summary><pre id="wat"></pre></details></div>
</main>
<script type="application/json" id="kcc-data">)HTML";

const char* kPageTail = R"HTML(</script>
<script>
"use strict";
const DATA = JSON.parse(document.getElementById("kcc-data").textContent);
const $ = (id) => document.getElementById(id);

function fromBase64(s) {
  const bin = atob(s);
  const u = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) u[i] = bin.charCodeAt(i);
  return u;
}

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
const TIME_LIMIT_MS = 5000;
const OUTPUT_LIMIT = 1 << 20;

// Виконати модуль. Працює і в головному потоці, і у Worker-і, тому все
// потрібне отримує аргументами. Функції, які програма може оголосити як
// extern "C" і викликати: putchar, getchar, print_i32, print_bool, exit.
async function executeWasm(bytes, input, RUNTIME_ERRORS, OUTPUT_LIMIT, onOutput) {
  const mod = await WebAssembly.compile(bytes);
  let buf = [], total = 0;
  const flush = () => { if (buf.length) { onOutput(new Uint8Array(buf)); buf = []; } };
  const push = (b) => {
    if (++total > OUTPUT_LIMIT) throw new Error("забагато виводу (понад 1 МБ)");
    buf.push(b);
    if (buf.length >= 4096) flush();
  };
  const enc = new TextEncoder();
  const put = (s) => { for (const b of enc.encode(s)) push(b); };
  let inPos = 0, exitCode = null;
  const EXIT = "kcc-exit";
  const known = {
    putchar: (c) => { push(c & 255); return c; },
    getchar: () => (inPos < input.length ? input[inPos++] : -1),
    print_i32: (v) => put(String(v)),
    print_bool: (v) => put(v ? "true" : "false"),
    kcc_runtime_error: (code) => { throw new Error(RUNTIME_ERRORS[code] || "помилка " + code); },
    exit: (code) => { exitCode = code; throw EXIT; },
  };
  const env = {};
  for (const imp of WebAssembly.Module.imports(mod)) {
    if (imp.module !== "env" || imp.kind !== "function")
      throw new Error("незнайомий імпорт " + imp.module + "." + imp.name);
    env[imp.name] = known[imp.name] || (() => { throw new Error("функції " + imp.name + " немає на сторінці"); });
  }
  const inst = await WebAssembly.instantiate(mod, { env });
  let ret = null, trap = null, heap = null;
  try { ret = inst.exports.main(); } catch (e) {
    if (e === EXIT) ret = exitCode;  // exit(n) — як повернення n з main
    else trap = String((e && e.message) || e);
  }
  flush();
  const x = inst.exports;
  if (x.__kcc_heap_live_blocks)
    heap = { allocs: x.__kcc_heap_total_allocs(), blocks: x.__kcc_heap_live_blocks(), bytes: x.__kcc_heap_live_bytes() };
  return { ret, trap, heap };
}

// Програма йде в окремому потоці: якщо вона зависне, сторінка живе, а потік
// зупиняється через TIME_LIMIT_MS. Немає Worker-а — запускаємо тут, тоді від
// вічного циклу береже «паливо» в самому модулі.
function runInWorker(bytes, input) {
  return new Promise((resolve, reject) => {
    const src = "postMessage({ready:true});" +
      "const RUNTIME_ERRORS=" + JSON.stringify(RUNTIME_ERRORS) + ";const OUTPUT_LIMIT=" + OUTPUT_LIMIT + ";" +
      executeWasm.toString() +
      ";onmessage=async(e)=>{try{const r=await executeWasm(e.data.bytes,e.data.input,RUNTIME_ERRORS,OUTPUT_LIMIT,(c)=>postMessage({out:c}));" +
      "postMessage({done:r});}catch(err){postMessage({fail:String((err&&err.message)||err)});}};";
    let worker;
    try {
      worker = new Worker(URL.createObjectURL(new Blob([src], { type: "text/javascript" })));
    } catch (e) { reject(e); return; }
    const chunks = [];
    let timer = null;
    const finish = (r) => { clearTimeout(timer); worker.terminate(); r.chunks = chunks; resolve(r); };
    const startTimer = setTimeout(() => { worker.terminate(); reject(new Error("Worker не стартував")); }, 2000);
    worker.onmessage = (e) => {
      const m = e.data;
      if (m.ready) {
        clearTimeout(startTimer);
        timer = setTimeout(() => finish({ ret: null, trap: null, timeout: true }), TIME_LIMIT_MS);
        worker.postMessage({ bytes, input });
      } else if (m.out) {
        chunks.push(m.out);
      } else if (m.fail) {
        finish({ ret: null, trap: m.fail });
      } else if (m.done) {
        finish(m.done);
      }
    };
    worker.onerror = (e) => {
      clearTimeout(startTimer);
      if (timer === null) { worker.terminate(); reject(new Error("Worker недоступний")); }
      else finish({ ret: null, trap: e.message || "помилка у Worker" });
    };
  });
}

async function runProgram(bytes) {
  const input = new TextEncoder().encode($("stdin").value || "");
  let r;
  try {
    r = await runInWorker(bytes, input);
  } catch (e) {
    const chunks = [];
    r = await executeWasm(bytes, input, RUNTIME_ERRORS, OUTPUT_LIMIT, (c) => chunks.push(c));
    r.chunks = chunks;
  }
  const size = r.chunks.reduce((n, c) => n + c.length, 0);
  const all = new Uint8Array(size);
  let at = 0;
  for (const c of r.chunks) { all.set(c, at); at += c.length; }
  r.text = new TextDecoder().decode(all);
  return r;
}

// ---- компілятор усередині сторінки (якщо вшито) ----
class KccFail extends Error {}
let compilerModule = null;

async function compileSource(src) {
  if (!compilerModule) compilerModule = await WebAssembly.compile(fromBase64(DATA.compiler));
  // Свіжий екземпляр на кожну компіляцію: після помилки стан старого не потрібен.
  let inst = null, failure = null;
  const mem = () => new Uint8Array(inst.exports.memory.buffer);
  const text = (p, n) => new TextDecoder().decode(mem().subarray(p, p + n));
  const imports = {};
  for (const imp of WebAssembly.Module.imports(compilerModule)) {
    imports[imp.module] = imports[imp.module] || {};
    imports[imp.module][imp.name] = () => 8;  // WASI-заглушки: файлів тут немає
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
  return {
    wasm: mem().slice(e.kcc_wasm_ptr(), e.kcc_wasm_ptr() + e.kcc_wasm_len()),
    wat: text(e.kcc_wat_ptr(), e.kcc_wat_len()),
    stats: JSON.parse(text(e.kcc_stats_ptr(), e.kcc_stats_len())),
  };
}

function showStats(s, wasmLen) {
  if (!s) { $("stats").textContent = wasmLen ? "Розмір модуля: " + wasmLen + " Б" : ""; return; }
  $("stats").textContent =
    "Модуль: " + wasmLen + " Б · арена: " + s.arena_used + " з " + s.arena_reserved + " Б у " +
    s.arena_chunks + " шматк., " + s.arena_allocs + " виділень · пул символів: пік " +
    s.sym_peak + ", створено " + s.sym_created + ", блоків " + s.sym_blocks;
}

function showRun(r) {
  $("output").textContent = r.text;
  if (r.timeout) {
    $("status").className = "err";
    $("status").textContent = "Зупинено: програма працювала довше " + TIME_LIMIT_MS / 1000 + " с (схоже на нескінченний цикл)";
  } else if (r.trap) {
    $("status").className = "err";
    $("status").textContent = "Помилка виконання: " + r.trap;
  } else {
    $("status").className = "ret";
    $("status").textContent = "main повернула " + r.ret + " (код виходу " + (((r.ret % 256) + 256) % 256) + ")";
  }
  if (r.heap) {
    const h = r.heap;
    $("heap").className = h.blocks ? "err" : "stats";
    $("heap").textContent = "Купа: виділень " + h.allocs + ", не звільнено " + h.blocks + " блоків (" + h.bytes + " Б)" +
      (h.blocks ? " — витік пам'яті" : "");
  } else {
    $("heap").textContent = "";
  }
}

async function go() {
  $("go").disabled = true;
  $("status").className = ""; $("status").textContent = "…";
  try {
    if (DATA.compiler) {
      const c = await compileSource($("source").value);
      if (c.error) {
        $("output").textContent = "";
        $("status").className = "err";
        $("status").textContent = "Рядок " + c.error.line + ", колонка " + c.error.col + ": " + c.error.msg;
        $("wat").textContent = ""; $("stats").textContent = "";
        return;
      }
      $("wat").textContent = c.wat;
      showStats(c.stats, c.wasm.length);
      showRun(await runProgram(c.wasm));
    } else {
      const bytes = fromBase64(DATA.program);
      showStats(DATA.stats, bytes.length);
      showRun(await runProgram(bytes));
    }
  } catch (e) {
    $("status").className = "err";
    $("status").textContent = "Помилка: " + e.message;
  } finally {
    $("go").disabled = false;
  }
}

function init() {
  if (DATA.build) { $("build").textContent = DATA.build; $("build").hidden = false; }
  if (DATA.compiler) {
    $("src-title").textContent = "Програма (можна редагувати)";
    $("go").textContent = "Компілювати й запустити";
    $("source").hidden = false;
    const ex = DATA.examples || [];
    if (ex.length) {
      $("examples-row").hidden = false;
      ex.forEach((e, i) => { const o = document.createElement("option"); o.value = i; o.textContent = e.name; $("examples").appendChild(o); });
      $("examples").onchange = () => {
        const e = ex[$("examples").value];
        $("source").value = e.source;
        $("stdin").value = e.input || "";
      };
      $("source").value = ex[0].source;
      $("stdin").value = ex[0].input || "";
    }
    $("source").addEventListener("keydown", (e) => {
      if (e.key === "Tab") { e.preventDefault(); document.execCommand("insertText", false, "    "); }
    });
  } else {
    $("src-title").textContent = DATA.name || "Програма";
    $("source-view").hidden = false;
    $("source-view").textContent = DATA.source;
    $("wat").textContent = DATA.wat || "";
    $("stdin").value = DATA.input || "";
  }
  $("go").onclick = go;
  if (!DATA.compiler) go();
}
init();
</script>
</body>
</html>
)HTML";

}  // namespace

std::string make_program_page(std::string_view name, std::string_view source,
                              const std::vector<std::uint8_t>& program_wasm, std::string_view wat,
                              std::string_view input) {
    std::string data = "{\"name\":" + json_str(name) + ",\"source\":" + json_str(source) +
                       ",\"program\":\"" + base64(program_wasm) + "\",\"wat\":" + json_str(wat) +
                       ",\"input\":" + json_str(input) + "}";
    return std::string(kPageHead) + data + kPageTail;
}

std::string make_compiler_page(const std::vector<std::uint8_t>& compiler_wasm,
                                 const std::vector<Example>& examples, std::string_view build_info) {
    std::string data = "{\"compiler\":\"" + base64(compiler_wasm) + "\",\"build\":" + json_str(build_info) +
                       ",\"examples\":[";
    for (std::size_t i = 0; i < examples.size(); ++i) {
        if (i) data += ',';
        data += "{\"name\":" + json_str(examples[i].name) + ",\"source\":" + json_str(examples[i].source) +
                ",\"input\":" + json_str(examples[i].input) + "}";
    }
    data += "]}";
    return std::string(kPageHead) + data + kPageTail;
}

}  // namespace kcc
