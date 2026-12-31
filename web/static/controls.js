import languages from "../languages.json";
import support from "../support.json";
import { readingLabel } from "../readings.js";
import { createReader, node, openLink, showVersion } from "../reader.js";

const el = id => document.getElementById(id);
const read = createReader(el("engine"));
const groups = [
  ["발음과 글자", "literal", "alphabet", "pronounce"],
  ["수", "cardinal", "native", "sino", "digits", "digits-n", "ordinal", "year", "decimal", "fraction", "percent", "math"],
  ["날짜와 시각", "date", "date-mdy", "date-dmy", "time"],
  ["금액과 단위", "currency", "measure", "unit", "counter", "range", "score"],
  ["번호와 주소", "phone", "version", "ip", "address", "email", "url"],
  ["구간 처리", "break", "join", "preserve", "skip"],
];
const known = new Set(groups.flatMap(group => group.slice(1)));
groups.push(["그 밖", ...support.controls.map(c => c.id).filter(id => !known.has(id))]);
const byId = new Map(support.controls.map(control => [control.id, control]));
const sample = ({ id, text }, language) => id === "literal" && language === "ko-KR" ? "K7{케이세븐}" : text;

for (const { tag, native } of languages) el("language").add(new Option(native, tag));

function show(language) {
  const parts = [];
  for (const [title, ...ids] of groups) {
    const rows = ids.map(id => byId.get(id)).filter(c => c && (!c.only || c.only.includes(language))).map(control => {
      const text = sample(control, language);
      const payload = text.match(/\{([^{}]+)\}/)[1];
      const label = payload.startsWith("@") ? readingLabel(payload) : "발음 직접 지정";
      const reading = node("dd", { class: "said", lang: language, dir: "auto" });
      read(language, text, 1).then(value => { reading.textContent = value ?? "지원하지 않습니다"; });
      return node("div", { class: "row" }, node("dt", {}, label),
        node("dd", { class: "written" }, node("code", {}, text),
          node("a", { class: "try", href: openLink(language, text), "aria-label": `${label} 예를 정규화 화면에서 열기` }, "열기")),
        reading);
    });
    if (rows.length) parts.push(node("h3", {}, title), node("dl", { class: "examples-list" }, ...rows));
  }
  el("controls").replaceChildren(...parts);
  const hidden = support.controls.filter(c => c.only && !c.only.includes(language)).length;
  el("korean-only").textContent = hidden ? `한국어에서만 쓰는 지정 ${hidden}개는 기준 언어를 한국어로 고르면 보입니다.` : "";
  history.replaceState(null, "", "#" + language);
}
el("language").onchange = event => show(event.target.value);
const follow = () => {
  const linked = languages.find(l => "#" + l.tag === location.hash);
  if (linked) el("language").value = linked.tag;
  show(el("language").value);
};
window.onhashchange = follow;
follow();
showVersion(el("version"));
