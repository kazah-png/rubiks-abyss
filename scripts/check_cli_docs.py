#!/usr/bin/env python3
"""Cross-check that the commands and flags documented for the CLI exist in the source."""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DOC = ROOT / "docs" / "development" / "cli.md"
SOURCES = list((ROOT / "apps" / "cli" / "src").glob("*.cpp"))

COMMANDS = {"solve", "scramble", "validate", "inspect", "replay", "benchmark",
            "experiment", "analyze", "export", "discover", "version", "help"}


def main() -> int:
    if not DOC.exists():
        print(f"missing {DOC.relative_to(ROOT)}")
        return 1
    text = DOC.read_text(encoding="utf-8")
    source = "\n".join(path.read_text(encoding="utf-8") for path in SOURCES)

    documented = set(re.findall(r"(?:^|`|\s)abyss ([a-z][a-z-]+)", text, flags=re.MULTILINE))
    unknown = documented - COMMANDS
    if unknown:
        print("documented commands that do not exist: " + ", ".join(sorted(unknown)))
        return 1

    documented_flags = set(re.findall(r"`(--[a-z-]+)", text))
    missing = {flag for flag in documented_flags if f'"{flag}"' not in source}
    if missing:
        print("documented flags that the CLI does not parse: " + ", ".join(sorted(missing)))
        return 1

    print(f"cli docs consistent ({len(documented)} commands, {len(documented_flags)} flags)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
