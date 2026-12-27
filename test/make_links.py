#!/usr/bin/env python3
"""Writes an EPUB with every kind of link: make_links.py <out.epub>"""
import sys, zipfile
LONG = "https://example.org/a/very/long/path/" + "-".join(f"segment{i}" for i in range(14)) + "?ref=paperito&amp;lang=pt"
C1 = f"""<h1>Links</h1><p>A footnote<sup><a href="notes.xhtml#n1">1</a></sup> in the text.</p>
<p><a href="sub/c%20two.xhtml">Next chapter</a> in another folder.</p><p><a href="#end">End of this file</a></p>
<p><a href="https://github.com/cristiano-de-magalhaes/paperito">Project page</a> on the web.</p>
<p><a href="{LONG}">A long address, whose words go on for more than one line of the page</a>.</p>
<p><a href="gone.xhtml#x">Broken link</a>, and <a href="mailto:someone@example.org">an address</a>.</p>""" + "<p>Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor.</p>" * 60 + '<p id="end">THE END</p>'
C2 = "<h1>Chapter two</h1>" + "<p>Lorem ipsum dolor sit amet, consectetur adipiscing elit.</p>" * 40 + '<p><a href="../c1.xhtml">Back to the first</a></p>'
N = "<h1>Notes</h1>" + "<p>Filler, so that the note is on another page. Lorem ipsum dolor sit amet.</p>" * 30 + '<p id="n1">1. THE NOTE. <a href="c1.xhtml">Return</a></p>'
H = lambda t, b: f'<html xmlns="http://www.w3.org/1999/xhtml"><head><title>{t}</title></head><body>{b}</body></html>'
F = [("c1.xhtml", "Links", C1), ("sub/c two.xhtml", "Chapter two", C2), ("notes.xhtml", "Notes", N)]
with zipfile.ZipFile(sys.argv[1], "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("mimetype", "application/epub+zip", zipfile.ZIP_STORED)
    z.writestr("META-INF/container.xml", '<container><rootfiles><rootfile full-path="O/c.opf"/></rootfiles></container>')
    q = lambda s: s.replace(" ", "%20")
    z.writestr("O/c.opf", '<package><metadata><title>Links</title><language>en</language></metadata><manifest><item id="nav" href="nav.xhtml" properties="nav"/>'
               + "".join(f'<item id="i{i}" href="{q(f[0])}"/>' for i, f in enumerate(F)) + "</manifest><spine>" + "".join(f'<itemref idref="i{i}"/>' for i in range(len(F))) + "</spine></package>")
    z.writestr("O/nav.xhtml", H("nav", "<nav epub:type='toc'><ol>" + "".join(f'<li><a href="{q(f[0])}">{f[1]}</a></li>' for f in F) + "</ol></nav>"))
    for n, t, b in F: z.writestr("O/" + n, H(t, b))
