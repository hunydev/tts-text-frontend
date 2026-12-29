#!/usr/bin/env python3
"""Rebuild the sentence_gram rows of resources/common/latin-language.tsv from its sentence_word rows.

  python3 tools/quality/build_sentence_grams.py [--check] [FILE]

Run it after changing a sentence_word row. A group of three letters (with the word edges ^ and $) gets,
per language, 1.5 times the binary logarithm of its frequency over the lowest one, 0-9."""
import collections
import math
import sys
from pathlib import Path

LANGUAGES = ["en", "es", "pt", "it", "fr", "de", "vi"]
SMOOTHING, FLOOR = 0.3, 2


def grams(word):
    padded = "^" + word + "$"
    return [padded[i:i + 3] for i in range(len(padded) - 2)]


def table(words):
    count = {l: collections.Counter() for l in LANGUAGES}
    for word, value in words:
        if len(word) > 1:
            for item in value.split(","):
                count[item[:2]].update(grams(word))
    keys = sorted(set().union(*count.values()))
    total = {l: sum(c.values()) + SMOOTHING * len(keys) for l, c in count.items()}
    for key in keys:
        if sum(count[l][key] for l in LANGUAGES) < FLOOR:
            continue
        log = {l: math.log2((count[l][key] + SMOOTHING) / total[l]) for l in LANGUAGES}
        low = min(log.values())
        weight = {l: min(9, round((log[l] - low) * 1.5)) for l in LANGUAGES}
        if max(weight.values()) >= 3:
            yield key, ",".join(f"{l}{weight[l]}" for l in LANGUAGES if weight[l])


def main():
    args = [a for a in sys.argv[1:] if a != "--check"]
    path = Path(args[0]) if args else Path(__file__).resolve().parents[2] / "resources/common/latin-language.tsv"
    old = path.read_text(encoding="utf-8")
    lines = [l for l in old.splitlines() if not l.startswith("sentence_gram\t")]
    words = [l.split("\t")[2:4] for l in lines if l.startswith("sentence_word\t")]
    new = "\n".join(lines + [f"sentence_gram\t*\t{k}\t{v}" for k, v in table(words)]) + "\n"
    if "--check" in sys.argv:
        print("current" if new == old else "stale: run tools/quality/build_sentence_grams.py")
        return new != old
    path.write_text(new, encoding="utf-8", newline="\n")
    print(sum(l.startswith("sentence_gram") for l in new.splitlines()), "groups from", len(words), "words")
    return 0


if __name__ == "__main__":
    sys.exit(main())
