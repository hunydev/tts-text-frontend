"""Pin the static page to the exact JavaScript and CSS it was built with."""
from hashlib import sha256
from pathlib import Path
import re
import sys

dist = Path(sys.argv[1])
page = dist / "index.html"
html = page.read_text(encoding="utf-8")
for name in ("app.js", "style.css"):
    asset = dist / name
    contents = asset.read_bytes()
    digest = sha256(contents).hexdigest()[:16]
    versioned = asset.with_stem(f"{asset.stem}.{digest}")
    reference = f'"./{name}"'
    if html.count(reference) != 1:
        raise SystemExit(f"Expected one reference to {name} in the source HTML")
    versioned.write_bytes(contents)
    html = html.replace(reference, f'"./{versioned.name}"')
    # An incremental dist should contain the same files as a clean build.
    generated_name = re.compile(rf"{asset.stem}\.[0-9a-f]{{16}}{re.escape(asset.suffix)}")
    for previous in dist.glob(f"{asset.stem}.*{asset.suffix}"):
        if previous != versioned and generated_name.fullmatch(previous.name):
            previous.unlink()
page.write_text(html, encoding="utf-8")
