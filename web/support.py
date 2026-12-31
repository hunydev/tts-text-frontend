"""Facts for the language pages, from the status data of the workbench: open limits, controls, pending reviews."""
import json
from pathlib import Path

web = Path(__file__).resolve().parent
data = json.loads((web.parent / "tools/web/language_support.json").read_text(encoding="utf-8"))
first = lambda want: want[0] if isinstance(want, list) else want
out = {
    "open": [{k: v for k, v in (("lang", e["lang"]), ("text", e["text"]), ("want", first(e["want"])),
                                ("request", e.get("request"))) if v}
             for e in data["limits"]
             if e.get("text") and e.get("want") and not any(e.get(k) for k in ("state", "fixed", "annotated"))],
    "controls": [{k: c[k] for k in ("id", "text", "only") if k in c} for c in data["controls"]],
    "review": sorted({e["lang"] for e in data["limits"] if e.get("state") == "review"}),
}
(web / "support.json").write_text(json.dumps(out, ensure_ascii=False), encoding="utf-8")
