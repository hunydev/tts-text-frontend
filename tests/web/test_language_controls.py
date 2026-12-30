"""Every control of the /languages table is accepted by every built language pack.

pt-PT rejected 11 of 29 controls from its first day (2026-12-29) while its support notes said
"full": the table showed it, no test did. Usage: test_language_controls.py LIBRARY RESOURCES
"""

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/web"))
from language_status import packs, probe  # noqa: E402

KEPT = {"literal", "preserve", "skip", "join"}  # controls that need not change the text they hold


def main():
    library, resources = Path(sys.argv[1]), Path(sys.argv[2])
    items = json.loads((ROOT / "tools/web/language_support.json").read_text(encoding="utf-8"))["controls"]
    tags = [p["tag"] for p in packs()]
    results = probe(library, resources, tags, items, "annotated")
    failures, checked = [], 0
    for tag in tags:
        for item in items:
            row = results[tag].get(item["id"])
            if row is None:
                continue
            checked += 1
            if row.get("error"):
                failures.append(f"{tag} {row.get('input')}: {row['error']}")
            elif item["id"] not in KEPT and any(c.isdigit() for c in row["output"]):
                failures.append(f"{tag} {row['input']}: left unread as {row['output']}")
    if not checked or failures:
        sys.exit("\n".join(failures) or "nothing checked")
    print(f"{checked} controls in {len(tags)} languages")


if __name__ == "__main__":
    main()
