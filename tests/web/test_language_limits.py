"""The /languages limit list is well formed, and what it records as fixed still reads that way.

Usage: test_language_limits.py LIBRARY RESOURCES
"""

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/web"))
from language_status import limits, packs  # noqa: E402

PERSON = {"open", "policy", "decide", "review"}  # states a person sets; the engine sets the others


def main():
    library, resources = Path(sys.argv[1]), Path(sys.argv[2])
    support = json.loads((ROOT / "tools/web/language_support.json").read_text(encoding="utf-8"))
    entries, tags = support["limits"], [p["tag"] for p in packs()]
    failures, seen = [], set()
    for entry in entries:
        name = f"{entry['lang']} {entry['area']}"
        if (entry["lang"], entry["area"]) in seen:
            failures.append(f"{name}: listed twice")
        seen.add((entry["lang"], entry["area"]))
        if entry["lang"] not in tags:
            failures.append(f"{name}: no such pack")
        judged = ("want" in entry) + ("left" in entry)
        if judged + ("state" in entry) != 1 or (judged and "text" not in entry):
            failures.append(f"{name}: needs text with one of want or left, or a state")
        if "state" in entry and entry["state"] not in PERSON:
            failures.append(f"{name}: state {entry['state']} is not a person's to set")
        if entry.get("fixed") and "want" not in entry:
            failures.append(f"{name}: a fixed limit needs its reading in want")
    failures += [f"{tag}: no limit listed" for tag in tags if tag not in {e["lang"] for e in entries}]
    if failures:
        sys.exit("\n".join(failures))
    rows = limits(library, resources, entries)
    for row in rows:
        if row["state"] == "broken":
            failures.append(f"{row['lang']} {row['text']}: {row.get('output') or row.get('error')}, not {row['want']}")
        elif row["state"] == "fixed" and not row.get("fixed"):
            print(f"now fixed, add its date: {row['lang']} {row['area']}")
    if failures:
        sys.exit("\n".join(failures))
    print(f"{len(rows)} limits, {sum(r['state'] == 'fixed' for r in rows)} fixed")


if __name__ == "__main__":
    main()
