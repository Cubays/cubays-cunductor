#!/usr/bin/env python3
"""Tests for check_pieces.py: a good tree and one planted fault per rule, in a temporary folder.

    python -I mods/cunductor/tools/test_check_pieces.py
"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

CHECK = os.path.join(os.path.dirname(os.path.abspath(__file__)), "check_pieces.py")


def helper(name, extra=""):
    steps = "".join(f"    total += values[{i}] * {i + 2};  // step {i}\n" for i in range(9))
    return f"static int {name}(const int* values)\n{{\n    int total = 0;\n{steps}{extra}    return total;\n}}\n"


def library(name, links=""):
    link = f"target_link_libraries(cunductor_{name} PUBLIC {links})\n" if links else ""
    return (f"add_library(cunductor_{name} STATIC src/{name}.cpp)\n"
            f"target_include_directories(cunductor_{name} PUBLIC include PRIVATE src)\n{link}")


GOOD = {
    "CMakeLists.txt": "cubays_add_mod(cunductor\n  SOURCES main/main.cpp main/requests.cpp\n"
                      "  LIBS cunductor_link cunductor_host cunductor_edit cunductor_panel)\n",
    # a piece helper like the one the mod uses
    "pieces.cmake": "function(cunductor_piece name)\n  add_library(cunductor_${name} STATIC ${P_SOURCES})\n"
                    "  target_link_libraries(cunductor_${name} PUBLIC ${P_LINK})\nendfunction()\n",
    "main/main.cpp": "#include <cubays/cubays.h>\n#include \"cunductor/host.h\"\n#include \"cunductor/proposals.h\"\n"
                     "#include \"requests.h\"\nconst CuHost* H = nullptr;\n"
                     "int CubaysModMain(const CuHost* h) { H = h; H->log(H, 0, \"on\"); return 0; }\n",
    "main/requests.h": "#pragma once\n",
    "main/requests.cpp": "#include \"requests.h\"\n// H-> and CuHost in a comment are fine\n",
    "wire/CMakeLists.txt": "cunductor_piece(wire SOURCES src/wire.cpp TEST tests/wire_test.cpp)\n",
    "wire/include/cunductor/wire.h": "#pragma once\n",
    "wire/src/wire.cpp": "#include \"cunductor/wire.h\"\n",
    "wire/tests/wire_test.cpp": "// TODO in a test is fine, and so is a probe\n" + helper("in_a_test"),
    "link/CMakeLists.txt": "cunductor_piece(link SOURCES src/link.cpp LINK cunductor_wire advapi32)\n",
    "link/include/cunductor/link.h": "#pragma once\n",
    "link/src/link.cpp": "#include \"cunductor/link.h\"\n#include \"cunductor/wire.h\"\n",
    "host/CMakeLists.txt": library("host", "cubays_sdk"),
    "host/include/cunductor/host.h": "#pragma once\nstruct CuHost;\n",
    "host/src/host.cpp": "#include <cubays/cubays.h>\n#include <cubays/service_plugins.h>\n"
                         "void f(const CuHost* H) { H->paramGet(nullptr, 0); api->probeKey(nullptr, nullptr); }\n",
    "helper/CMakeLists.txt": "add_executable(cunductor-mcp src/main.cpp src/tools/context.cpp)\n"
                             "target_link_libraries(cunductor-mcp PRIVATE cunductor_wire cunductor_tap_reader)\n",
    "helper/src/main.cpp": "#include \"cunductor/wire.h\"\n#include \"cunductor/reader.h\"\n#include \"tools/own.h\"\n",
    "helper/src/tools/own.h": "#pragma once\n",
    "helper/src/tools/context.cpp": "#include \"own.h\"\n",
    "edit/CMakeLists.txt": library("edit"),
    "edit/include/cunductor/proposals.h": "#pragma once\n",
    "edit/src/edit.cpp": "#include \"cunductor/proposals.h\"\n" + helper("sum"),
    "panel/CMakeLists.txt": library("panel", "cubays_sdk"),
    "panel/include/cunductor/panel.h": "#pragma once\n",
    "panel/src/panel.cpp": "#include <cubays/cubays.h>\nvoid f(const CuHost* host) { host->drawText(); "
                               "host->canvasInvalidate(c); H->floatWindowShow(w, 1); H->measureText(c, s, f); }\n",
    "tap/CMakeLists.txt": "add_library(cunductor_tap_layout INTERFACE)\n"
                          "target_include_directories(cunductor_tap_layout INTERFACE layout/include)\n",
    "tap/layout/include/cunductor/layout.h": "#pragma once\n",
    "tap/reader/CMakeLists.txt": library("tap_reader", "cunductor_tap_layout"),
    "tap/reader/include/cunductor/reader.h": "#pragma once\n#include \"cunductor/layout.h\"\n",
    "tap/reader/src/tap_reader.cpp": "#include \"cunductor/reader.h\"\n",
    "tools/notes.py": "# TODO: probe\n",
}


class CheckPieces(unittest.TestCase):
    def run_tree(self, changes=None, drop=()):
        """Writes the good tree with `changes` (path -> text, or a function of the good text) and runs the check."""
        top = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, top)
        files = {p: t for p, t in GOOD.items() if not p.startswith(tuple(drop) or "\0")}
        for path, change in (changes or {}).items():
            files[path] = change(files.get(path, "")) if callable(change) else change
        for path, text in files.items():
            full = os.path.join(top, "mods", "cunductor", path)
            os.makedirs(os.path.dirname(full), exist_ok=True)
            with open(full, "w", encoding="utf-8") as f:
                f.write(text)
        done = subprocess.run([sys.executable, "-I", CHECK, "--root", os.path.join(top, "mods", "cunductor")],
                              capture_output=True, text=True, cwd=top)
        self.assertEqual(done.stderr, "")
        return done.returncode, done.stdout.splitlines()

    def assertFinds(self, changes, where, rule, mentions=""):
        code, lines = self.run_tree(changes)
        self.assertEqual(code, 1, lines)
        start = f"mods/cunductor/{where}: {rule}: "
        self.assertTrue(any(l.startswith(start) and mentions in l for l in lines), f"{start}...{mentions} not in {lines}")

    def append(self, path, line):
        """The change that adds one line at the end of a file of the good tree, and where that line is."""
        return {path: GOOD.get(path, "") + line + "\n"}, f"{path}:{GOOD.get(path, '').count(chr(10)) + 1}"

    def assertLineFinds(self, path, line, rule, mentions=""):
        changes, where = self.append(path, line)
        self.assertFinds(changes, where, rule, mentions)

    def test_good_tree(self):
        self.assertEqual(self.run_tree(), (0, []))

    def test_pieces_may_be_missing(self):
        self.assertEqual(self.run_tree(drop=("host/", "panel/", "tap/", "helper/", "link/", "wire/")), (0, []))
        self.assertEqual(self.run_tree(drop=tuple(p for p in GOOD if p != "CMakeLists.txt")), (0, []))  # the wiring alone

    def test_the_sdk_copy_of_the_public_repository_is_no_piece(self):
        copy = {"sdk/include/cubays/cubays.h": "struct CuHost;\n", "sdk/include/cubays/service_song.h": "#include \"cubays.h\"\n",
                "cmake/CubaysMod.cmake": "add_library(cubays_sdk INTERFACE)\n",
                "host/src/song.cpp": "#include \"cubays/cubays.h\"\n#include \"cubays/service_song.h\"\n"}
        self.assertEqual(self.run_tree(copy), (0, []))
        self.assertFinds(dict(copy, **{"edit/src/song.cpp": "#include \"cubays/service_song.h\"\n"}), "edit/src/song.cpp:1", "dependency")

    def test_cmake_link(self):
        self.assertLineFinds("edit/CMakeLists.txt", "target_link_libraries(cunductor_edit PRIVATE cunductor_wire)",
                             "dependency", "'edit' may not use 'wire'")
        self.assertFinds({"wire/CMakeLists.txt": "cunductor_piece(wire SOURCES src/wire.cpp LINK cunductor_link)\n"},
                         "wire/CMakeLists.txt:1", "dependency", "'wire' may not use 'link'")
        self.assertLineFinds("link/CMakeLists.txt", "target_link_libraries(cunductor_link PRIVATE cubays_sdk)",
                             "dependency", "SDK")
        self.assertLineFinds("CMakeLists.txt", "target_link_libraries(cunductor PRIVATE cunductor_compare)",
                             "dependency", "'main' may not use 'compare'")

    def test_link_to_a_piece_that_has_not_arrived(self):
        self.assertLineFinds("edit/CMakeLists.txt", "target_link_libraries(cunductor_edit PRIVATE cunductor_compare)",
                             "dependency", "'compare'")

    def test_part_of_tap(self):
        self.assertLineFinds("tap/CMakeLists.txt",
                             "target_link_libraries(cunductor_tap_layout INTERFACE cunductor_wire)",
                             "dependency", "'tap' may not use 'wire'")
        changes = {"compare/src/compare.cpp": "#include \"cunductor/reader.h\"\n"}
        self.assertFinds(changes, "compare/src/compare.cpp:1", "dependency", "'tap/reader'")

    def test_include(self):
        self.assertLineFinds("edit/src/edit.cpp", "#include \"cunductor/wire.h\"", "dependency", "'edit' may not use 'wire'")
        self.assertLineFinds("wire/src/wire.cpp", "#include <cunductor/link.h>", "dependency", "'wire' may not use 'link'")
        self.assertLineFinds("edit/src/edit.cpp", "#include <cubays/cubays.h>", "dependency", "SDK")

    def test_private_folder(self):
        self.assertLineFinds("link/src/link.cpp", "#include \"../../wire/src/wire.cpp\"", "private")
        changes, where = self.append("link/src/link.cpp", "#include \"secret.h\"")
        changes["wire/src/secret.h"] = "#pragma once\n"
        self.assertFinds(changes, where, "private", "of 'wire'")
        self.assertLineFinds("link/CMakeLists.txt",
                             "target_include_directories(cunductor_link PRIVATE ../wire/src)", "private")
        self.assertLineFinds("link/CMakeLists.txt",
                             "target_include_directories(cunductor_link PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)", "private")
        self.assertLineFinds("link/CMakeLists.txt", "target_sources(cunductor_link PRIVATE ../wire/src/wire.cpp)",
                             "private")
        self.assertLineFinds("wire/CMakeLists.txt", "target_include_directories(cunductor_wire PUBLIC src)",
                             "private", "public include path")
        self.assertLineFinds("edit/CMakeLists.txt",
                             "target_include_directories(cunductor_edit PRIVATE ../wire/include)", "dependency")

    def test_length(self):
        for lines in (501, 5000):       # a hint, never a failure
            self.assertEqual(self.run_tree({"edit/src/long.cpp": "int a;\n" * lines}), (0, [
                f"mods/cunductor/edit/src/long.cpp:501: warning: length: {lines} lines, look whether it is about one thing"]))
        self.assertEqual(self.run_tree({"edit/src/long.cpp": "int a;\n" * 500}), (0, []))

    def test_cubase_outside_host(self):
        self.assertLineFinds("edit/src/edit.cpp", "const CuHost* g;", "cuhost", "'CuHost'")
        self.assertLineFinds("link/src/link.cpp", "void g() { H->log(H, 0, \"x\"); }", "cuhost", "'H->'")
        self.assertLineFinds("main/requests.cpp", "void g() { H->paramGet(i, 0); }", "cuhost")
        self.assertLineFinds("main/requests.cpp", "#include <cubays/service_plugins.h>", "cuhost", "service")
        self.assertLineFinds("panel/src/panel.cpp", "void g() { H->paramPerformEdit(i, 0, 1); }",
                             "cuhost", "'paramPerformEdit'")
        self.assertLineFinds("panel/src/panel.cpp", "void g() { host->activeTrack(); }", "cuhost", "'activeTrack'")
        self.assertLineFinds("panel/src/panel.cpp", "#include <cubays/service_skin.h>", "cuhost", "service")

    def test_leftovers(self):
        self.assertLineFinds("edit/src/edit.cpp", "// TODO: later", "leftover", "TODO")
        self.assertLineFinds("link/CMakeLists.txt", "# FIXME", "leftover", "FIXME")
        self.assertLineFinds("host/src/host.cpp", "void cunductorProbeRead();", "probe", "cunductorProbeRead")
        self.assertLineFinds("link/CMakeLists.txt", "add_subdirectory(../../cunductor-probe probe)", "probe")
        self.assertLineFinds("host/src/host.cpp", "#include \"../../../x/src/cubase/adapter.h\"", "forbidden")
        self.assertLineFinds("host/src/host.cpp", "#include \"../../../../devtools/a.h\"", "forbidden", "devtools")
        self.assertFinds({"host/src/probe.cpp": "\n"}, "host/src/probe.cpp:1", "probe", "file")
        changes, where = self.append("host/src/host.cpp", "#include \"cubase/adapter.h\"")
        changes["host/src/cubase/adapter.h"] = "#pragma once\n"
        self.assertFinds(changes, where, "forbidden")
        self.assertLineFinds("host/CMakeLists.txt", "target_sources(cunductor_host PRIVATE src/cubase/a.cpp)",
                             "forbidden")
        self.assertEqual(self.run_tree({"host/src/cubase_link.cpp": "\n",
                                        "host/CMakeLists.txt": lambda t: t + "set(s src/cubase_link.cpp)\n"}), (0, []))

    def test_second_copy_of_a_helper(self):
        first = GOOD["edit/src/edit.cpp"].count("\n", 0, GOOD["edit/src/edit.cpp"].index("{")) + 1
        # renamed, re-laid out and with other comments it is still the same body
        again = helper("other_name").replace("  // step", "\n    // was step").replace("\n{\n", " {\n")
        self.assertFinds({"wire/src/wire.cpp": again}, "wire/src/wire.cpp:1", "copy",
                         f"mods/cunductor/edit/src/edit.cpp:{first}")
        self.assertEqual(self.run_tree({"wire/src/wire.cpp": helper("differs", "    total *= 3;\n")}), (0, []))
        short = "int twice(int v)\n{\n    int a = v;\n    a += v;\n    return a;\n}\n"
        self.assertEqual(self.run_tree({"wire/src/wire.cpp": short, "link/src/link.cpp": short}), (0, []))
        self.assertEqual(self.run_tree({"edit/src/again.cpp": helper("twin")}), (0, []))  # inside one piece

    def test_unknown_piece(self):
        self.assertFinds({"extra/src/a.cpp": "\n"}, "extra/src/a.cpp:1", "piece", "'extra'")


if __name__ == "__main__":
    unittest.main()
