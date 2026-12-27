#!/usr/bin/env python3
"""Turns the simulator's screens into pictures of the device: render_shots.py <dir with .pgm> <out dir>"""
import glob, os, sys
from PIL import Image, ImageDraw, ImageFont
src, out = sys.argv[1:3]; os.makedirs(f"{out}/telas", exist_ok=True)
F = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../assets/fonts/")
NAMES = {}
for l in """01 Início|02 Memória interna ou cartão SD|03 Pastas|04 Livros da pasta|05 Segurar um arquivo|06 Capa do livro|07 Início de capítulo|08 Leitura|09 Canto superior direito|10 Página marcada|11 Canto superior esquerdo|12 Tocar e segurar: menu|13 Menu com outros ajustes|14 Página com os ajustes|15 Sumário|16 Ir para|17 PDF: página inteira|18 PDF: menu|19 PDF: sem bordas|20 PDF: só texto|21 e-badge vazio|22 e-badge|23 e-badge: menu|24 e-badge: tela cheia|25 utilities""".split("|"): NAMES[l[:2]] = l[3:]
# e-paper is neither black nor white
LUT = [round(a + (b - a) * i / 255) for a, b in ((38, 226), (38, 225), (40, 219)) for i in range(256)]
def device(p):
    s = Image.open(p).convert("RGB").point(LUT)
    w, h = 540 + 56, 960 + 56
    k = Image.new("L", (w * 2, h * 2), 0); ImageDraw.Draw(k).rounded_rectangle((0, 0, w * 2 - 1, h * 2 - 1), 44, fill=255)
    d = Image.new("RGB", (w, h), (246, 246, 244)); g = ImageDraw.Draw(d)
    g.rounded_rectangle((1, 1, w - 2, h - 2), 22, outline=(196, 196, 192), width=2)
    g.rectangle((26, 26, w - 27, h - 27), outline=(205, 205, 200), width=2)
    d.paste(s, (28, 28)); return d, k.resize((w, h))
def sheet(files, title, path, cols):
    f, t = ImageFont.truetype(F + "atkinson-b.ttf", 30), ImageFont.truetype(F + "atkinson-b.ttf", 56)
    W, H = 596 + 50, 1016 + 100; rows = -(-len(files) // cols)
    o = Image.new("RGB", (cols * W + 50, rows * H + 170), (122, 128, 134)); g = ImageDraw.Draw(o); g.text((50, 60), title, font=t, fill="white")
    for i, p in enumerate(files):
        d, k = device(p); x, y = 50 + i % cols * W, 160 + i // cols * H
        o.paste(d, (x, y), k); g.text((x + 298, y + 1046), NAMES[os.path.basename(p)[:2]], font=f, fill="white", anchor="mm")
    o.resize((o.width * 6 // 10, o.height * 6 // 10), Image.LANCZOS).save(path)
fs = sorted(glob.glob(f"{src}/*.pgm")); n = lambda a, b: [p for p in fs if a <= int(os.path.basename(p)[:2]) <= b]
for p in fs: Image.open(p).save(f"{out}/telas/{os.path.basename(p)[:-4]}.png")
sheet([n(8, 8)[0], n(12, 12)[0], n(11, 11)[0], n(22, 22)[0]], "Paperito: visão geral", f"{out}/0-visao-geral.png", 4)
sheet(n(6, 14)[:9], "Aba e-reader: leitura, marcadores e menu", f"{out}/1-leitura.png", 5)
sheet(n(1, 5) + n(15, 20), "Aba e-reader: arquivos, sumário e PDF", f"{out}/2-arquivos-e-pdf.png", 6)
sheet(n(21, 25), "Abas e-badge e utilities", f"{out}/3-badge-e-utilities.png", 5)
