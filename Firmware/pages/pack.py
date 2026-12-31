#!/usr/bin/env python3
"""Packs the web pages Orbit serves over WiFi into src/pages.h, compressed. Run it after changing one: python3 pages/pack.py"""
import gzip, pathlib
here = pathlib.Path(__file__).parent
out = "#pragma once\n// Made by Firmware/pages/pack.py from the pages in that folder. Compressed with gzip, which every browser unpacks.\n#include <stdint.h>\nnamespace pages {\n"
for f in sorted(here.glob("*.html")):
    b = gzip.compress(f.read_bytes(), 9, mtime=0)
    out += f"static const uint8_t {f.stem}[] = {{{','.join(map(str, b))}}};\n"
    print(f.name, f.stat().st_size, "->", len(b))
(here.parent / "src/pages.h").write_text(out + "}\n")
