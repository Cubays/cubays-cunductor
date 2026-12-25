"""Holds the list of commands Cunductor does not run (requests/src/refused_commands.h) against the commands of an installed Cubase.

Usage: python -I check_commands.py [list]
  list: a .json with all "commands" that cunductor_find gave for {"what":"commands"}: the names as they are in a running Cubase. Or a
  Key Commands.xml, which keeps some commands under an older category, so that there only the name counts. Without it: the newest
  Key Commands.xml of %APPDATA%/Steinberg.

Exit code 1: a name of the list is not in Cubase any more. It also prints the commands that are run although a word in their name
makes one think of a window or a file: to be looked through when Cubase has a new version. Reads only; prints names, writes nothing.
"""
from __future__ import annotations

import json
import os
import re
import sys
from html import unescape
from pathlib import Path

HEADER = Path(__file__).resolve().parents[1] / "requests" / "src" / "refused_commands.h"
ROW = re.compile(r'\{ "([^"]*)", "([^"]*)", Refused::(\w+) \}')
SUSPICIOUS = re.compile(r"dialog|setup|settings|open|edit |panel|save|load|import|export|browser|window|assistant|record|configuration|new ", re.I)


def tables(text: str) -> tuple[list[tuple[str, str, str]], list[tuple[str, str, str]]]:
    """(refused, not refused) as the header has them."""
    head, tail = text.split("kNotRefused", 1)
    return ROW.findall(head), ROW.findall(tail)


def commands_of(xml: str) -> list[tuple[str, str]]:
    """(category, name) of every command, without the macros. A category has its name before its list of commands."""
    out, category, lists = [], "", []
    for m in re.finditer(r'<list name="(\w+)"[^>]*?(/?)>|<string name="Name" value="([^"]*)"|</list>', xml):
        if m.group(1):
            if m.group(1) == "Macros":
                break
            if not m.group(2):
                lists.append(m.group(1))        # a command with several keys has a list of its own
        elif m.group(3) is None:
            lists.pop()
        elif lists[-1] == "Commands":
            if category != "Macro":
                out.append((category, unescape(m.group(3))))
        else:
            category = unescape(m.group(3))
    return out


def refused_by_name(name: str) -> bool:
    """As opens() in commands.cpp, without the names of other languages."""
    if name.endswith(("...", "\u2026")):
        return True
    if name.endswith(" in Lower Zone"):
        return False
    rest = name.split(": ", 1)[1] if ": " in name else ""
    return name.startswith(("Open", "Rename")) or rest.startswith(("Open", "Rename")) or name.endswith(("Setup", " Settings", "Dialog"))


def check(refused, allowed, commands, moved=False) -> tuple[list[str], list[str]]:
    """(names of the lists that Cubase does not have, commands that are run and sound as if they should not be)
    moved: the category of a command can be an older one."""
    there = set(commands)
    names = {n for _, n in commands} if moved else set()
    categories = {c for c, _ in commands}
    gone = [f"{c}/{n}" for c, n, _ in refused + allowed if (c not in categories if n == "*" else (c, n) not in there and n not in names)]
    no = {(c, n) for c, n, _ in refused}
    yes = {(c, n) for c, n, _ in allowed}
    runs = [(c, n) for c, n in commands if (c, n) in yes or not ((c, n) in no or (c, "*") in no or refused_by_name(n))]
    return gone, [f"{c}/{n}" for c, n in runs if c != "Preferences" and SUSPICIOUS.search(n)]


def newest() -> Path | None:
    files = sorted(Path(os.environ.get("APPDATA", "")).glob("Steinberg/Cubase */Key Commands.xml"), key=lambda p: p.stat().st_mtime)
    return files[-1] if files else None


def main() -> int:
    path = Path(sys.argv[1]) if len(sys.argv) > 1 else newest()
    if not path or not path.is_file():
        print("no list of commands", file=sys.stderr)
        return 2
    refused, allowed = tables(HEADER.read_text(encoding="utf-8"))
    text, xml = path.read_text(encoding="utf-8", errors="replace"), path.suffix.lower() == ".xml"
    commands = commands_of(text) if xml else [tuple(c["id"].split("/", 1)) for c in json.loads(text) if "macro" not in c]
    gone, look = check(refused, allowed, commands, xml)
    print(f"{len(commands)} commands, {len(refused)} rows of refused ones")
    for name in gone:
        print("NOT THERE", name)
    for name in look:
        print("runs     ", name)
    return 1 if gone else 0


if __name__ == "__main__":
    sys.exit(main())
