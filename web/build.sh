#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
build=${1:-"$root/build-web"}
emcmake cmake -S "$root" -B "$build" -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release \
  -DTTF_DEFAULT_RESOURCE_ROOT=/resources
cmake --build "$build" --target ttf_web --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
site="$build/site"
# Serve the resource bundle compressed under an explicit name, including on hosts that
# don't apply HTTP compression to .data. The worker expands it before opening the module.
gzip -n -9 -c "$site/engine.data" > "$site/resources.gz"
# Keep CMake's intermediate .data in place so incremental rebuilds remain valid.
dist="$build/dist"
mkdir -p "$dist"
cp "$root"/web/static/* "$site"/engine.{mjs,wasm} "$site/resources.gz" "$dist/"
npm ci --prefix "$root/web" --no-audit --no-fund
python3 "$root/web/support.py"
npm --prefix "$root/web" run bundle -- --outdir="$(cd "$dist" && pwd)"
python3 "$root/web/version_ui.py" "$dist"
# The revision the page runs: https://ttf.huny.dev/version.json
commit=${SITE_COMMIT:-$(git -C "$root" rev-parse HEAD)}
printf '{"commit":"%s"}\n' "$commit" > "$dist/version.json"
cat "$root/LICENSE" "$root/resources/unicode-fallback/LICENSE-UNICODE.txt" \
    "$root/resources/languages/ko-KR/cjk/UNICODE-LICENSE.txt" \
    "$root/resources/languages/ko-KR"/{cjk,pronunciation,loanwords}/STDICT-LICENSE.txt > "$dist/licenses.txt"
# Include the bundled editor dependencies' notices in the existing license page.
for notice in "$root"/web/node_modules/{prosemirror-*,orderedmap,rope-sequence,w3c-keyname}/LICENSE; do
  printf '\n%s\n' "$(basename "$(dirname "$notice")")" >> "$dist/licenses.txt"
  cat "$notice" >> "$dist/licenses.txt"
done
