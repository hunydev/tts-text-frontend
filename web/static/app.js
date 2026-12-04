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
  format: ["입력 형식", ["0", "일반 텍스트"], ["1", "주석 포함"]],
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
  return { language, mode: +mode, format: +format, unreadable: +unreadable, hanja: +hanja, kana: +kana, policies };
}

let worker, ready = false, busy = false, revision = 0;
function note(message = "", error = false) {
  feedback.textContent = message;
  feedback.classList.toggle("error", error);
}
function controls() {
  run.disabled = !ready || busy || !input.value.length;
  copy.disabled = !output.value.length;
  el("clear").disabled = !input.value.length;
  el("input-count").textContent = count(input.value);
  el("output-count").textContent = count(output.value);
}
function invalidate() {
  revision++;
  busy = false;
  output.value = "";
  note();
  controls();
}
function normalize() {
  if (!ready || !input.value.length) return;
  busy = true;
  output.value = "";
  controls();
  note("변환 중…");
  worker.postMessage({ id: ++revision, text: input.value, options: options() });
}
function fail(message) {
  worker?.terminate();
  ready = busy = false;
  engine.textContent = "엔진 로드 실패";
  engine.className = "engine failed";
  invalidate();
  note(message || "브라우저에서 엔진을 시작할 수 없습니다.", true);
  el("retry").hidden = false;
}
function start() {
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
    if (data.type === "fatal") return fail(data.message);
    if (data.type === "ready") {
      ready = true;
      engine.textContent = "브라우저 엔진 준비됨";
      engine.className = "engine ready";
      controls();
      if (input.value.length) normalize();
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
input.addEventListener("input", invalidate);
form.addEventListener("change", event => {
  if (event.target.matches("select, input[type=radio]")) { invalidate(); normalize(); }
});
form.addEventListener("submit", event => { event.preventDefault(); normalize(); });
input.addEventListener("keydown", event => {
  if ((event.ctrlKey || event.metaKey) && event.key === "Enter" && !event.isComposing) {
    event.preventDefault(); if (!run.disabled) normalize();
  }
});
el("clear").onclick = () => { input.value = ""; invalidate(); input.focus(); };
el("retry").onclick = start;
for (const button of form.querySelectorAll("[data-sample]")) {
  button.onclick = () => { input.value = samples[button.dataset.sample]; invalidate(); normalize(); };
}
copy.onclick = async () => {
  try {
    await navigator.clipboard.writeText(output.value);
    note("결과를 복사했습니다.");
  } catch {
    output.focus(); output.select(); note("선택된 결과를 복사해 주세요.");
  }
};

// A static waveform in the header. Draw at device resolution for crisp bars.
const canvas = el("wave");
function drawWave() {
  const { width, height } = canvas.getBoundingClientRect();
  if (!width || !height) return;
  const scale = window.devicePixelRatio || 1;
  canvas.width = width * scale; canvas.height = height * scale;
  const ctx = canvas.getContext("2d");
  ctx.scale(scale, scale);
  const middle = height / 2;
  for (let x = 0; x < width; x += 12) {
    ctx.fillStyle = "#d5ded2";
    for (let y = middle % 12; y < height; y += 12) ctx.fillRect(x, y, 1, 1);
  }
  for (let x = 0; x < width; x += 4) {
    const t = x / width;
    const peak = (at, spread) => Math.exp(-(((t - at) / spread) ** 2));
    const envelope = .75 * peak(.28, .095) + peak(.57, .11) + .5 * peak(.77, .06);
    const bar = 1.5 + 39 * envelope * (.3 + .7 * Math.abs(Math.sin(x * .23) * Math.cos(x * .063)));
    ctx.fillStyle = t > .47 && t < .68 ? "#19754d" : "#64a480";
    ctx.fillRect(x, middle - bar, 2.4, 2 * bar);
  }
}
new ResizeObserver(drawWave).observe(canvas);
controls();
start();
