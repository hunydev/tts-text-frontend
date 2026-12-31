import languages from "../languages.json";
import support from "../support.json";
import { createReader, node, openLink, showVersion } from "../reader.js";

const el = id => document.getElementById(id);
const read = createReader(el("engine"));
const inputs = ["2026-03-01", "10:30", "$5", "3.14", "1/2", "10%", "3~5", "5kg", "-5", "v2.1.3", "help@example.com"];
const spoken = (tag, text) => node("span", { lang: tag, dir: "auto" }, text);

const cells = new Map();
for (const { tag, native, name } of languages) {
  const pick = node("button", { type: "button", "aria-label": `${name} 살펴보기` },
    node("b", { lang: tag }, native), node("small", {}, name === native ? "" : name));
  pick.onclick = () => { choose(tag); el("detail").scrollIntoView({ block: "start" }); };
  const cell = node("td", { lang: tag, dir: "auto" });
  cells.set(tag, cell);
  el("readings").append(node("tr", {}, node("th", { scope: "row" }, pick), cell));
}

let comparison = 0;
async function compare() {
  const run = ++comparison, text = el("compare").value.trim();
  for (const chip of el("inputs").children) chip.setAttribute("aria-pressed", chip.textContent === text);
  el("readings").setAttribute("aria-busy", "true");
  for (const { tag } of languages) {
    const reading = text ? await read(tag, text) : "";
    if (run !== comparison) return;
    const cell = cells.get(tag);
    cell.textContent = reading ?? "읽지 못했습니다";
    cell.classList.toggle("same", !!text && reading === text);
  }
  el("readings").removeAttribute("aria-busy");
}
for (const text of inputs) {
  const chip = node("button", { type: "button" }, text);
  chip.onclick = () => { el("compare").value = text; compare(); };
  el("inputs").append(chip);
}
let typing;
el("compare").oninput = () => { clearTimeout(typing); typing = setTimeout(compare, 250); };

function example(tag, label, text, request = tag) {
  const reading = node("dd", { class: "said", lang: tag, dir: "auto" });
  read(request, text).then(value => { reading.textContent = value ?? "읽지 못했습니다"; });
  return node("div", { class: "row" }, node("dt", {}, label),
    node("dd", { class: "written" }, spoken(tag, text),
      node("a", { class: "try", href: openLink(request, text), "aria-label": `${label} 예문을 정규화 화면에서 열기` }, "열기")),
    reading);
}

let chosen = 0;
function choose(tag) {
  const run = ++chosen;
  const { native, name, detect, examples, notes } = languages.find(l => l.tag === tag);
  for (const chip of el("tongues").children) chip.setAttribute("aria-pressed", chip.dataset.tag === tag);
  const panel = node("div", {},
    node("div", { class: "tongue-name" }, node("h3", { lang: tag }, native),
      node("span", {}, name === native ? tag : `${name} · ${tag}`)),
    node("p", { class: "detect" }, detect),
    node("dl", { class: "examples-list" }, ...examples.map(([label, text]) => example(tag, label, text))));
  const facts = node("ul", { class: "notes" }, ...notes.map(note => node("li", {}, note)));
  if (support.review.includes(tag))
    facts.append(node("li", {}, "원어민 검수를 아직 마치지 않았습니다. 어색한 읽기가 있을 수 있습니다."));
  if (facts.children.length) panel.append(node("h4", {}, "알아 둘 점"), facts);
  el("tongue").replaceChildren(panel);
  history.replaceState(null, "", "#" + tag);
  open(tag, panel, run);
}

// Known wrong readings. The engine is asked here too, so a fixed one is not listed.
async function open(tag, panel, run) {
  const rows = [];
  for (const { text, want, request = tag } of support.open.filter(l => l.lang === tag)) {
    const now = await read(request, text);
    if (run !== chosen) return;
    if (now !== want) rows.push(node("div", { class: "row" }, node("dt", { lang: tag, dir: "auto" }, text),
      node("dd", { class: "written" }, node("small", {}, "맞는 읽기"), spoken(tag, want)),
      node("dd", { class: "said" }, node("small", {}, "지금 읽기"), spoken(tag, now ?? "읽지 못했습니다"))));
  }
  if (rows.length) panel.append(node("h4", {}, "아직 틀리게 읽는 입력"), node("dl", { class: "examples-list open" }, ...rows));
}

for (const { tag, native } of languages) {
  const chip = node("button", { type: "button", "data-tag": tag, lang: tag }, native);
  chip.onclick = () => choose(tag);
  el("tongues").append(chip);
}
const linked = () => languages.find(l => "#" + l.tag === location.hash)?.tag;
window.onhashchange = () => linked() && choose(linked());
compare();
choose(linked() ?? languages[0].tag);
showVersion(el("version"));
