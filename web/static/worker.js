import createEngine from "./engine.mjs";

const encoder = new TextEncoder();
const decoder = new TextDecoder("utf-8", { ignoreBOM: true });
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

function withBytes(text, use) {
  const bytes = encoder.encode(text);
  const ptr = module._malloc(bytes.length + 1);
  if (!ptr) throw new Error("메모리가 부족합니다.");
  try {
    module.HEAPU8.set(bytes, ptr);
    module.HEAPU8[ptr + bytes.length] = 0;
    return use(ptr, bytes);
  } finally {
    module._free(ptr);
  }
}

const escapeText = text => text.replace(/[\\{}\[\]]/g, "\\$&");
const unescapeText = text => text.replace(/\\([\\{}\[\]])/g, "$1");

function scan(text, annotated) {
  return withBytes(text, (ptr, bytes) => {
    module.readingRanges = [];
    check(module._web_scan(ptr, bytes.length, +annotated));
    const take = (start, end) => decoder.decode(bytes.subarray(start, end));
    const pieces = [];
    let last = 0;
    for (const [kind, grouped, start, end, a, b, c, d] of module.readingRanges) {
      if (start > last) pieces.push({ text: take(last, start) });
      const raw = take(start, end);
      if (kind === 0) pieces.push({ text: raw, protected: true });
      else if (kind === 3) pieces.push({ text: raw.slice(1), raw, escaped: true });
      else pieces.push({ text: unescapeText(take(a, b)), payload: unescapeText(take(c, d)), grouped: !!grouped, raw });
      last = end;
    }
    if (last < bytes.length) pieces.push({ text: take(last, bytes.length) });
    return pieces;
  });
}

function serialize(parts, explicit) {
  return parts.map(part => {
    if (part.escaped) return escapeText(part.text);
    if (part.payload != null) {
      if (part.raw && part.original === part.text) return part.raw;
      const payload = part.payload.startsWith("@") ? part.payload : escapeText(part.payload);
      return `[[${escapeText(part.text)}]]{${payload}}`;
    }
    if (explicit || !/[\\{}\[\]]/.test(part.text)) return part.text;
    return scan(part.text, false).map(p => p.protected ? p.text : escapeText(p.text)).join("");
  }).join("");
}

function read(source, preview = false) {
  return withBytes(source, (ptr, bytes) => {
    try {
      const status = module._web_normalize(ptr, bytes.length);
      if (preview && (status === 1 || status === 7)) return null; // EINVAL or ELIMIT
      check(status);
      const begin = module._web_text();
      return decoder.decode(module.HEAPU8.subarray(begin, begin + module._web_length()));
    } finally {
      module._web_release();
    }
  });
}

function suggestions(data) {
  const { text, documentText, from, candidates } = data;
  const to = from + text.length;
  let offset = 0;
  if (/[`<\\/:]/.test(documentText)) {
    for (const piece of scan(documentText, false)) {
      const end = offset + piece.text.length;
      if (piece.protected && from < end && to > offset && (from > offset || to < end))
        return { blocked: true };
      offset = end;
    }
  }
  const readings = {};
  if (encoder.encode(text).length <= 4096) {
    for (const key of candidates)
      readings[key] = read(`[[${escapeText(text)}]]{${key}}`, true);
  }
  return { readings };
}

self.onmessage = ({ data }) => {
  try {
    configure(data.options);
    if (data.type === "suggest") {
      self.postMessage({ type: "suggested", id: data.id, ...suggestions(data) });
      return;
    }
    if (data.type === "parse") {
      const source = data.parts ? serialize(data.parts, false) : data.text;
      self.postMessage({ type: "parsed", id: data.id, parts: scan(source, true) });
      return;
    }
    const source = data.parts ? serialize(data.parts, data.explicit) : data.text;
    const text = read(source);
    self.postMessage({ type: "result", id: data.id, text });
  } catch (error) {
    self.postMessage({ type: data.type === "parse" || data.type === "suggest" ? "editor-error" : "error", id: data.id, message: error.message });
  }
};

start().catch(error => self.postMessage({ type: "fatal", message: error.message }));
