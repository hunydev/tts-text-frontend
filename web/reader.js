// Read texts with the page's engine. Requests are answered in order by one worker.
const defaults = { mode: 1, format: 0, unreadable: 1, hanja: 0, kana: 0, policies: {} };

export function createReader(state) {
  const waiting = new Map();
  let id = 0, ready;
  const started = new Promise(resolve => { ready = resolve; });
  const worker = new Worker("./worker.js", { type: "module" });
  const fail = () => {
    state.textContent = "엔진 로드 실패";
    state.className = "engine failed";
  };
  state.className = "engine";
  worker.onerror = fail;
  worker.onmessage = ({ data }) => {
    if (data.type === "fatal") return fail();
    if (data.type === "ready") {
      state.textContent = "브라우저 엔진 준비됨";
      state.className = "engine ready";
      return ready();
    }
    const done = waiting.get(data.id);
    waiting.delete(data.id);
    done?.(data.type === "result" ? data.text : null);
  };
  // Resolves to the reading, or null when the engine refuses the input.
  return async (language, text, format = 0) => {
    await started;
    return new Promise(resolve => {
      waiting.set(++id, resolve);
      worker.postMessage({ id, text, parts: null, options: { ...defaults, language, format } });
    });
  };
}

export function node(tag, attributes = {}, ...children) {
  const element = document.createElement(tag);
  for (const [name, value] of Object.entries(attributes)) {
    if (value === true) element.setAttribute(name, "");
    else if (value !== false && value != null) element.setAttribute(name, value);
  }
  element.append(...children);
  return element;
}

// The normalizer opens with this text; the fragment never leaves the browser.
export const openLink = (language, text) =>
  "./#" + new URLSearchParams({ lang: language, mode: "1", text });

export async function showVersion(link) {
  try {
    const { commit } = await (await fetch("./version.json")).json();
    if (!/^[0-9a-f]{40}$/.test(commit)) return;
    link.textContent = `엔진 ${commit.slice(0, 7)}`;
    link.href += `/commit/${commit}`;
    link.hidden = false;
  } catch { /* The version is a note and the page works without it. */ }
}
