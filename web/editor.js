import { Fragment, Schema } from "prosemirror-model";
import { EditorState, TextSelection } from "prosemirror-state";
import { EditorView } from "prosemirror-view";
import { closeHistory, history, redo, undo } from "prosemirror-history";
import { keymap } from "prosemirror-keymap";
import { choicesFor, readingLabel } from "./readings.js";

const schema = new Schema({
  nodes: {
    doc: { content: "inline*", whitespace: "pre" },
    text: { group: "inline" },
    marker: {
      inline: true, group: "inline", atom: true, attrs: { payload: {} },
      toDOM: node => ["span", { class: "reading-marker", contenteditable: "false" }, readingLabel(node.attrs.payload)],
    },
  },
  marks: {
    reading: {
      inclusive: false,
      attrs: { id: {}, payload: {}, original: { default: null }, raw: { default: null } },
      toDOM: mark => ["span", {
        class: "reading-span", "data-label": readingLabel(mark.attrs.payload),
        title: readingLabel(mark.attrs.payload), "data-reading-id": String(mark.attrs.id),
      }, 0],
    },
    escaped: { inclusive: false, toDOM: () => ["span", 0] },
  },
});
let nextId = 0;
const readMark = (payload, extra = {}) => schema.marks.reading.create({ id: ++nextId, payload, ...extra });

function fromPart(part) {
  if (!part.text) return part.payload ? schema.nodes.marker.create({ payload: part.payload }) : null;
  const marks = part.payload != null ? [readMark(part.payload, { original: part.text, raw: part.raw })]
    : part.escaped ? [schema.marks.escaped.create()] : [];
  return schema.text(part.text, marks);
}

function partsOf(fragment) {
  const parts = [];
  fragment.forEach(node => {
    if (node.type === schema.nodes.marker) {
      const { payload } = node.attrs;
      parts.push({ text: "", payload, original: "", raw: "{" + payload + "}" });
    } else {
      const part = { text: node.text };
      for (const mark of node.marks) {
        if (mark.type === schema.marks.reading) Object.assign(part, mark.attrs);
        if (mark.type === schema.marks.escaped) part.escaped = true;
      }
      parts.push(part);
    }
  });
  return parts;
}

export function createReadingEditor(host, api) {
  const popup = document.getElementById("reading-menu");
  const list = popup.querySelector(".reading-list");
  const title = popup.querySelector(".reading-selection");
  const custom = popup.querySelector(".reading-custom");
  const field = custom.querySelector("input");
  const message = popup.querySelector(".reading-message");
  const remove = popup.querySelector(".reading-remove");
  let menuRevision = 0, checkedMenu = Promise.resolve();
  let parameter = null, dismissed = null, dragging = false, frame = 0;
  let pendingPaste = null, pasteId = 0, parseRevision = 0, parsing = Promise.resolve();

  const view = new EditorView({ mount: host }, {
    state: EditorState.create({
      schema,
      doc: schema.node("doc", null, host.textContent ? [schema.text(host.textContent)] : []),
      plugins: [history(), keymap({
        "Mod-z": undo, "Shift-Mod-z": redo, "Mod-y": redo,
        Enter(state, dispatch) { dispatch(state.tr.insertText("\n").scrollIntoView()); return true; },
        "Shift-Enter"(state, dispatch) { dispatch(state.tr.insertText("\n").scrollIntoView()); return true; },
      })],
    }),
    attributes: { role: "textbox", "aria-multiline": "true", "aria-labelledby": "input-label",
      "aria-describedby": "reading-hint", spellcheck: "false", dir: "auto" },
    dispatchTransaction(tr) {
      if (pendingPaste) pendingPaste = pendingPaste.map(tr.mapping);
      view.updateState(view.state.apply(tr));
      if (tr.docChanged) {
        dismissed = null;
        api.change(tr.getMeta("presentation"));
        if (!tr.getMeta("parsed")) scheduleParsing();
      }
      if (!popup.contains(document.activeElement)) scheduleMenu();
    },
    handleKeyDown(_, event) {
      if (event.isComposing || view.composing) return false;
      if (event.key === "Enter" && (event.ctrlKey || event.metaKey)) { api.run(); return true; }
      if (event.key === "Escape" && !popup.hidden) { hide(); return true; }
      if ((event.key === "Tab" && !event.shiftKey && !popup.hidden) || event.key === "ContextMenu" ||
          (event.shiftKey && event.key === "F10")) {
        if (view.state.selection.empty) return false;
        dismissed = null; show();
        list.querySelector("button")?.focus(); return true;
      }
      return false;
    },
    handleClick(_, pos, event) {
      const span = event.target.closest(".reading-span, .reading-marker");
      if (!span) return false;
      const from = view.posAtDOM(span.parentNode, Array.prototype.indexOf.call(span.parentNode.childNodes, span));
      const size = span.classList.contains("reading-marker") ? 1 : span.textContent.length;
      view.dispatch(view.state.tr.setSelection(TextSelection.create(view.state.doc, from, from + size)));
      dismissed = null; show(); return true;
    },
    handlePaste(_, event) {
      const data = event.clipboardData;
      if (!data) return false;
      const text = data.getData("text/plain").replace(/\r\n?/g, "\n");
      let saved = null;
      const encoded = data.getData("application/x-ttf-readings+json");
      if (encoded) {
        try {
          const pieces = JSON.parse(encoded);
          if (Array.isArray(pieces) && pieces.every(p => p && typeof p.text === "string" &&
              (p.payload == null || typeof p.payload === "string") && (p.raw == null || typeof p.raw === "string")) &&
              pieces.map(p => p.text).join("") === text) saved = pieces;
        } catch { /* Use the clipboard's plain text for an unknown representation. */ }
      }
      if (saved || mayParse(text)) {
        const id = ++pasteId;
        pendingPaste = view.state.selection.getBookmark();
        // Keep a bookmark mapped through concurrent edits while the native scanner runs.
        const task = api.parse(text, saved).then(parts => {
          if (id !== pasteId || !pendingPaste) return;
          const where = pendingPaste.resolve(view.state.doc);
          pendingPaste = null;
          const nodes = Fragment.fromArray(parts.map(fromPart).filter(Boolean));
          const tr = view.state.tr.replaceWith(where.from, where.to, nodes);
          tr.setSelection(TextSelection.create(tr.doc, where.from + nodes.size));
          view.dispatch(closeHistory(tr).setMeta("parsed", true).scrollIntoView());
        }).catch(error => {
          if (id !== pasteId || !pendingPaste) return;
          const where = pendingPaste.resolve(view.state.doc);
          pendingPaste = null;
          view.dispatch(view.state.tr.insertText(text, where.from, where.to).setMeta("parsed", true));
          api.error(error.message);
        });
        parsing = task;
      } else {
        view.dispatch(view.state.tr.insertText(text).scrollIntoView());
      }
      return true;
    },
    handleDOMEvents: {
      beforeinput(_, event) {
        if (event.isComposing || !event.cancelable) return false;
        const line = event.inputType === "insertParagraph" || event.inputType === "insertLineBreak";
        if (!line && !(event.inputType === "insertText" && /[\r\n]/.test(event.data))) return false;
        event.preventDefault();
        view.dispatch(view.state.tr.insertText(line ? "\n" : event.data.replace(/\r\n?/g, "\n")).scrollIntoView());
        return true;
      },
      copy: (_, event) => copySelection(event, false),
      cut: (_, event) => copySelection(event, true),
      compositionend() { setTimeout(scheduleParsing, 0); return false; },
      drop(_, event) {
        // Only plain text enters from external documents.
        if (event.dataTransfer && !view.dragging) {
          event.preventDefault();
          const at = view.posAtCoords({ left: event.clientX, top: event.clientY });
          if (at) view.dispatch(view.state.tr.insertText(event.dataTransfer.getData("text/plain"), at.pos, at.pos));
          return true;
        }
        return false;
      },
    },
  });

  function mayParse(text) {
    const mode = api.format();
    return mode !== "0" && (mode === "1" ? /[}\\]/.test(text) : /\S\{[^{}]+\}|\{@mark(?:[:}])/.test(text)) && !!text;
  }
  function scheduleParsing() {
    const revision = ++parseRevision;
    if (view.composing) return;
    const snapshot = view.state.doc;
    const jobs = [];
    snapshot.forEach((node, pos) => {
      if (node.isText && !node.marks.length && mayParse(node.text))
        jobs.push(api.parse(node.text).then(parts => ({ pos, parts })));
    });
    if (!jobs.length) return;
    parsing = Promise.all(jobs).then(results => {
      if (revision !== parseRevision || snapshot !== view.state.doc || view.composing) return;
      const replacements = [];
      for (const { pos, parts } of results) {
        let at = pos;
        for (const part of parts) {
          const size = (part.raw ?? part.text).length;
          if (part.payload != null || part.escaped)
            replacements.push({ at, size, node: fromPart(part) });
          at += size;
        }
      }
      if (!replacements.length) return;
      const tr = view.state.tr;
      for (const { at, size, node } of replacements.reverse()) tr.replaceWith(at, at + size, node);
      view.dispatch(tr.setMeta("parsed", true).setMeta("presentation", true).setMeta("addToHistory", false));
    }).catch(error => api.error(error.message));
  }

  function copySelection(event, cut) {
    const { from, to, empty } = view.state.selection;
    if (empty || !event.clipboardData) return false;
    const slice = view.state.doc.content.cut(from, to);
    event.preventDefault();
    event.clipboardData.setData("text/plain", slice.textBetween(0, slice.size));
    const parts = partsOf(slice);
    if (parts.some(p => p.payload != null || p.escaped)) {
      event.clipboardData.setData("application/x-ttf-readings+json", JSON.stringify(parts));
    }
    if (cut) view.dispatch(view.state.tr.deleteSelection().scrollIntoView());
    return true;
  }

  function key() { const s = view.state.selection; return s.from + ":" + s.to; }
  function hide() { ++menuRevision; dismissed = key(); popup.hidden = true; parameter = null; }
  function scheduleMenu() {
    cancelAnimationFrame(frame);
    frame = requestAnimationFrame(() => {
      if (!view.hasFocus() || view.composing || dragging || dismissed === key()) return;
      show();
    });
  }
  function position() {
    if (popup.hidden) return;
    const { from, to } = view.state.selection;
    const a = view.coordsAtPos(from), b = view.coordsAtPos(to);
    const viewport = window.visualViewport;
    const left = viewport?.offsetLeft ?? 0, top = viewport?.offsetTop ?? 0;
    const width = viewport?.width ?? innerWidth, height = viewport?.height ?? innerHeight;
    const box = popup.getBoundingClientRect();
    const below = b.bottom + 8, above = a.top - box.height - 8;
    popup.style.left = Math.max(left + 8, Math.min(a.left, left + width - box.width - 8)) + "px";
    popup.style.top = Math.max(top + 8, Math.min(below + box.height <= top + height || above < top ? below : above,
      top + height - box.height - 8)) + "px";
  }
  function show() {
    const { doc, selection: { from, to, empty } } = view.state;
    if (empty) { hide(); return; }
    const parts = partsOf(doc.content.cut(from, to));
    const text = doc.textBetween(from, to);
    const marked = parts.some(p => p.payload != null);
    if (!text.trim() && !marked) { hide(); return; }
    const version = ++menuRevision;
    title.textContent = text || "위치 표시";
    parameter = null;
    custom.hidden = true; list.hidden = false;
    message.textContent = "";
    remove.hidden = !marked;
    list.replaceChildren();
    const choices = text.trim() ? choicesFor(text, api.language()) : [];
    for (const id of choices) {
      const b = document.createElement("button");
      b.type = "button"; b.dataset.control = id;
      b.textContent = readingLabel(id);
      if (parts.every(p => p.payload === id)) b.setAttribute("aria-pressed", "true");
      list.append(b);
    }
    popup.hidden = false;
    position();
    if (!choices.length) return;
    checkedMenu = api.suggest({ text, documentText: doc.textContent, from: doc.textBetween(0, from).length,
      candidates: choices.filter(id => id.startsWith("@")) }).then(({ blocked, readings }) => {
      if (version !== menuRevision || popup.hidden) return;
      if (blocked) {
        list.replaceChildren(); custom.hidden = true;
        message.textContent = "보호된 코드나 경로입니다. 구간 전체를 선택해 주세요.";
      } else {
        for (const button of list.querySelectorAll("button")) {
          const value = readings[button.dataset.control];
          if (value === null) { button.remove(); continue; }
          if (value && value !== text && !button.dataset.control.startsWith("@break")) {
            const example = document.createElement("small");
            example.textContent = value;
            example.dir = "auto";
            button.append(example);
          }
        }
      }
      position();
    }).catch(error => { if (version === menuRevision) message.textContent = error.message; });
  }
  function apply(payload) {
    const { from, to } = view.state.selection;
    const source = view.state.doc.textBetween(from, to);
    if (payload && new TextEncoder().encode("[[" + source.replace(/[\\{}\[\]]/g,"\\$&") + "]]{" + payload.replace(/[\\{}\[\]]/g,"\\$&") + "}").length > 4096) {
      message.textContent = "선택한 구간이 너무 깁니다. 더 짧게 선택해 주세요."; return;
    }
    const tr = closeHistory(view.state.tr).removeMark(from, to);
    // Markers have no source text. Replacing one removes its zero-width node.
    const markers = [];
    tr.doc.nodesBetween(from, to, (n, at) => { if (n.type === schema.nodes.marker) markers.push(at); });
    for (const at of markers.reverse()) tr.delete(at, at + 1);
    const end = to - markers.length;
    if (payload && from < end) tr.addMark(from, end, readMark(payload));
    tr.setSelection(TextSelection.create(tr.doc, end)).setStoredMarks([]);
    view.dispatch(tr.scrollIntoView()); hide(); view.focus(); api.run();
  }
  list.onclick = async event => {
    const button = event.target.closest("[data-control]");
    if (!button) return;
    const version = menuRevision;
    await checkedMenu;
    if (version !== menuRevision || popup.hidden || !list.contains(button)) return;
    const id = button.dataset.control;
    if (id !== "alias" && id !== "groups") { apply(id); return; }
    parameter = id;
    list.hidden = true; custom.hidden = false;
    custom.querySelector("label").textContent = id === "alias" ? "읽을 발음" : "반복할 묶음 크기 (예: 344)";
    const current = partsOf(view.state.selection.content().content)[0]?.payload || "";
    field.value = "";
    if (id === "alias" && !current.startsWith("@")) field.value = current;
    if (id === "groups" && current.startsWith("@digits:")) field.value = current.slice(8);
    field.inputMode = id === "groups" ? "numeric" : "text";
    field.focus(); field.select(); position();
  };
  custom.onsubmit = event => {
    event.preventDefault();
    const value = field.value;
    if (parameter === "groups" ? !/^[1-9]{1,16}$/.test(value) : !value.trim() || value.startsWith("@")) {
      message.textContent = parameter === "groups" ? "1~9 사이의 숫자를 16개 이내로 입력하세요." : "발음을 입력해 주세요. 첫 글자는 @를 사용할 수 없습니다.";
      field.focus(); return;
    }
    apply(parameter === "groups" ? "@digits:" + value : value);
  };
  remove.onclick = () => apply(null);
  popup.querySelector(".reading-close").onclick = () => { hide(); view.focus(); };
  popup.addEventListener("keydown", event => {
    if (event.key === "Escape" && !event.isComposing) { event.preventDefault(); hide(); view.focus(); }
  });
  host.addEventListener("pointerdown", () => { dragging = true; popup.hidden = true; dismissed = null; });
  const endDrag = () => { if (dragging) { dragging = false; scheduleMenu(); } };
  document.addEventListener("pointerup", endDrag);
  document.addEventListener("pointercancel", endDrag);
  // Some touch browsers end a long press with only a caret. Let native range
  // selection and scrolling take precedence, then select the word if needed.
  let press;
  host.addEventListener("touchstart", event => {
    const finger = event.touches[0];
    press = event.touches.length === 1 ? { x: finger.clientX, y: finger.clientY, time: event.timeStamp } : null;
  }, { passive: true });
  host.addEventListener("touchmove", event => {
    const finger = event.touches[0];
    if (press && Math.hypot(finger.clientX - press.x, finger.clientY - press.y) > 8) press = null;
  }, { passive: true });
  host.addEventListener("touchcancel", () => { press = null; });
  host.addEventListener("touchend", event => {
    const start = press;
    press = null;
    if (!start || event.timeStamp - start.time < 500 || !event.cancelable || !Intl.Segmenter ||
        !document.getSelection()?.isCollapsed || view.composing) return;
    const hit = view.posAtCoords({ left: start.x, top: start.y });
    if (!hit) return;
    const doc = view.state.doc;
    const { node, offset } = doc.childAfter(hit.pos);
    if (!node?.isText) return;
    const segment = new Intl.Segmenter(api.language(), { granularity: "word" })
      .segment(node.text).containing(hit.pos - offset);
    if (!segment?.isWordLike) return;
    event.preventDefault();
    const from = offset + segment.index;
    view.dispatch(view.state.tr.setSelection(TextSelection.create(doc, from, from + segment.segment.length)));
    view.focus(); dismissed = null; show();
  }, { passive: false });
  host.addEventListener("contextmenu", event => {
    if (!view.state.selection.empty) { event.preventDefault(); dismissed = null; show(); }
  });
  document.addEventListener("pointerdown", e => { if (!popup.contains(e.target) && !host.contains(e.target)) hide(); });
  document.addEventListener("focusin", e => { if (!popup.contains(e.target) && !host.contains(e.target)) hide(); });
  window.addEventListener("resize", position);
  window.addEventListener("scroll", position, true);
  window.visualViewport?.addEventListener("resize", position);

  return {
    get hasContent() { return view.state.doc.content.size > 0; },
    get text() { return view.state.doc.textContent; },
    get parts() { return partsOf(view.state.doc.content); },
    get pending() { return parsing; },
    setText(text) {
      pasteId++; pendingPaste = null; parseRevision++;
      const tr = closeHistory(view.state.tr).replaceWith(0, view.state.doc.content.size, text ? schema.text(text) : []);
      view.dispatch(tr); hide();
    },
    focus: () => view.focus(), parse: scheduleParsing,
  };
}
