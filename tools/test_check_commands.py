#!/usr/bin/env python3
"""Tests for check_commands.py on a small made-up key commands file.

    python -I mods/cunductor/tools/test_check_commands.py
"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_commands as c  # noqa: E402

XML = '''<list name="Categories" type="list">
 <item><string name="Name" value="Transport"/><list name="Commands" type="list">
  <item><string name="Name" value="Record"/><list name="Key" type="string"><item value="Num *"/><item value="R"/></list></item>
  <item><string name="Name" value="Input A &amp; B"/><string name="Key" value="X"/></item></list></item>
 <item><string name="Name" value="Macro"/><list name="Commands" type="list"><item><string name="Name" value="Open Mine"/></item></list></item>
 <item><string name="Name" value="File"/><list name="Commands" type="list"><item><string name="Name" value="Save"/></item></list></item>
</list>
<list name="Macros" type="list"><item><string name="Name" value="Open Mine"/></item></list>'''


class Checks(unittest.TestCase):
    def test_reads_the_file(self):
        self.assertEqual(c.commands_of(XML), [("Transport", "Record"), ("Transport", "Input A & B"), ("File", "Save")])

    def test_a_name_that_went(self):
        gone, _ = c.check([("File", "*", "Project"), ("Transport", "Rekord", "Recording"), ("Hub", "*", "Project")], [], c.commands_of(XML))
        self.assertEqual(gone, ["Transport/Rekord", "Hub/*"])

    def test_a_category_that_changed(self):
        rows = [("Edit", "Record", "Recording")]
        self.assertEqual(c.check(rows, [], c.commands_of(XML), True)[0], [])
        self.assertEqual(c.check(rows, [], c.commands_of(XML))[0], ["Edit/Record"])

    def test_what_sounds_like_a_window(self):
        cmds = [("Edit", "Open It"), ("Edit", "Save It"), ("Edit", "Open Lane"), ("Edit", "Cut"), ("Edit", "Load It")]
        self.assertEqual(c.check([("Edit", "Load It", "Window")], [("Edit", "Open Lane", "Window")], cmds)[1], ["Edit/Save It", "Edit/Open Lane"])

    def test_the_header_is_read(self):
        refused, allowed = c.tables(c.HEADER.read_text(encoding="utf-8"))
        self.assertIn(("File", "*", "Project"), refused)
        self.assertTrue(allowed)


if __name__ == "__main__":
    unittest.main()
