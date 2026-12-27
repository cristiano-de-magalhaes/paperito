#!/usr/bin/env python3
"""Every tr("...") needs a row in i18n.cpp with the same %n in all languages, and no accented text may skip tr()."""
import glob, os, re, sys
C = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../lib/core/")
table = re.findall(r'\{' + r',\s*'.join(['"(.*?)"'] * 9) + r'\}', open(C + "i18n.cpp").read().split("TEXT[]")[1].split("};")[0])
keys, bad, used = {r[0] for r in table}, [], set()
for r in table:
    if len({tuple(sorted(set(re.findall(r"%\d", t)))) for t in r}) != 1: bad.append(f"different arguments: {r[0]}")
    if not all(r): bad.append(f"empty: {r[0]}")
if len(keys) != len(table): bad.append("repeated rows")
for f in glob.glob(C + "*.cpp"):
    if f.endswith("i18n.cpp"): continue
    for n, l in enumerate(open(f), 1):
        code = l.split("//")[0] if "http" not in l else l
        for s in re.findall(r'\btr\("(.*?)"', code):
            used.add(s)
            if s not in keys: bad.append(f"{os.path.basename(f)}:{n}: not translated: {s}")
        for s in re.findall(r'(?<!\btr\()"([^"]*)"', code):
            if s in keys: used.add(s)
            elif re.search(r"[À-ÿ]", s): bad.append(f"{os.path.basename(f)}:{n}: outside tr(): {s}")
bad += [f"unused: {k}" for k in keys - used]
try:
    from fontTools.ttLib import TTFont
    has = {c for n in ("atkinson-r", "sans-r", "literata-r", "cjk") for c in TTFont(C + f"../../assets/fonts/{n}.ttf").getBestCmap()}
    lost = {c for c in open(C + "i18n.cpp").read() if ord(c) > 32 and ord(c) not in has}
    if lost: bad.append("not in the fonts, run scripts/make_fonts.py: " + "".join(sorted(lost)))
except ImportError: print("fontTools is missing: glyphs not checked")
print("\n".join(bad) or f"OK, {len(table)} texts in {len(table[0])} languages"); sys.exit(bool(bad))
