"""Builds the embedded reader fonts: static instances, subset to Latin/Greek/Cyrillic."""
import sys, os
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from fontTools import subset
src, dst = sys.argv[1], sys.argv[2]
os.makedirs(dst, exist_ok=True)
U = [(0x20,0x7e),(0xa0,0x17f),(0x18f,0x18f),(0x192,0x192),(0x1a0,0x1b0),(0x1cd,0x1dc),(0x1fa,0x21b),(0x237,0x237),
     (0x259,0x259),(0x2b9,0x2dd),(0x300,0x30c),(0x323,0x323),(0x370,0x3ff),(0x400,0x45f),(0x490,0x491),(0x1e00,0x1ef9),
     (0x2010,0x2044),(0x2070,0x209f),(0x20a0,0x20bf),(0x2100,0x214f),(0x2150,0x215e),(0x2190,0x2199),(0x2200,0x22ff),
     (0x25a0,0x25ff),(0x2713,0x2717),(0xfb00,0xfb04),(0xfffd,0xfffd)]
uni = [c for a,b in U for c in range(a,b+1)]
jobs = [("literata-r","lit",{"wght":400,"opsz":14}),("literata-b","lit",{"wght":700,"opsz":14}),
        ("literata-i","liti",{"wght":400,"opsz":14}),("literata-z","liti",{"wght":700,"opsz":14}),
        ("bitter-r","bit",{"wght":420}),("bitter-b","bit",{"wght":700}),("bitter-i","biti",{"wght":420}),("bitter-z","biti",{"wght":700}),
        ("atkinson-r","atk-Regular",None),("atkinson-b","atk-Bold",None),("atkinson-i","atk-Italic",None),("atkinson-z","atk-BoldItalic",None)]
for out, name, axes in jobs:
    f = TTFont(f"{src}/{name}.ttf")
    if axes: f = instancer.instantiateVariableFont(f, axes)
    o = subset.Options(); o.layout_features = []; o.hinting = False; o.name_IDs = [1,2]; o.notdef_outline = True
    o.drop_tables += ["GPOS","GSUB","GDEF","DSIG","STAT","MVAR","HVAR","gasp"]
    s = subset.Subsetter(o); s.populate(unicodes=uni); s.subset(f)
    f.save(f"{dst}/{out}.ttf"); print(out, os.path.getsize(f"{dst}/{out}.ttf"), len(f.getBestCmap()))

# What the families above lack: Cyrillic for the interface (Noto Sans) and the common Chinese,
# Japanese and Korean characters (Droid Sans Fallback): GB 2312 level 1, JIS X 0208 level 1, KS X 1001.
def level(codec, rows):
    out = set()
    for a in rows:
        for b in range(0xa1, 0xff):
            try: out.add(ord(bytes([a, b]).decode(codec)))
            except UnicodeDecodeError: pass
    return out
CJK = level("gb2312", range(0xb0, 0xd8)) | level("euc_jp", range(0xb0, 0xd0)) | level("euc_kr", range(0xb0, 0xc9))
CJK |= {*range(0x3000, 0x3100), *range(0x3131, 0x318f), *range(0xff01, 0xff5f)}
# and whatever the interface itself uses
CJK |= {ord(c) for c in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../lib/core/i18n.cpp")).read() if ord(c) >= 0x2e80}
CYR = [*range(0x400, 0x460), 0x490, 0x491, 0x2116]
for out, name, axes, chars in [("sans-r", "NotoSans", {"wght": 400, "wdth": 100}, CYR), ("sans-b", "NotoSans", {"wght": 700, "wdth": 100}, CYR), ("cjk", "DroidSansFallback", None, CJK)]:
    f = TTFont(f"{src}/{name}.ttf")
    if axes: f = instancer.instantiateVariableFont(f, axes)
    o = subset.Options(); o.layout_features = []; o.hinting = False; o.name_IDs = [1, 2]; o.notdef_outline = True
    o.drop_tables += ["GPOS", "GSUB", "GDEF", "DSIG", "STAT", "MVAR", "HVAR", "gasp", "vhea", "vmtx"]
    s = subset.Subsetter(o); s.populate(unicodes=chars); s.subset(f)
    f.save(f"{dst}/{out}.ttf"); print(out, os.path.getsize(f"{dst}/{out}.ttf"), len(f.getBestCmap()), "missing", sorted(map(chr, set(chars) - set(f.getBestCmap())))[:20])
