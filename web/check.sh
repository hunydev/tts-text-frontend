#!/usr/bin/env bash
# Serve a built page (web/build.sh) and compare it in Chromium with a native CLI of the same revision.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
dist=${1:?usage: web/check.sh DIST NATIVE_TTF [PORT]} cli=$(realpath "${2:?native ttf}") port=${3:-4173}
python3 -m http.server "$port" --bind 127.0.0.1 --directory "$dist" > /dev/null 2>&1 &
server=$!
trap 'kill "$server"' EXIT
for _ in $(seq 1 50); do
  curl -fs "http://127.0.0.1:$port/version.json" > /dev/null && break
  sleep 0.2
done
node "$root/tests/web/wasm.cjs" "http://127.0.0.1:$port" "$cli"
node "$root/tests/web/reading-editor.cjs" "http://127.0.0.1:$port"
node "$root/tests/web/pages.cjs" "http://127.0.0.1:$port" "$cli"
