import { createReadingEditor } from "../editor.js";
const el = id => document.getElementById(id);
const form = el("workbench"), input = el("input"), output = el("output");
const run = el("run"), copy = el("copy"), feedback = el("feedback"), engine = el("engine");
const count = value => `${[...value].length.toLocaleString("ko-KR")}자`;
const samples = {
  mixed: "서울에서 Tokyo까지 2시간, New York까지 14시간이 걸려요.\nI bought 3 tickets for $45.",
  time: "다음 회의는 2026년 12월 5일 오후 2:30입니다.\nCheck-in starts at 9:15 AM.",
  money: "커피 2잔은 9,800원, 케이크 1조각은 15% 할인입니다.\nThe package weighs 2.5 kg.",
  symbols: "오늘 서울은 23°C ☀️, 습도는 55%입니다.\nA + B = 7 ★",
};
// The first choice in each list is the native CLI default.
const choices = {
  format: ["입력 표기 해석", ["auto", "자동"], ["0", "일반 텍스트"], ["1", "주석 포함"]],
  matrix: ["문장 언어", ["auto", "자동 판별"], ["declared", "기준 언어로 고정"], ["legacy", "토큰별 판별"]],
  unreadable: ["읽을 수 없는 문자", ["1", "생략"], ["0", "원문 유지"], ["2", "한 글자씩 읽기"]],
  symbol_fallback: ["기호 이름", ["on", "기준 언어 + 영어"], ["native", "기준 언어만"], ["off", "사용 안 함"]],
  decorative: ["장식 기호", ["follow", "기본 규칙"], ["read", "이름 읽기"]],
  brackets: ["괄호 안 텍스트", ["read", "읽기"], ["skip", "생략"], ["preserve", "원문 유지"]],
  hanja: ["한자", ["0", "원문 유지"], ["1", "한국 한자음"]],
  kana: ["가나", ["0", "원문 유지"], ["1", "한글로 읽기"]],
  foreign_sentence: ["영어 문장", ["keep", "영어 읽기"], ["localize", "기준 언어로 표기"]],
  unknown_foreign: ["미등록 외래어", ["guess", "발음 추정"], ["spell", "철자 읽기"], ["preserve", "원문 유지"]],
  initialism: ["대문자 약어", ["spell", "철자 읽기"], ["word", "단어로 읽기"]],
  pronunciation: ["한국어 표기", ["orthographic", "맞춤법"], ["hangul", "실제 발음"]],
  spacing: ["한국어 숫자 띄어쓰기", ["orthographic", "맞춤법"], ["reading-unit", "읽기 단위"]],
  unit_spacing: ["한국어 숫자와 단위", ["orthographic", "맞춤법(띄어 쓰기)"], ["attached", "붙여 쓰기"]],
  particle_agreement: ["한국어 조사", ["off", "원문 유지"], ["on", "읽기에 맞추기"]],
  numeric_fallback: ["미등록 숫자 형식", ["read", "읽기"], ["preserve", "원문 유지"]],
  invalid_control: ["알 수 없는 주석", ["ignore", "무시"], ["error", "오류 표시"]],
};
for (const [key, [name, ...items]] of Object.entries(choices)) {
  const label = document.createElement("label");
  const select = document.createElement("select");
  label.textContent = name;
  select.name = key;
  for (const [value, title] of items) select.add(new Option(title, value));
  label.append(select);
  el("settings").append(label);
}
function options() {
  const { language, mode, format, unreadable, hanja, kana, ...policies } = Object.fromEntries(new FormData(form));
  return { language, mode: +mode, format: +(format === "1"), unreadable: +unreadable, hanja: +hanja, kana: +kana, policies };
}

let worker, ready = false, busy = false, revision = 0;
const parsers = new Map();
let parseId = 0;
let startReady, startFailed;
let startup;
const editor = createReadingEditor(input, {
  change: presentation => presentation ? controls() : invalidate(), run: normalize, error: message => note(message, true),
  format: () => form.elements.format.value, language: () => el("language").value,
  parse: (text, parts) => editorRequest("parse", { text, parts }).then(data => data.parts),
  suggest: request => editorRequest("suggest", request),
});
async function editorRequest(type, data) {
  await startup;
  const settings = options();
  if (type === "suggest") { settings.format = 1; settings.policies.invalid_control = "error"; }
  const id = ++parseId;
  return new Promise((resolve, reject) => {
    parsers.set(id, { resolve, reject });
    worker.postMessage({ ...data, type, id, options: settings });
  });
}
function note(message = "", error = false) {
  feedback.textContent = message;
  feedback.classList.toggle("error", error);
}
function controls() {
  run.disabled = !ready || busy || !editor.hasContent;
  copy.disabled = !output.value.length;
  el("clear").disabled = !editor.hasContent;
  el("input-count").textContent = count(editor.text);
  el("output-count").textContent = count(output.value);
}
function invalidate() {
  revision++;
  busy = false;
  output.value = "";
  note();
  controls();
}
async function normalize() {
  if (!ready || !editor.hasContent) return;
  const request = ++revision;
  busy = true;
  output.value = "";
  controls();
  note("변환 중…");
  await editor.pending;
  if (request !== revision) return;
  const settings = options();
  const parts = editor.parts;
  const explicit = settings.format === 1;
  const annotated = parts.some(p => p.payload != null || p.escaped);
  if (annotated) settings.format = 1;
  worker.postMessage({ id: request, text: editor.text, parts: annotated ? parts : null, options: settings, explicit });
}
function fail(message) {
  worker?.terminate();
  const error = new Error(message || "엔진을 시작할 수 없습니다.");
  startFailed?.(error);
  for (const pending of parsers.values()) pending.reject(error);
  parsers.clear();
  ready = busy = false;
  engine.textContent = "엔진 로드 실패";
  engine.className = "engine failed";
  invalidate();
  note(message || "브라우저에서 엔진을 시작할 수 없습니다.", true);
  el("retry").hidden = false;
}
function start() {
  startup = new Promise((resolve, reject) => { startReady = resolve; startFailed = reject; });
  startup.catch(() => {});
  el("retry").hidden = true;
  engine.className = "engine";
  engine.textContent = "엔진 불러오는 중";
  note();
  try {
    worker = new Worker("./worker.js", { type: "module" });
  } catch (error) {
    fail(error.message);
    return;
  }
  worker.onerror = event => fail(event.message);
  worker.onmessage = ({ data }) => {
    if (["parsed", "suggested", "editor-error"].includes(data.type)) {
      const pending = parsers.get(data.id);
      parsers.delete(data.id);
      if (data.type === "editor-error") pending?.reject(new Error(data.message));
      else pending?.resolve(data);
      return;
    }
    if (data.type === "fatal") return fail(data.message);
    if (data.type === "ready") {
      ready = true; startReady();
      engine.textContent = "브라우저 엔진 준비됨";
      engine.className = "engine ready";
      controls();
      if (editor.hasContent) normalize();
      return;
    }
    if (data.id !== revision) return;
    busy = false;
    if (data.type === "result") {
      output.value = data.text;
      note(output.value ? "변환 완료" : "결과가 비어 있습니다.");
    } else {
      note(`변환 오류 · ${data.message}`, true);
    }
    controls();
  };
}
form.addEventListener("change", event => {
  if (event.target.matches("select, input[type=radio]")) {
    invalidate();
    if (event.target.name === "format") editor.parse();
    normalize();
  }
});
form.addEventListener("submit", event => { event.preventDefault(); normalize(); });
el("clear").onclick = () => { editor.setText(""); editor.focus(); };
el("retry").onclick = start;
for (const button of form.querySelectorAll("[data-sample]")) {
  button.onclick = () => { editor.setText(samples[button.dataset.sample]); normalize(); };
}
copy.onclick = async () => {
  try {
    await navigator.clipboard.writeText(output.value);
    note("결과를 복사했습니다.");
  } catch {
    output.focus(); output.select(); note("선택된 결과를 복사해 주세요.");
  }
};

controls();
start();
// A link from the language and control pages: #lang=de-DE&mode=1&text=...
const shared = new URLSearchParams(location.hash.slice(1));
if (shared.has("text")) {
  if ([...el("language").options].some(option => option.value === shared.get("lang"))) el("language").value = shared.get("lang");
  if (shared.get("mode") === "1") form.elements.mode.value = "1";
  editor.setText(shared.get("text"));
  history.replaceState(null, "", location.pathname);
}
