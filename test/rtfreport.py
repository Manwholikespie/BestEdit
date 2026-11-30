#!/usr/bin/env python3
#
# 2026 November 11
#
# Summarize the output of the RTF test.  See test/rtftest.c.
#
# Usage:
#
#     rtfreport.py RESULT.TSV [TEXTDIR]
#
# RESULT.TSV is the output of the test: one line per file.  If TEXTDIR
# is given, it is the directory into which the test wrote the text of
# each file as BestEdit displays it.  That text is compared against the
# text found by the small RTF reader in rtfreader.py, which shares no
# code with the RTF reader inside of Cocoa that BestEdit uses.  A
# letter or digit that this script finds in a file, but that BestEdit
# does not display, is text that would be lost from the file.  (Text
# set in a symbol font is ignored, as are bytes above 127 that appear
# in a file unescaped, which is not valid RTF, unless they are UTF-8.)
#
# In the test output, the name of a formatting change ends in "~" if
# the change has no visible effect.  Those are counted separately.
#
# The exit code is zero unless a file could not be read, could not be
# saved, or lost text when saved.
#
from __future__ import annotations

import collections
import sys
import unicodedata
from pathlib import Path

from rtfreader import rtf_text

Rows = list[list[str]]
IndexedRows = list[tuple[int, list[str]]]


def letters(text: str) -> collections.Counter[str]:
    """Return a count of each letter and digit in text."""
    text = unicodedata.normalize("NFKC", text)
    return collections.Counter(c for c in text if c.isalnum())


def tally(ok: IndexedRows, title: str, col: int, ignore: tuple[str, ...] = ()) -> None:
    seen = collections.Counter()
    hidden = collections.Counter()
    clean = same_look = 0
    for _, row in ok:
        keys = [k for k in row[col].split(",") if k != "-" and k not in ignore]
        if not keys:
            clean += 1
        elif all(k.endswith("~") for k in keys):
            same_look += 1
        for k in keys:
            (hidden if k.endswith("~") else seen)[k.rstrip("~")] += 1
    print(f"{title}:")
    print(
        f"  {clean} files identical, {same_look} more look the same, {len(ok) - clean - same_look} differ"
    )
    for name, n in seen.most_common():
        print(f"    visible:   {name:<40} {n} files")
    for name, n in hidden.most_common():
        print(f"    invisible: {name:<40} {n} files")


def compare_letters(ok: IndexedRows, textdir: Path) -> None:
    missing_files = []
    total = absent = 0
    for i, row in ok:
        try:
            ours = (textdir / f"{i}.txt").read_text(encoding="utf-8")
            theirs = rtf_text(Path(row[11]).read_bytes())
        except OSError:
            continue
        want = letters(theirs)
        gone = want - letters(ours)
        count = sum(want.values())
        missing = sum(gone.values())
        total += count
        absent += missing
        if missing:
            missing_files.append((missing, count, row[11], "".join(sorted(gone))[:40]))
    print(f"letters and digits found by the independent reader: {total:,}")
    print(f"  of which BestEdit does not display: {absent:,} in {len(missing_files)} files")
    for n, t, path, sample in sorted(missing_files, reverse=True)[:25]:
        print(f"  {n:6d} of {t:<8d} {path}  [{sample}]")


def read_rows(path: str) -> Rows:
    rows = []
    with open(path, encoding="utf-8", errors="replace") as stream:
        for line in stream:
            fields = line.rstrip("\n").split("\t")
            if len(fields) >= 12:
                rows.append(fields)
    return rows


def report_text(ok: IndexedRows) -> int:
    changed = sum(1 for _, row in ok if row[5] != "1")
    print(f"text displayed differs from text read: {changed}")
    lost_text = [row for _, row in ok if row[6] != "1"]
    print(f"text changed by saving and reading back: {len(lost_text)}")
    for row in lost_text[:20]:
        print(f"  attachments={row[4]}  {row[11]}")
    attached = sum(1 for _, row in ok if row[4] != "0")
    print(f"files with attachments: {attached}")
    return len(lost_text)


def main() -> int:
    rows = read_rows(sys.argv[1])
    status = collections.Counter(row[0] for row in rows)
    ok = [(i, row) for i, row in enumerate(rows) if row[0] == "ok"]
    words = sum(int(row[2]) for _, row in ok)
    print(f"{len(rows)} files, {words:,} words")
    for name, n in status.most_common():
        print(f"  {name:<14} {n}")

    lost = report_text(ok)
    tally(ok, "formatting, when displayed", 7)
    tally(ok, "formatting, after saving and reading back", 8)
    tally(
        ok,
        "document properties, after saving and reading back",
        9,
        ignore=("CocoaRTFVersion", "TextScaling"),
    )
    unstable = sum(1 for _, row in ok if row[10] != "1")
    print(f"second save not byte-for-byte the same as the first: {unstable}")
    if len(sys.argv) > 2:
        compare_letters(ok, Path(sys.argv[2]))

    failed = sum(n for name, n in status.items() if name not in ("ok", "unreadable"))
    return int(bool(failed or lost))


if __name__ == "__main__":
    sys.exit(main())
