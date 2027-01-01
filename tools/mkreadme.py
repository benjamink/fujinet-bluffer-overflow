#!/usr/bin/env python3
"""Makes BASIC programs that show a disk's read-me and the notices that have to
come with the fonts, and on the C64 and the Apple II with propfont: c64/readme.prg
from c64/readme.txt, coco/readme.bas from coco/readme.txt, and apple2/readme.bas
from apple2/readme.txt."""
import re
import textwrap
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PRINT, CHR, GET, IF, THEN, EQUAL = 0x99, 0xC7, 0xA1, 0x8B, 0xA7, 0xB2
PAGE = 22


def wrapped(text, width=39):
    for paragraph in re.split(r"\n\s*\n", text.strip()):
        yield from textwrap.wrap(paragraph, width)
        yield ""


def petscii(text):
    text = text.replace('"', "'")
    return bytes(
        ord(c) - 32 if c.islower() else ord(c) + 128 if c.isupper() else ord(c) for c in text)


def main():
    lines = (ROOT / "c64/readme.txt").read_text().splitlines()
    lines += ["Text is drawn by propfont:", ""]
    lines += wrapped((ROOT / "third_party/propfont/LICENSE").read_text())
    lines += ["The fonts are Helvetica Bold:", ""]
    lines += wrapped((ROOT / "src/fonts/COPYING.adobe").read_text())
    code = [bytes([PRINT, CHR]) + b"(14)" + bytes([CHR]) + b"(147)"]
    for i, line in enumerate(lines):
        if i and i % PAGE == 0:
            number = len(code) + 2
            code.append(bytes([PRINT]) + b'"' + petscii("-- press a key --") + b'"')
            code.append(bytes([GET]) + b"A$:" + bytes([IF]) + b"A$" + bytes([EQUAL]) + b'""' +
                        bytes([THEN]) + str(number).encode())
            code.append(bytes([PRINT, CHR]) + b"(147)")
        code.append(bytes([PRINT]) + (b'"' + petscii(line) + b'"' if line else b""))
    out = bytearray((0x0801).to_bytes(2, "little"))
    at = 0x0801
    for number, body in enumerate(code, 1):
        at += len(body) + 5
        out += at.to_bytes(2, "little") + number.to_bytes(2, "little") + body + b"\0"
    (ROOT / "c64/readme.prg").write_bytes(out + b"\0\0")


def coco():
    """32 columns and 16 rows of capitals; tokenized when the disk is made"""
    lines = (ROOT / "coco/readme.txt").read_text().splitlines()
    lines += ["THE FONTS ARE HELVETICA BOLD:", ""]
    lines += wrapped((ROOT / "src/fonts/COPYING.adobe").read_text(), 31)
    code = ["CLS"]
    for i, line in enumerate(lines):
        if i and i % 14 == 0:
            code += ['PRINT"-- PRESS A KEY --";', f'IF INKEY$="" THEN {(len(code) + 2) * 10}', "CLS"]
        code.append('PRINT"' + line.upper().replace('"', "'") + '"' if line else "PRINT")
    (ROOT / "coco/readme.bas").write_text("".join(f"{n * 10} {line}\n" for n, line in enumerate(code, 1)))


def apple2():
    """40 columns and 24 rows; capitals, as a II+ has no others; tokenized when the
    disk is made"""
    lines = (ROOT / "apple2/readme.txt").read_text().splitlines()
    lines += ["TEXT IS DRAWN BY PROPFONT:", ""]
    lines += wrapped((ROOT / "third_party/propfont/LICENSE").read_text())
    lines += ["THE FONTS ARE HELVETICA BOLD:", ""]
    lines += wrapped((ROOT / "src/fonts/COPYING.adobe").read_text())
    code = ["HOME"]
    for i, line in enumerate(lines):
        if i and i % PAGE == 0:
            code += ['PRINT "-- PRESS A KEY --";', "GET A$", "HOME"]
        code.append('PRINT "' + line.upper().replace('"', "'") + '"' if line else "PRINT")
    (ROOT / "apple2/readme.bas").write_text("".join(f"{n * 10} {line}\n" for n, line in enumerate(code, 1)))


main()
coco()
apple2()
