#!/usr/bin/env python3
"""The two tools that make the string table and the fonts: tools_test.py FONTS STRINGS LINUX_STRINGS"""
import importlib.util
import os
import struct
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
fonts, strings, linux_strings = sys.argv.pop(1), sys.argv.pop(1), sys.argv.pop(1)


def tool(name):
    spec = importlib.util.spec_from_file_location(name, os.path.join(HERE, "..", "tools", name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


font_instance, strings_gen = tool("font_instance"), tool("strings_gen")


def advances(data):
    found = font_instance.tables(data)
    count = struct.unpack_from(">H", found[b"hhea"], 34)[0]
    return [struct.unpack_from(">H", found[b"hmtx"], i * 4)[0] for i in range(count)]


class Fonts(unittest.TestCase):
    def test_weights(self):
        with open(os.path.join(fonts, "manrope.ttf"), "rb") as file:
            source = file.read()
        thin, medium, bold = (font_instance.instance(source, weight) for weight in (200, 500, 700))
        before = font_instance.tables(source)
        after = font_instance.tables(thin)
        # the default weight is what the file has already
        self.assertEqual(advances(source), advances(thin))
        self.assertEqual(before[b"cmap"], after[b"cmap"])
        self.assertEqual(len(advances(thin)), len(advances(bold)))
        self.assertGreater(sum(advances(medium)), sum(advances(thin)))
        self.assertGreater(sum(advances(bold)), sum(advances(medium)))
        self.assertNotIn(b"gvar", font_instance.tables(bold))
        self.assertNotIn(b"fvar", font_instance.tables(bold))
        for data in (thin, medium, bold):
            self.assertEqual(font_instance.checksum(data + b"\0" * (-len(data) % 4)), 0xb1b0afba)

    def test_other_file(self):
        with self.assertRaises(Exception):
            font_instance.instance(b"not a font" * 100, 500)


class Strings(unittest.TestCase):
    def generate(self, english, chinese="", own="", own_chinese=""):
        with tempfile.TemporaryDirectory() as folder:
            for name, text in (("app/values", english), ("app/values-zh", chinese),
                               ("linux/values", own), ("linux/values-zh", own_chinese)):
                os.makedirs(os.path.join(folder, name))
                with open(os.path.join(folder, name, "strings.xml"), "w", encoding="utf-8") as file:
                    file.write(f"<resources>{text}</resources>")
            return strings_gen.generate(os.path.join(folder, "app"), os.path.join(folder, "linux"))

    def test_app(self):
        header, source = strings_gen.generate(strings, linux_strings)
        self.assertIn("    STR_linux_touch_pointer", header)
        self.assertIn("    STR_menu_resume", header)
        self.assertIn("STR_COUNT", header)
        self.assertIn("Resume", source)

    def test_arguments(self):
        # a translation with another argument than the English text would show nonsense
        self.generate('<string name="a">%1$d of %2$s</string>', '<string name="a">%2$s: %1$d</string>')
        for other in ("%1$d", "%1$s of %2$s", "%1$d %2$s %3$d"):
            with self.assertRaises((ValueError, SystemExit)):
                self.generate('<string name="a">%1$d of %2$s</string>', f'<string name="a">{other}</string>')

    def test_own(self):
        header, source = self.generate('<string name="a">A</string>', "", '<string name="linux_b">B</string>',
                                       '<string name="linux_b">C</string>')
        self.assertIn("    STR_a,\n    STR_linux_b,\n", header)
        self.assertIn('"C\\0"', source)
        for name in ("b", "a"):     # a text of the app stays the app's
            with self.assertRaises(ValueError):
                self.generate('<string name="a">A</string>', "", f'<string name="{name}">B</string>')

    def test_unknown_name(self):
        with self.assertRaises((ValueError, SystemExit)):
            self.generate('<string name="a">A</string>', '<string name="b">B</string>')


if __name__ == "__main__":
    unittest.main()
