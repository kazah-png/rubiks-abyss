#!/usr/bin/env python3
"""Fail when a relative Markdown link points at a file that does not exist."""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
LINK = re.compile(r"\[[^\]]*\]\(([^)]+)\)")
SKIP_PREFIXES = ("http://", "https://", "mailto:", "#", "bionic-attached:")


def main() -> int:
    broken: list[str] = []
    for document in ROOT.rglob("*.md"):
        if any(part in {".git", "build", "node_modules", ".lake", "target"} for part in document.parts):
            continue
        text = document.read_text(encoding="utf-8", errors="replace")
        for target in LINK.findall(text):
            target = target.split("#", 1)[0].strip()
            if not target or target.startswith(SKIP_PREFIXES):
                continue
            candidate = (document.parent / target).resolve()
            if not candidate.exists():
                broken.append(f"{document.relative_to(ROOT)}: {target}")
    if broken:
        print("broken relative links:")
        for entry in broken:
            print("  " + entry)
        return 1
    print("all relative Markdown links resolve")
    return 0


if __name__ == "__main__":
    sys.exit(main())
