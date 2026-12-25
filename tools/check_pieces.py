#!/usr/bin/env python3
"""Keeps Cunductor's pieces apart (each is a library of its own; the table below says who may use whom).

    python -I mods/cunductor/tools/check_pieces.py [--root <mods/cunductor>]

One line per finding, "file:line: rule: text". Exit 0 = clean (warnings are hints), 1 = findings, 2 = cannot run.
Pieces that do not exist yet are skipped: they arrive one by one.
"""
import os
import posixpath
import re
import sys

# --- the table ----------------------------------------------------------------------------------------------------
# piece -> what it may use. "tap/reader" is one part of a piece; a bare name is the whole piece.
ALLOWED = {
    "main": {"link", "requests", "host", "edit", "panel"},
    "requests": {"wire", "host", "edit", "panel", "presets", "words"},
    "words": set(),
    "wire": set(),
    "link": {"wire"},
    "host": {"words"},
    "helper": {"wire", "tap/reader", "tap/measure", "compare"},
    "edit": {"words"},
    "panel": {"words"},
    "tap": set(),
    "compare": {"tap/measure"},
    "presets": {"wire"},
}
SDK_PIECES = {"main", "host", "panel"}  # may link cubays_sdk and include cubays.h; main and panel are narrowed below
ENTRY_POINT = re.compile(r"\bCubaysMod(?:Main|Exit)\b")  # the main files that may touch CuHost
PANEL_PREFIXES = ("canvas", "draw", "floatWindow")     # CuHost functions panel may call ...
PANEL_CALLS = {"measureText", "pushClip", "popClip", "styleColor", "skinColor", "iconGlyph",
                 "zoneTabRegisterIn",                      # ... its tab
                 "log", "postToUi"}                      # ... and the two every window needs to report and defer
PROBE_ALLOWED = {"probeKey"}                             # an SDK name, not probe code
LONG_LINES = 500                                         # a hint only: long is no fault by itself
HELPER_LINES = 8                                         # a shared body longer than this is a second copy
# ------------------------------------------------------------------------------------------------------------------

CPP = (".h", ".hpp", ".cpp", ".cc", ".c", ".inl")
SKIP_DIRS = {"build", "dist", "out", "third_party", "__pycache__", ".git"}
SDK_COPY = {"sdk", "cmake"}              # at the root of the public repository: the copy of the Cubays SDK and its build rules
CMAKE_KEYWORDS = {"PUBLIC", "PRIVATE", "INTERFACE", "STATIC", "SHARED", "MODULE", "OBJECT", "SYSTEM", "BEFORE", "AFTER",
                  "EXCLUDE_FROM_ALL", "WIN32", "STATIC_CRT", "SOURCES", "LINK", "LIBS", "TEST"}
LEXEME = re.compile(r'//[^\n]*|/\*.*?\*/|(?<![\w])(?:u8|[uUL])?R"([^(\s]*)\(.*?\)\1"|"(?:\\.|[^"\\\n])*"'
                    r"|(?<![0-9A-Fa-f])'(?:\\.|[^'\\\n])+'", re.S)


def blank(text):
    return re.sub(r"[^\n]", " ", text)


def strip_cpp(text):
    """(code without comments, code without comments and string contents), both as long as the input."""
    code = LEXEME.sub(lambda m: blank(m[0]) if m[0][0] == "/" else m[0], text)
    bare = LEXEME.sub(lambda m: blank(m[0]), text)
    return code, bare


def line_of(text, pos):
    return text.count("\n", 0, pos) + 1


def cmake_commands(text):
    """(command, [(argument, line)]) for every command; comments dropped."""
    text = re.sub(r'("(?:\\.|[^"\\])*")|#[^\n]*', lambda m: m[1] or "", text)
    for m in re.finditer(r"^[ \t]*(\w+)[ \t]*\(", text, re.M):
        depth, pos = 1, m.end()
        args = []
        for a in re.compile(r'"(?:\\.|[^"\\])*"|[()]|[^\s()"]+').finditer(text, pos):
            if a[0] == "(":
                depth += 1
            elif a[0] == ")":
                depth -= 1
                if not depth:
                    break
            else:
                args.append((a[0].strip('"'), line_of(text, a.start())))
        yield m[1].lower(), args


class Tree:
    def __init__(self, root):
        self.root = os.path.abspath(root).replace("\\", "/")
        self.files = {}  # path relative to the root -> text
        for folder, dirs, names in os.walk(self.root):
            skip = SKIP_DIRS | SDK_COPY if folder == self.root else SKIP_DIRS
            dirs[:] = sorted(d for d in dirs if d not in skip and not d.startswith("build-"))
            for name in sorted(names):
                if name.endswith(CPP + (".py", ".cmake")) or name == "CMakeLists.txt":
                    path = os.path.join(folder, name).replace("\\", "/")
                    with open(path, encoding="utf-8-sig", errors="replace") as f:
                        self.files[path[len(self.root) + 1:]] = f.read()
        self.findings = []  # (path, line, rule, text, is_warning)

    def add(self, path, line, rule, text, warning=False):
        self.findings.append((path, line, rule, text, warning))

    def shown(self, path):
        return "/".join(self.root.split("/")[-2:] + [path])


def part_of(path):
    """'edit/src/x.cpp' -> ('edit', 'edit'); 'tap/measure/include/..' -> ('tap', 'tap/measure')."""
    bits = path.split("/")
    if len(bits) < 2 or bits[0] == "src":
        return "main", "main"
    sub = len(bits) > 2 and bits[1] not in ("src", "include", "tests")
    return bits[0], f"{bits[0]}/{bits[1]}" if sub else bits[0]


def is_public(path):
    return "include" in path.split("/")[:-1]


def is_product(path):
    return not path.startswith("tools/") and "tests" not in path.split("/")[:-1]


def use(tree, path, line, user, used, how):
    """One dependency of the piece `user` on the part `used`."""
    piece = used.split("/")[0]
    if user == piece or user not in ALLOWED or {piece, used} & ALLOWED[user]:
        return
    tree.add(path, line, "dependency", f"'{user}' may not use '{used}' ({how})")


def named_part(name):
    """The part a target belongs to when its piece is not there to declare it."""
    m = re.match(r"cunductor[_-]([a-z]+)(?:[_-]([a-z]+))?", name)
    if not m:
        return None
    if m[1] in ("measure", "reader"):
        return "tap/" + m[1]
    if m[1] == "tap" and m[2]:
        return "tap/" + m[2]
    return m[1] if m[1] in ALLOWED else None


def resolve_arg(tree, folder, arg):
    """A CMake path argument as a path relative to the root; None = outside it or not a plain path."""
    arg = re.sub(r"\$\{CMAKE_CURRENT_(?:SOURCE_|LIST_|FUNCTION_LIST_)DIR\}", ".", arg).replace("\\", "/")
    if "$" in arg:
        return None
    full = posixpath.normpath(arg if os.path.isabs(arg) else posixpath.join(tree.root, folder, arg))
    if full == tree.root:
        return ""
    return full[len(tree.root) + 1:] if full.startswith(tree.root + "/") else None


def check_cmake(tree):
    lists = {p: list(cmake_commands(t)) for p, t in tree.files.items()
             if p.endswith(".cmake") or p.endswith("CMakeLists.txt")}
    targets, uses = {}, []  # name -> part; (path, command, target, args)
    for path, commands in lists.items():
        folder = posixpath.dirname(path)
        declared_in = part_of(path)[1]

        def declare(name, args):
            parts = {part_of(r)[1] for r in (resolve_arg(tree, folder, a) for a, _ in args
                                             if a.endswith(CPP) or a.endswith("include")) if r}
            targets[name] = parts.pop() if len(parts) == 1 and declared_in != "main" else declared_in

        for command, args in commands:
            if not args or "$" in args[0][0]:
                continue
            name, rest = args[0][0], args[1:]
            if command in ("add_library", "add_executable", "cubays_add_mod"):
                declare(name, rest)
                uses.append((path, command, name, rest))
            elif command == "cunductor_piece":
                for target in (f"cunductor_{name}", f"cunductor-{name}-test"):
                    declare(target, rest)
                uses.append((path, command, f"cunductor_{name}", rest))
            elif command in ("target_link_libraries", "target_include_directories", "target_sources"):
                uses.append((path, command, name, rest))
            elif command == "include_directories":
                uses.append((path, command, None, args))

    for path, command, target, args in uses:
        folder = posixpath.dirname(path)
        part = targets.get(target) or (named_part(target) if target else None) or part_of(path)[1]
        piece = part.split("/")[0]
        visibility, group = "PRIVATE", "SOURCES"
        for arg, line in args:
            if arg in CMAKE_KEYWORDS:
                visibility = arg if arg in ("PUBLIC", "PRIVATE", "INTERFACE") else visibility
                group = arg if arg in ("SOURCES", "LINK", "LIBS", "TEST") else group
                continue
            linking = command == "target_link_libraries" or group in ("LINK", "LIBS")
            if linking:
                if arg == "cubays_sdk":
                    if piece not in SDK_PIECES:
                        tree.add(path, line, "dependency", f"'{piece}' may not use the SDK (links cubays_sdk)")
                elif used := targets.get(arg) or named_part(arg):
                    use(tree, path, line, piece, used, f"links {arg}")
                continue
            where = resolve_arg(tree, folder, arg)
            if where is None:
                continue
            directory = command in ("target_include_directories", "include_directories")
            other, other_part = part_of(where + "/x" if directory else where)
            public = is_public(where + "/x" if directory else where)
            covers = directory and (where == "" or where == other)  # the root or a whole piece folder
            if covers and (where != piece or visibility != "PRIVATE"):
                tree.add(path, line, "private", f"include path '{arg}' opens private folders")
            elif other != piece and not public:
                tree.add(path, line, "private", f"'{piece}' reaches into the private files of '{other}' ({arg})")
            elif other != piece:
                use(tree, path, line, piece, other_part, f"{command} {arg}")
            elif directory and not public and visibility != "PRIVATE":
                tree.add(path, line, "private", f"private folder '{arg}' is on the public include path")


def check_includes(tree):
    headers = [p for p in tree.files if p.endswith(CPP)]
    roots = sorted({p[:p.rindex("include/") + 8] for p in headers if is_public(p)})
    for path in headers:
        piece = part_of(path)[0]
        folder = posixpath.dirname(path)
        code = strip_cpp(tree.files[path])[0]
        for m in re.finditer(r'^[ \t]*#[ \t]*include[ \t]*([<"])([^>"\n]+)[>"]', code, re.M):
            quoted, name, line = m[1] == '"', m[2].replace("\\", "/"), line_of(code, m.start())
            found = posixpath.normpath(posixpath.join(folder, name))
            if not (quoted and found in tree.files):
                public = [r + name for r in roots if r + name in tree.files]
                private = [p for p in headers if quoted and p.endswith("/" + name)]
                found = next((p for group in (public, private) for p in sorted(group, key=lambda p: part_of(p)[0] != piece)),
                             None)
            where = found or posixpath.normpath(posixpath.join(folder, name))
            if re.search(r"(^|/)(devtools|src/cubase)/", where) or re.search(r"(^|/)(devtools|src/cubase)/", name):
                tree.add(path, line, "forbidden", f"includes '{name}' from src/cubase or devtools")
            if found:
                other, other_part = part_of(found)
                if other != piece and not is_public(found):
                    tree.add(path, line, "private", f"'{piece}' includes the private header '{name}' of '{other}'")
                elif other != piece:
                    use(tree, path, line, piece, other_part, f"includes {name}")
            elif name.startswith("cubays/") or posixpath.basename(name) == "cubays.h":
                service = re.match(r"cubays/(service_|internals)", name)
                entry = piece == "main" and ENTRY_POINT.search(tree.files[path])
                if piece not in SDK_PIECES:
                    tree.add(path, line, "dependency", f"'{piece}' may not use the SDK (includes {name})")
                elif service and not (piece == "host" or entry):
                    tree.add(path, line, "cuhost", f"core service header '{name}' outside host and main's entry points")


def check_host(tree):
    cpp = {p: strip_cpp(t)[1] for p, t in tree.files.items() if p.endswith(CPP) and not p.startswith("tools/")}
    names = {"H"}
    for path, bare in cpp.items():
        if part_of(path)[0] == "panel":
            names.update(re.findall(r"\bCuHost\s*(?:const\s*)?\*\s*(?:const\s+)?(\w+)", bare))
    for path, bare in cpp.items():
        piece = part_of(path)[0]
        if piece == "host" or (piece == "main" and ENTRY_POINT.search(bare)):
            continue
        if piece == "panel":
            call = re.compile(r"\b(?:%s)\s*->\s*(\w+)" % "|".join(sorted(names)))
            for m in call.finditer(bare):
                if not (m[1].startswith(PANEL_PREFIXES) or m[1] in PANEL_CALLS):
                    tree.add(path, line_of(bare, m.start()), "cuhost", f"panel calls '{m[1]}': only canvas and window calls")
            continue
        for m in re.finditer(r"\bCuHost\b|\bH->", bare):
            tree.add(path, line_of(bare, m.start()), "cuhost", f"'{m[0]}' outside host and main's entry points")


def check_leftovers(tree):
    for path, text in tree.files.items():
        if not is_product(path):
            continue
        if "probe" in path.lower():
            tree.add(path, 1, "probe", "probe code file in the product")
        for m in re.finditer(r"\b(TODO|FIXME)\b", text):
            tree.add(path, line_of(text, m.start()), "leftover", f"{m[0]} in product code")
        if path.endswith(CPP):
            code = strip_cpp(text)[0]
        else:
            code = re.sub(r"#[^\n]*", "", text)
        for m in re.finditer(r"\w*probe\w*(?:-\w+)*", code, re.I):
            if m[0] not in PROBE_ALLOWED:
                tree.add(path, line_of(code, m.start()), "probe", f"probe code name '{m[0]}'")
        if not path.endswith(CPP):
            for m in re.finditer(r"devtools|src/cubase(?![\w.])", code):
                tree.add(path, line_of(code, m.start()), "forbidden", f"refers to {m[0]}")


def check_length(tree):
    for path, text in tree.files.items():
        lines = len(text.splitlines())
        if lines > LONG_LINES:
            tree.add(path, LONG_LINES + 1, "length", f"{lines} lines, look whether it is about one thing", warning=True)


def function_bodies(text):
    """(line, tokens) of every function body longer than HELPER_LINES lines."""
    code, bare = strip_cpp(text)
    end = 0
    for brace in re.finditer(r"\{", bare):
        start = brace.start()
        if start < end:
            continue
        head = bare[max(0, start - 300):start]
        m = re.search(r"\)(?:\s*(?:const|noexcept|override|final|mutable|&+))*(?:\s*->\s*[\w:<>,*& ]+)?\s*$", head)
        if not m:
            continue
        pos, depth = start - len(head) + m.start(), 0
        while pos >= 0:
            depth += {")": 1, "(": -1}.get(bare[pos], 0)
            if not depth:
                break
            pos -= 1
        before = bare[max(0, pos - 100):pos].rstrip()
        if re.search(r"(\b(if|for|while|switch|catch|constexpr)|\])$", before):
            continue
        depth = 0
        for close in re.compile(r"[{}]").finditer(bare, start):
            depth += 1 if close[0] == "{" else -1
            if not depth:
                break
        end = close.start()
        body = code[start + 1:end]
        if sum(1 for line in body.splitlines() if line.strip()) > HELPER_LINES:
            yield line_of(bare, start), tuple(re.findall(r"\w+|[^\w\s]", body))


def check_copies(tree):
    seen = {}
    for path, text in tree.files.items():
        if not (path.endswith(CPP) and is_product(path)):
            continue
        for line, body in function_bodies(text):
            first = seen.setdefault(body, (path, line))
            if part_of(first[0])[0] != part_of(path)[0]:
                tree.add(path, line, "copy", f"same function body as {tree.shown(first[0])}:{first[1]}")


def check_layout(tree):
    seen = set()
    for path in tree.files:
        folder = path.split("/")[0]
        if "/" in path and folder not in ALLOWED and folder not in ("tools", "tests", "src") and folder not in seen:
            seen.add(folder)
            tree.add(path, 1, "piece", f"'{folder}' is not in the table of pieces")


def main(argv):
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    if len(argv) == 2 and argv[0] == "--root":
        root = argv[1]
    elif argv:
        print(__doc__)
        return 2
    if not os.path.isdir(root):
        print(f"no such folder: {root}")
        return 2
    tree = Tree(root)
    for check in (check_layout, check_cmake, check_includes, check_host, check_leftovers, check_length, check_copies):
        check(tree)
    for path, line, rule, text, warning in sorted(set(tree.findings)):
        print(f"{tree.shown(path)}:{line}: {'warning: ' if warning else ''}{rule}: {text}")
    return 1 if any(not f[4] for f in tree.findings) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
