// Запускає JS згенерованої сторінки під node з найпростішою підробкою DOM:
// перевіряє, що сторінка справді компілює й виконує програму і показує вивід.
// argv: page.html "очікуваний вивід (підрядок)" [текст програми для компілятора в браузері]
import { readFileSync } from "node:fs";
import { Worker as NodeWorker } from "node:worker_threads";
import { resolveObjectURL } from "node:buffer";

// argv: page.html "очікуваний текст" [текст програми] [--worker [мс-ліміту]]
// З --worker сторінка отримує Worker поверх node:worker_threads, тож
// перевіряється справжній шлях запуску в окремому потоці зі стоп-таймером.
const args = process.argv.slice(2);
const wi = args.indexOf("--worker");
let workerLimit = null;
if (wi >= 0) {
  workerLimit = args[wi + 1] && /^\d+$/.test(args[wi + 1]) ? args[wi + 1] : "";
  args.splice(wi, workerLimit ? 2 : 1);
}
// --stdin ТЕКСТ: що покласти в поле вводу перед запуском (для getchar).
const si = args.indexOf("--stdin");
let stdinText = null;
if (si >= 0) {
  stdinText = args[si + 1];
  args.splice(si, 2);
}
const [pagePath, expected, editSource] = args;
const html = readFileSync(pagePath, "utf8");

const dataMatch = html.match(/<script type="application\/json" id="kcc-data">([\s\S]*?)<\/script>/);
const codeMatch = html.match(/<script>\n"use strict";([\s\S]*?)<\/script>/);
if (!dataMatch || !codeMatch) { console.error("не знайшов скриптів у сторінці"); process.exit(1); }

const elements = new Map();
function el(id) {
  if (!elements.has(id)) {
    elements.set(id, {
      id, textContent: id === "kcc-data" ? dataMatch[1] : "", value: "", hidden: true, disabled: false,
      className: "", children: [], onclick: null, onchange: null,
      appendChild(c) { this.children.push(c); }, addEventListener() {},
    });
  }
  return elements.get(id);
}
globalThis.document = { getElementById: el, createElement: () => ({}), execCommand() {} };

let code = codeMatch[1];
if (workerLimit !== null) {
  if (workerLimit) code = code.replace(/const TIME_LIMIT_MS = \d+;/, "const TIME_LIMIT_MS = " + workerLimit + ";");
  const prefix = "const { parentPort } = require('node:worker_threads');" +
    "globalThis.postMessage = (m) => parentPort.postMessage(m);" +
    "parentPort.on('message', (d) => globalThis.onmessage({ data: d }));";
  globalThis.Worker = class {
    constructor(url) {
      this.queue = [];
      this.dead = false;
      resolveObjectURL(url).text().then((src) => {
        if (this.dead) return;
        this.w = new NodeWorker(prefix + src, { eval: true });
        this.w.on("message", (m) => this.onmessage && this.onmessage({ data: m }));
        this.w.on("error", (e) => this.onerror && this.onerror(e));
        for (const m of this.queue) this.w.postMessage(m);
      });
    }
    postMessage(m) { if (this.w) this.w.postMessage(m); else this.queue.push(m); }
    terminate() { this.dead = true; if (this.w) this.w.terminate(); }
  };
}
new Function('"use strict";' + code)();
const status = el("status"), output = el("output"), go = el("go");

const wait = async () => { for (let i = 0; i < 1000 && (go.disabled || status.textContent === "…" || status.textContent === ""); i++) await new Promise(r => setTimeout(r, 10)); };
if (editSource === undefined) {
  await wait();  // сторінка з однією програмою запускає її сама
} else {
  el("source").value = editSource;
  if (stdinText !== null) el("stdin").value = stdinText;
  go.onclick();
  await new Promise(r => setTimeout(r, 0));
  await wait();
}
const shown = output.textContent + "\n" + status.textContent + "\n" + el("heap").textContent;
if (!shown.includes(expected)) {
  console.error("очікував побачити:\n" + expected + "\nа сторінка показала:\n" + shown);
  process.exit(1);
}
console.log("OK:", status.textContent);
