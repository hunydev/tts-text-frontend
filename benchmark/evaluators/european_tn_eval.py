#!/usr/bin/env python3
"""Score a European pack on a TN set in span markup (local data, docs/european-stage0.ko.md).

  python3 -I benchmark/evaluators/european_tn_eval.py SET.tsv --tag es-ES --library LIB --resources DIR
      [--request es-ES ...] [--misses FILE] [--quiet]

SET lines are category<TAB>markup<TAB>note, markup {written|reading}: a/b whole readings, [x,y] one of,
(x) optional. Each sentence is normalized (speech output) in every request language. Text is folded to
words: NFKC, lower case, punctuation and hyphens as spaces. A span is right when one of its readings
stands as whole words in the output, after the span before it. A sentence is right when the whole output
is the sentence with one reading of each span and nothing else changed. --quiet prints totals only, for a
held-out set: no sentence, no category."""
import argparse
import collections
import itertools
import json
import re
import sys
import unicodedata
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def words(text):
    text = unicodedata.normalize("NFKC", text).lower().replace("’", "'")
    return re.findall(r"[^\W_]+(?:'[^\W_]+)*", text)


def readings(markup):
    out = []
    for whole in re.split(r"/(?![^\[]*\])", markup):
        parts = []
        for piece in re.split(r"(\[[^\]]*\]|\([^)]*\))", whole):
            if piece.startswith("["):
                parts.append(piece[1:-1].split(","))
            elif piece.startswith("("):
                parts.append(["", piece[1:-1]])
            else:
                parts.append([piece])
        out += [words(" ".join(c)) for c in itertools.product(*parts)]
    return [list(x) for x in dict.fromkeys(tuple(r) for r in out if r)]


def find(output, options, start):
    best = None
    for option in options:
        for i in range(start, len(output) - len(option) + 1):
            if output[i:i + len(option)] == option:
                if best is None or i < best[0] or (i == best[0] and len(option) > best[1] - best[0]):
                    best = (i, i + len(option))
                break
    return best


def exact(output, pieces):
    ends = {0}
    for literal, options in pieces:
        ends = {e + len(literal) for e in ends if output[e:e + len(literal)] == literal}
        if options is not None:
            ends = {e + len(o) for e in ends for o in options if output[e:e + len(o)] == o}
    return len(output) in ends


def main():
    a = argparse.ArgumentParser()
    a.add_argument("set")
    a.add_argument("--tag", required=True)
    a.add_argument("--library", required=True)
    a.add_argument("--resources", required=True)
    a.add_argument("--request", action="append")
    a.add_argument("--misses")
    a.add_argument("--quiet", action="store_true")
    a = a.parse_args()
    sys.path.insert(0, str(ROOT / "tools/web"))
    import native
    rows = [line.rstrip("\r\n").split("\t") for line in open(a.set, encoding="utf-8") if line.strip()]
    misses = []
    for request in a.request or [a.tag, "ko-KR", "en-US"]:
        engine = native.Engine(Path(a.library).resolve(), Path(a.resources).resolve(),
                               dict(default_language=request, output_mode="speech"))
        spans, ok, by, right = 0, 0, collections.Counter(), 0
        total = collections.Counter()
        for number, (category, markup, *_) in enumerate(rows, 1):
            chunks = re.split(r"\{([^{}|]*)\|([^{}]*)\}", markup)
            text = "".join(c for i, c in enumerate(chunks) if i % 3 != 2)
            output = engine.normalize(text.encode())["text"]
            out, at, pieces = words(output), 0, []
            for i in range(0, len(chunks), 3):
                options = readings(chunks[i + 2]) if i + 1 < len(chunks) else None
                pieces.append((words(chunks[i]), options))
                if options is None:
                    continue
                spans += 1
                total[category] += 1
                hit = find(out, options, at)
                if hit:
                    ok += 1
                    by[category] += 1
                    at = hit[1]
                else:
                    misses.append(dict(request=request, line=number, category=category, written=chunks[i + 1],
                                       expected=chunks[i + 2], text=text, output=output))
            whole = exact(out, pieces)
            right += whole
            if not whole and not (misses and misses[-1]["line"] == number and misses[-1]["request"] == request):
                misses.append(dict(request=request, line=number, category="outside", written="", expected="",
                                   text=text, output=output))
        print(f"{request}: spans {ok}/{spans} = {ok / spans:.1%}, sentences {right}/{len(rows)} = {right / len(rows):.1%}")
        if not a.quiet:
            print("   " + " ".join(f"{c} {by[c]}/{total[c]}" for c in sorted(total)))
    if a.misses and not a.quiet:
        Path(a.misses).write_text("\n".join(json.dumps(m, ensure_ascii=False) for m in misses) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
