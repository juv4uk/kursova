// Запускає JS згенерованої сторінки під node з найпростішою підробкою DOM:
// перевіряє, що сторінка справді компілює й виконує програму і показує вивід.
// argv: page.html "очікуваний вивід (підрядок)" [текст програми для пісочниці]
import { readFileSync } from "node:fs";

const [pagePath, expected, editSource] = process.argv.slice(2);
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

new Function('"use strict";' + codeMatch[1])();
const status = el("status"), output = el("output"), go = el("go");

const wait = async () => { for (let i = 0; i < 200 && (go.disabled || status.textContent === "…" || status.textContent === ""); i++) await new Promise(r => setTimeout(r, 10)); };
await wait();  // сторінка з однією програмою запускає її сама
if (editSource !== undefined) {
  el("source").value = editSource;
  go.onclick();
  await new Promise(r => setTimeout(r, 0));
  await wait();
}
const shown = output.textContent + "\n" + status.textContent;
if (!shown.includes(expected)) {
  console.error("очікував побачити:\n" + expected + "\nа сторінка показала:\n" + shown);
  process.exit(1);
}
console.log("OK:", status.textContent);
