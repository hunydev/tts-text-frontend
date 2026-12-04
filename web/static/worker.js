import createEngine from "./engine.mjs";

const encoder = new TextEncoder();
const decoder = new TextDecoder();
let module;
let settingsKey;

async function start() {
  const url = new URL("./resources.gz", import.meta.url);
  const response = await fetch(url);
  if (!response.ok) throw new Error(`사전 다운로드 오류 (${response.status})`);
  const data = await new Response(response.body.pipeThrough(new DecompressionStream("gzip"))).arrayBuffer();
  module = await createEngine({ getPreloadedPackage: () => data });
  self.postMessage({ type: "ready" });
}

function check(status) {
  if (status) throw new Error(module.UTF8ToString(module._ttf_status_string(status)));
}

function configure(options) {
  const key = JSON.stringify(options);
  if (settingsKey === key) return;
  settingsKey = undefined;
  const { language, mode, format, unreadable, hanja, kana, policies } = options;
  check(module.ccall("web_open", "number", ["string", ...Array(5).fill("number")],
    [language, mode, format, unreadable, hanja, kana]));
  const engine = module._web_engine();
  for (const [name, value] of Object.entries(policies)) {
    check(module.ccall("ttf_engine_set_option", "number", ["number", "string", "string"], [engine, name, value]));
  }
  check(module._ttf_engine_freeze(engine));
  settingsKey = key;
}

self.onmessage = ({ data }) => {
  try {
    configure(data.options);
    const bytes = encoder.encode(data.text);
    const address = module._malloc(bytes.length + 1);
    if (!address) throw new Error("메모리가 부족합니다.");
    try {
      module.HEAPU8.set(bytes, address);
      module.HEAPU8[address + bytes.length] = 0;
      check(module._web_normalize(address, bytes.length));
      const begin = module._web_text();
      const text = decoder.decode(module.HEAPU8.subarray(begin, begin + module._web_length()));
      self.postMessage({ type: "result", id: data.id, text });
    } finally {
      module._web_release();
      module._free(address);
    }
  } catch (error) {
    self.postMessage({ type: "error", id: data.id, message: error.message });
  }
};

start().catch(error => self.postMessage({ type: "fatal", message: error.message }));
