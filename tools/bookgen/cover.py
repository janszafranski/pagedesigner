#!/usr/bin/env python3
"""cover.py — the cover of the printed PAGEdesigner book, for Amazon KDP (JAN-1122).

One PDF page: back cover, spine and front cover as a single sheet, which is
what KDP's "Create a paperback cover" asks for. The size is KDP's own sum —

    width  = bleed + trim width + spine + trim width + bleed
    height = bleed + trim height + bleed            (bleed is 0.125 in)
    spine  = pages x 0.002252 in   white paper, black ink or standard colour
             pages x 0.002347 in   white paper, premium colour

— so the page count and the ink are arguments, and the cover has to be made
again whenever the interior's page count changes.

    python3 tools/bookgen/cover.py --pages 224 --ink standard --out cover.pdf

Everything on it is type and flat or graded colour in CMYK: no picture, so
nothing to fall under 300 PPI and no second colour space in the file. The
red is the banner's (assets/brand/banner.png), end to end.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import book  # noqa: E402 — registers the faces the interior is set in

from reportlab.lib.colors import CMYKColor  # noqa: E402
from reportlab.lib.styles import ParagraphStyle  # noqa: E402
from reportlab.lib.units import inch  # noqa: E402
from reportlab.pdfgen import canvas  # noqa: E402
from reportlab.platypus import Paragraph  # noqa: E402

BLEED = 0.125 * inch
TRIM_W, TRIM_H = 5 * inch, 8 * inch
PER_PAGE = {"standard": 0.002252, "bw": 0.002252, "premium": 0.002347}
SPINE_TEXT_FROM = 79          # KDP: no spine text under 79 pages
SPINE_CLEAR = 0.0625 * inch   # and this much clear each side of it
SAFE = 0.375 * inch           # type keeps this far inside the trim

RED_LIGHT = CMYKColor(0.05, 0.80, 0.70, 0.28)
RED_DARK = CMYKColor(0.10, 0.85, 0.75, 0.62)
WHITE = CMYKColor(0, 0, 0, 0)
PINK = CMYKColor(0, 0.22, 0.14, 0.12)
PALE = CMYKColor(0, 0.10, 0.06, 0.04)


def spine_width(pages, ink):
    return pages * PER_PAGE[ink]


def build(out, pages, ink, version):
    spine = spine_width(pages, ink) * inch
    width = BLEED + TRIM_W + spine + TRIM_W + BLEED
    height = BLEED + TRIM_H + BLEED
    c = canvas.Canvas(out, pagesize=(width, height), pageCompression=1)
    c.setTitle("just a… PAGEdesigner — cover")
    c.setAuthor("Jan Szafranski")

    # The banner's red, graded the way the banner is: lighter at the top left.
    c.linearGradient(0, height, width, 0, (RED_LIGHT, RED_DARK), extend=True)

    back_x = BLEED
    spine_x = BLEED + TRIM_W
    front_x = spine_x + spine

    # ---- front ---------------------------------------------------------------
    left = front_x + SAFE + 0.1 * inch
    y = BLEED + TRIM_H - 2.55 * inch
    c.setFillColor(PINK)
    c.setFont("Sans-Italic", 17)
    c.drawString(left, y + 0.62 * inch, "just a…")
    size = 43
    c.setFont("Sans", size)
    c.setFillColor(WHITE)
    c.drawString(left, y, "PAGE")
    c.setFillColor(PINK)
    c.drawString(left + c.stringWidth("PAGE", "Sans", size), y, "designer")
    c.setStrokeColor(PINK)
    c.setLineWidth(1)
    c.line(left, y - 0.3 * inch, front_x + TRIM_W - SAFE - 0.1 * inch, y - 0.3 * inch)
    c.setFillColor(WHITE)
    c.setFont("Sans-Bold", 16)
    c.drawString(left, y - 0.68 * inch, "The Manual and Resource Book")
    sub = ParagraphStyle("sub", fontName="Book", fontSize=11, leading=15.5, textColor=PALE)
    p = Paragraph("Desktop publishing on Linux: the User Guide, the How To topics with "
                  "their pictures, and every template, theme, graphic, frame and typeface "
                  "that ships with the application.", sub)
    w = TRIM_W - 2 * SAFE - 0.2 * inch
    _, h = p.wrap(w, 3 * inch)
    p.drawOn(c, left, y - 0.95 * inch - h)
    c.setFillColor(PINK)
    c.setFont("Sans", 11)
    c.drawString(left, BLEED + SAFE + 0.1 * inch, f"Version {version}")
    c.drawRightString(front_x + TRIM_W - SAFE - 0.1 * inch, BLEED + SAFE + 0.1 * inch,
                      "Jan Szafranski")

    # ---- back ----------------------------------------------------------------
    bx = back_x + SAFE + 0.1 * inch
    bw = TRIM_W - 2 * SAFE - 0.2 * inch
    head = ParagraphStyle("head", fontName="Sans-Bold", fontSize=15, leading=19.5,
                          textColor=WHITE)
    body = ParagraphStyle("body", fontName="Book", fontSize=10.5, leading=15,
                          textColor=PALE, spaceAfter=7)
    top = BLEED + TRIM_H - SAFE - 0.5 * inch
    for text, st in [
        ("Make a poster, a newsletter, a menu or a book, on Linux.", head),
        (None, None),
        ("<b>PAGEdesigner</b> is a desktop publishing application in the tradition of "
         "PagePlus: frames, master pages, colour schemes, and a page that prints the way "
         "it looks. This is the whole of its manual, on paper.", body),
        ("<b>Part One</b> is the Quick Start, the User Guide and every How To topic, "
         "each step with a picture of the part of the window it points at — after a "
         "numbered picture of the whole window, so that every name in the book has a "
         "place.", body),
        ("<b>Part Two</b> is everything the application ships: every design template, "
         "theme and colour scheme, graphic, background, picture frame, Gallery design "
         "and picture grid, and a specimen page for each bundled typeface. Pick it out "
         "here; find it in the application.", body),
    ]:
        if text is None:
            top -= 0.14 * inch
            continue
        p = Paragraph(book.symbols(text), st)
        _, h = p.wrap(bw, 6 * inch)
        p.drawOn(c, bx, top - h)
        top -= h + st.spaceAfter
    # KDP prints the barcode in a white box 2 x 1.2 in, 0.25 in from the spine
    # and from the bottom trim. Nothing of ours goes there.
    c.setFillColor(PINK)
    c.setFont("Sans-Italic", 10)
    c.drawString(bx, BLEED + SAFE + 0.1 * inch, "just a… collection of apps")

    # ---- spine ---------------------------------------------------------------
    if pages >= SPINE_TEXT_FROM:
        size = 11
        while size > 7 and size * 0.72 > spine - 2 * SPINE_CLEAR:
            size -= 0.5
        if size * 0.72 <= spine - 2 * SPINE_CLEAR:
            c.saveState()
            # Reads from the top down, as English-language spines do.
            c.translate(spine_x + spine / 2 - size * 0.36, BLEED + TRIM_H - SAFE - 0.1 * inch)
            c.rotate(-90)
            c.setFont("Sans", size)
            c.setFillColor(WHITE)
            c.drawString(0, 0, "PAGE")
            x = c.stringWidth("PAGE", "Sans", size)
            c.setFillColor(PINK)
            c.drawString(x, 0, "designer")
            x += c.stringWidth("designer  ", "Sans", size)
            c.setFillColor(PALE)
            c.setFont("Sans", size - 2)
            c.drawString(x + 6, 0.6, "The Manual and Resource Book")
            c.drawRightString(TRIM_H - 2 * SAFE - 0.2 * inch, 0.6, "Jan Szafranski")
            c.restoreState()
    c.showPage()
    c.save()
    return width / inch, height / inch, spine / inch


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--pages", type=int, required=True)
    ap.add_argument("--ink", choices=sorted(PER_PAGE), default="standard",
                    help="bw and standard colour are the same thickness on white paper")
    ap.add_argument("--version", default="2.6")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    w, h, s = build(os.path.abspath(a.out), a.pages, a.ink, a.version)
    print(f"{a.out}: {w:.3f} x {h:.3f} in, spine {s:.3f} in ({a.pages} pages, {a.ink})")


if __name__ == "__main__":
    sys.exit(main())
