#!/usr/bin/env python3
"""Put the UI's fonts into src/fonts/fonts.c, and those of the CoCo, which has
to save memory, with fewer characters into src/coco/fonts.c. src/apple2/fonts.c
has them in the Apple II's order of pixels, made by propfont's tools/pf7.py.

    python3 tools/mkfonts.py PROPFONT

PROPFONT is a checkout of https://github.com/nwah/propfont, whose .pf files
hold the X Window System's Helvetica. Its docs/font-format.md has the format.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FONTS = (("font_small", "Helvetica-Bold-8"), ("font_plain", "Helvetica-Bold-10"), ("font_large", "Helvetica-Bold-12"))


def subset(pf, end):
    """The characters below end. A width of 136 + n and more says that piece n of
    the extra ones continues the letter."""
    wide = pf[0] & 0x80
    count, extra = pf[2], pf[4] if wide else 0
    head = 5 if wide else 4
    columns = count + extra
    widths, pixels = pf[head:head + columns], pf[head + columns:]
    keep, more = list(range(end - pf[1])), []
    for i in keep:
        while widths[i] & 0x80:
            i = count + widths[i] - 136
            more.append(i)
    order = keep + more
    new = [136 + more.index(count + widths[i] - 136) if widths[i] & 0x80 else widths[i] for i in order]
    header = bytes((pf[0], pf[1], len(keep), pf[3])) + (bytes((len(more),)) if wide else b"")
    return header + bytes(new) + bytes(pixels[r * columns + i] for r in range(pf[0] & 0x7F) for i in order)


def source(data):
    return "\n".join("    " + ",".join(f"0x{b:02x}" for b in data[i:i + 16]) + "," for i in range(0, len(data), 16))


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    src = Path(sys.argv[1]) / "fonts/proportional"
    notice = (src / "COPYING.adobe").read_text().rstrip()
    out = ["/* Made by tools/mkfonts.py: do not edit.\n *\n" +
           "\n".join((" * " + line).rstrip() for line in notice.splitlines()) + '\n */\n#include "fonts.h"\n']
    sys.path.insert(0, str(Path(sys.argv[1]) / "tools"))
    from pf7 import pack, unpack
    few, sevens = out[:], out[:]
    for name, file in FONTS:
        data = (src / f"{file}.pf").read_bytes()
        out.append(f"/* {file} */\nconst unsigned char {name}[{len(data)}] = {{\n{source(data)}\n}};\n")
        seven = pack(*unpack(data))
        place = name != "font_small"        # two fit into the language card
        sevens.append(f"/* {file} */\n" + '#pragma rodata-name(push, "LC")\n' * place +
                      f"const unsigned char {name}[{len(seven)}] = {{\n{source(seven)}\n}};\n" +
                      "#pragma rodata-name(pop)\n" * place)
        data = subset(data, ord("`") if name == "font_small" else ord("{"))
        few.append(f"/* {file} */\nconst unsigned char {name}[{len(data)}] = {{\n{source(data)}\n}};\n")
    (ROOT / "src/fonts/fonts.c").write_text("\n".join(out))
    (ROOT / "src/coco/fonts.c").write_text("\n".join(few))
    (ROOT / "src/apple2/fonts.c").write_text("\n".join(sevens))


main()
