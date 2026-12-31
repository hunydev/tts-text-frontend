"""Pin each static entry point to the exact assets it loads."""
from hashlib import sha256
from pathlib import Path
import re
import sys

dist = Path(sys.argv[1])
versions = {}


def pin(name, dependencies=()):
    path = dist / name
    data = path.read_bytes()
    for dependency in dependencies:
        # Match a quoted filename, allowing the relative prefix in ES imports.
        pattern = rb'(["\x27])((?:\./)?)' + re.escape(dependency.encode()) + rb'\1'
        data, count = re.subn(pattern, lambda m: m[1] + m[2] + versions[dependency].encode() + m[1], data)
        if not count:
            raise SystemExit(f"Missing {dependency} reference in {name}")
    if path.suffix == ".html":
        path.write_bytes(data)
        return
    digest = sha256(data).hexdigest()[:16]
    versioned = path.with_stem(f"{path.stem}.{digest}")
    versioned.write_bytes(data)
    versions[name] = versioned.name
    generated_name = re.compile(rf"{re.escape(path.stem)}\.[0-9a-f]{{16}}{re.escape(path.suffix)}")
    for previous in dist.glob(f"{path.stem}.*{path.suffix}"):
        if previous != versioned and generated_name.fullmatch(previous.name):
            previous.unlink()


pin("engine.wasm")
pin("engine.mjs", ["engine.wasm"])
pin("resources.gz")
pin("worker.js", ["engine.mjs", "resources.gz"])
for script in ("app.js", "languages.js", "controls.js"):
    pin(script, ["worker.js"])
pin("style.css")
pin("seal.png")
for page, script in (("index.html", "app.js"), ("languages.html", "languages.js"), ("controls.html", "controls.js")):
    pin(page, [script, "style.css", "seal.png"])
