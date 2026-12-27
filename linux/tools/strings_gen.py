#!/usr/bin/env python3
"""Turns the app's strings.xml files into one C table.

    strings_gen.py RES LINUX_RES OUTPUT_FOLDER

RES has values/strings.xml (English) and values-zh/strings.xml, copied from the
app without a change. LINUX_RES has the same two files with the texts that only
the Linux program has; their names begin with "linux_". The result is strings_table.h with a number for each
string and strings_table.c with the texts. A text that Chinese lacks, such as
one that is not to be translated, is the English one. Only Python's standard
library is needed.
"""
import os
import re
import sys
import xml.etree.ElementTree as ElementTree

LANGUAGES = ("values", "values-zh")
OWN = "linux_"
ESCAPES = {"n": "\n", "t": "\t", "'": "'", '"': '"', "\\": "\\", "@": "@", "?": "?"}


def unescape(text):
    """An Android string value: quotes keep blanks, a backslash escapes."""
    out, quoted, i, blank = [], False, 0, False
    text = text or ""
    while i < len(text):
        c = text[i]
        if c == "\\":
            if text[i + 1] == "u":
                out.append(chr(int(text[i + 2:i + 6], 16)))
                i += 6
                blank = False
                continue
            out.append(ESCAPES[text[i + 1]])
            i += 2
            blank = False
            continue
        if c == '"':
            quoted = not quoted
        elif c in " \t\r\n" and not quoted:
            if not blank and out:
                out.append(" ")
            blank = True
            i += 1
            continue
        else:
            out.append(c)
        blank = False
        i += 1
    if quoted:
        raise ValueError(f"an open quote in {text!r}")
    value = "".join(out)
    return value.rstrip(" ") if blank else value


def read(path):
    """({name: text}, {name: (one, other)}) in the file's order"""
    strings, plurals = {}, {}
    for element in ElementTree.parse(path).getroot():
        name = element.get("name")
        if element.tag == "string":
            if len(element):
                raise ValueError(f"{name} has markup")
            table, value = strings, unescape(element.text)
        elif element.tag == "plurals":
            forms = {item.get("quantity"): unescape(item.text) for item in element}
            table, value = plurals, (forms.get("one", forms["other"]), forms["other"])
        else:
            raise ValueError(f"{path}: <{element.tag}> is not known")
        if not re.fullmatch(r"[a-z][a-z0-9_]*", name) or name in table:
            raise ValueError(f"{path}: a bad or second {name}")
        table[name] = value
    return strings, plurals


def arguments(text):
    """The arguments a text takes: a translation must take the same."""
    return sorted(re.findall(r"%(?:(\d+)\$)?[0-9.]*([a-z])", text.replace("%%", "")))


def literal(text):
    out = []
    for byte in text.encode("utf-8"):
        c = chr(byte)
        out.append(c if 32 <= byte < 127 and c not in '"\\?' else f"\\{byte:03o}")
    return '"' + "".join(out) + '\\0"'


class Texts:
    """All the texts one after another; an equal one is there once."""

    def __init__(self):
        self.places, self.parts, self.used = {}, [], 0

    def place(self, text):
        if text not in self.places:
            self.places[text] = self.used
            self.parts.append(literal(text))
            self.used += len(text.encode("utf-8")) + 1
        return self.places[text]


def merged(resources, own, name):
    app, linux = read(os.path.join(resources, name, "strings.xml")), read(os.path.join(own, name, "strings.xml"))
    for kind in (0, 1):
        for text in linux[kind]:
            if not text.startswith(OWN) or text in app[kind]:
                raise ValueError(f"{text} is not a name for a text of the Linux program")
        app[kind].update(linux[kind])
    return app


def generate(resources, own):
    """(the header, the source)"""
    english, chinese = (merged(resources, own, name) for name in LANGUAGES)
    for kind in (0, 1):
        for name, value in chinese[kind].items():
            if name not in english[kind]:
                raise ValueError(f"only Chinese has {name}")
            first, second = english[kind][name], value
            if kind:
                first, second = first[1], second[1]
            if arguments(first) != arguments(second):
                raise ValueError(f"the arguments of {name} differ")
    texts = Texts()
    rows = [[texts.place(values.get(name, text)) for name, text in english[0].items()]
            for values in (english[0], chinese[0])]
    plural_rows = [[[texts.place(form) for form in values.get(name, forms)] for name, forms in english[1].items()]
                   for values in (english[1], chinese[1])]
    made = "/* made by linux/tools/strings_gen.py from linux/res: do not edit */\n"
    header = (made + "#ifndef STRINGS_TABLE_H\n#define STRINGS_TABLE_H\n\n#include <stdint.h>\n\n"
              + "#ifdef __cplusplus\nextern \"C\" {\n#endif\n\n"
              + "typedef enum {\n" + "".join(f"    STR_{name},\n" for name in english[0]) + "    STR_COUNT\n} string_id_t;\n\n"
              + "typedef enum {\n" + "".join(f"    PLURAL_{name},\n" for name in english[1])
              + "    PLURAL_COUNT\n} plural_id_t;\n\n"
              + "/* places in strings_text: of English, then of Chinese */\n"
              + "extern const char strings_text[];\n"
              + "extern const uint32_t strings_places[2][STR_COUNT];\n"
              + "extern const uint32_t strings_plurals[2][PLURAL_COUNT][2]; /* one, other */\n\n"
              + "#ifdef __cplusplus\n}\n#endif\n\n#endif\n")
    source = (made + '#include "strings_table.h"\n\nconst char strings_text[] =\n    ' + "\n    ".join(texts.parts) + ";\n\n"
              + "const uint32_t strings_places[2][STR_COUNT] = {\n"
              + "".join("    { " + ", ".join(map(str, row)) + " },\n" for row in rows) + "};\n\n"
              + "const uint32_t strings_plurals[2][PLURAL_COUNT][2] = {\n"
              + "".join("    { " + ", ".join(f"{{ {a}, {b} }}" for a, b in row) + " },\n" for row in plural_rows) + "};\n")
    return header, source


def main():
    if len(sys.argv) != 4:
        print(__doc__, file=sys.stderr)
        return 2
    header, source = generate(sys.argv[1], sys.argv[2])
    os.makedirs(sys.argv[3], exist_ok=True)
    for name, text in (("strings_table.h", header), ("strings_table.c", source)):
        with open(os.path.join(sys.argv[3], name), "w", encoding="utf-8", newline="\n") as file:
            file.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
