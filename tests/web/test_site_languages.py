"""The language list of the static page (web/static/index.html) names every built pack."""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
page = (ROOT / "web/static/index.html").read_text(encoding="utf-8")
listed = re.findall(r'<option value="([^"]+)"', page.split('id="language"', 1)[1].split("</select>", 1)[0])
built = sorted(path.parent.name for path in (ROOT / "languages").glob("*/pack.c"))
if sorted(listed) != built:
    sys.exit(f"page only: {sorted(set(listed) - set(built))}, pack only: {sorted(set(built) - set(listed))}")
print(f"{len(built)} languages")
