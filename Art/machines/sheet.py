"""Puts pictures side by side into one, for the report and for comparing. Needs Pillow (pip install pillow); nothing else here does.

    python sheet.py out.jpg [columns=3] [width=1800] [kb=480] picture.jpg[:label] picture.jpg[:label] ..."""
import os, re, sys
from PIL import Image, ImageDraw, ImageFont

def sheet(target, items, columns=3, width=1800, kb=480, gap=6):
    cell = (width - gap * (columns + 1)) // columns; pics = []
    for path, label in items: im = Image.open(path).convert("RGB"); pics.append((im.resize((cell, round(im.height * cell / im.width)), Image.LANCZOS), label))
    rows = [pics[i:i + columns] for i in range(0, len(pics), columns)]; heights = [max(im.height for im, _ in r) for r in rows]; out = Image.new("RGB", (width, sum(heights) + gap * (len(rows) + 1)), (24, 25, 27)); draw = ImageDraw.Draw(out); size = max(15, cell // 26)
    try: font = ImageFont.truetype("arial.ttf", size)
    except OSError: font = ImageFont.load_default(size)
    y = gap
    for r, h in zip(rows, heights):
        for i, (im, label) in enumerate(r):
            x = gap + i * (cell + gap); out.paste(im, (x, y))
            if label: draw.text((x + size * .5, y + size * .4), label, font=font, fill=(255, 255, 255), stroke_width=max(1, size // 9), stroke_fill=(0, 0, 0))
        y += h + gap
    for q in (92, 88, 84, 78, 72, 64, 55, 45):
        out.save(target, quality=q, optimize=True)
        if os.path.getsize(target) <= kb * 1000: break
    print(f"{target}: {out.width} x {out.height}, {os.path.getsize(target) // 1000} KB")

if __name__ == "__main__":
    opts, items = {}, []
    for a in sys.argv[2:]:
        k, _, v = a.partition("=")
        if k in ("columns", "width", "kb") and v.isdigit(): opts[k] = int(v)
        else: m = re.match(r"(.+?\.(?:jpe?g|png)):(.*)$", a, re.I); items.append(m.groups() if m else (a, ""))
    sheet(sys.argv[1], items, **opts)
