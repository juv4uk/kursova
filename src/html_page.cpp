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
  <div class="card">
    <h2 id="src-title">Програма</h2>
    <div class="row" id="examples-row" hidden><select id="examples"></select></div>
    <textarea id="source" spellcheck="false" autocapitalize="off" autocomplete="off" hidden></textarea>
    <pre id="source-view" hidden></pre>
  </div>
  <div class="row"><button class="primary" id="go">Запустити</button></div>
  <div class="card">
    <h2>Вивід</h2>
    <pre id="output"></pre>
    <div id="status"></div>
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

// Функції, які програма може оголосити як extern "C" і викликати.
function makeEnv(mod, out) {
  const enc = new TextEncoder();
  const put = (s) => { for (const b of enc.encode(s)) out.push(b); };
  const known = {
    putchar: (c) => { out.push(c & 255); return c; },
    print_i32: (v) => put(String(v)),
    print_bool: (v) => put(v ? "true" : "false"),
  };
  const env = {};
  for (const imp of WebAssembly.Module.imports(mod)) {
    if (imp.module !== "env" || imp.kind !== "function")
      throw new Error("незнайомий імпорт " + imp.module + "." + imp.name);
    env[imp.name] = known[imp.name] || (() => { throw new Error("функції " + imp.name + " немає на сторінці"); });
  }
  return { env };
}

async function runProgram(bytes) {
  const mod = await WebAssembly.compile(bytes);
  const out = [];
  const inst = await WebAssembly.instantiate(mod, makeEnv(mod, out));
  let ret = null, trap = null;
  try { ret = inst.exports.main(); } catch (e) { trap = e; }
  return { text: new TextDecoder().decode(new Uint8Array(out)), ret, trap };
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
  if (r.trap) {
    $("status").className = "err";
    $("status").textContent = "Пастка під час виконання: " + r.trap.message;
  } else {
    $("status").className = "ret";
    $("status").textContent = "main повернула " + r.ret + " (код виходу " + (((r.ret % 256) + 256) % 256) + ")";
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
  if (DATA.compiler) {
    $("src-title").textContent = "Програма (можна редагувати)";
    $("go").textContent = "Компілювати й запустити";
    $("source").hidden = false;
    const ex = DATA.examples || [];
    if (ex.length) {
      $("examples-row").hidden = false;
      ex.forEach((e, i) => { const o = document.createElement("option"); o.value = i; o.textContent = e.name; $("examples").appendChild(o); });
      $("examples").onchange = () => { $("source").value = ex[$("examples").value].source; };
      $("source").value = ex[0].source;
    }
    $("source").addEventListener("keydown", (e) => {
      if (e.key === "Tab") { e.preventDefault(); document.execCommand("insertText", false, "    "); }
    });
  } else {
    $("src-title").textContent = DATA.name || "Програма";
    $("source-view").hidden = false;
    $("source-view").textContent = DATA.source;
    $("wat").textContent = DATA.wat || "";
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
                              const std::vector<std::uint8_t>& program_wasm, std::string_view wat) {
    std::string data = "{\"name\":" + json_str(name) + ",\"source\":" + json_str(source) +
                       ",\"program\":\"" + base64(program_wasm) + "\",\"wat\":" + json_str(wat) + "}";
    return std::string(kPageHead) + data + kPageTail;
}

std::string make_playground_page(const std::vector<std::uint8_t>& compiler_wasm,
                                 const std::vector<Example>& examples) {
    std::string data = "{\"compiler\":\"" + base64(compiler_wasm) + "\",\"examples\":[";
    for (std::size_t i = 0; i < examples.size(); ++i) {
        if (i) data += ',';
        data += "{\"name\":" + json_str(examples[i].name) + ",\"source\":" + json_str(examples[i].source) + "}";
    }
    data += "]}";
    return std::string(kPageHead) + data + kPageTail;
}

}  // namespace kcc
