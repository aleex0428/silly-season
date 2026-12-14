"""Draws Silly Season's logo: own artwork, no game, EA or F1 material.

Uso:
    python -I tools/make_logo.py proposals <dir>          # the three directions side by side (<dir>/propuestas.png)
    python -I tools/make_logo.py build <A|B|C> <dir>       # the chosen one: icon.png (512), mark.png (128, in game),
                                                           # header.png, header_mono.png

1.2.3: the user chose B (the SS monogram). icon.png -> the addon's icon.png, mark.png -> data/ui/mark.png,
header.png -> docs/logo-header.png (the README), header_mono.png -> docs/logo-header-mono.png.

Every shape is drawn at four times its size and scaled down, so the edges stay smooth at 64 px.
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

RED = (225, 6, 0, 255)
RED_DEEP = (150, 0, 0, 255)
DARK = (16, 17, 22, 255)
PANEL = (27, 29, 36, 255)
WHITE = (245, 245, 247, 255)
GREY = (150, 155, 168, 255)
X = 4  # supersampling


def font(size, weight="Bold", condensed=False):
    """Bahnschrift (Windows' DIN-like face), its bold (condensed) cut; Segoe UI Bold without it."""
    try:
        f = ImageFont.truetype("bahnschrift.ttf", size)
        try:
            f.set_variation_by_name(("Bold SemiCondensed" if condensed else weight).encode())
        except Exception:
            try:
                f.set_variation_by_axes([700, 75 if condensed else 100])
            except Exception:
                pass
        return f
    except OSError:
        return ImageFont.truetype("segoeuib.ttf", size)


def canvas(w, h, bg=(0, 0, 0, 0)):
    img = Image.new("RGBA", (w * X, h * X), bg)
    return img, ImageDraw.Draw(img)


def done(img):
    return img.resize((img.width // X, img.height // X), Image.LANCZOS)


def tile(d, s, fill=DARK, radius=0.22):
    d.rounded_rectangle([0, 0, s - 1, s - 1], radius=int(s * radius), fill=fill)


def slant(d, cx, cy, w, h, lean, fill):
    """A parallelogram leaning right by `lean` (pixels over its height), centred on (cx, cy)."""
    d.polygon([(cx - w / 2 + lean / 2, cy - h / 2), (cx + w / 2 + lean / 2, cy - h / 2),
               (cx + w / 2 - lean / 2, cy + h / 2), (cx - w / 2 - lean / 2, cy + h / 2)], fill=fill)


def arrow_head(d, x, y, size, angle, fill):
    a = math.radians(angle)
    pts = [(x + size * math.cos(a), y + size * math.sin(a)),
           (x + size * 0.75 * math.cos(a + 2.4), y + size * 0.75 * math.sin(a + 2.4)),
           (x + size * 0.75 * math.cos(a - 2.4), y + size * 0.75 * math.sin(a - 2.4))]
    d.polygon(pts, fill=fill)


# --- A: the double bar. The F7 header's "//" grown into a mark: two bars that swap places (one goes up, one down)
def bar_arrow(d, cx, cy, w, h, lean, up, fill):
    """A leaning bar that ends in an arrow head along its own slant: up (the top end) or down."""
    slant(d, cx, cy, w, h, lean, fill)
    ux, uy = (lean, -h) if up else (-lean, h)
    n = math.hypot(ux, uy)
    ux, uy = ux / n, uy / n
    ex, ey = (cx + lean / 2, cy - h / 2) if up else (cx - lean / 2, cy + h / 2)  # the end's centre
    px, py = -uy, ux                                                             # across the bar
    hw, hl = w * 0.95, w * 1.05
    d.polygon([(ex + px * hw, ey + py * hw), (ex - px * hw, ey - py * hw), (ex + ux * hl, ey + uy * hl)], fill=fill)


def mark_a(d, x0, y0, s, light=WHITE, accent=RED):
    cx, cy = x0 + s / 2, y0 + s / 2
    w, h, lean = s * 0.15, s * 0.44, s * 0.17
    # where each one goes: the white one up, the red one down
    bar_arrow(d, cx - s * 0.12, cy + s * 0.02, w, h, lean, True, light)
    bar_arrow(d, cx + s * 0.12, cy - s * 0.02, w, h, lean, False, accent)


def icon_a(s=512):
    img, d = canvas(s, s)
    S = s * X
    tile(d, S)
    # the red band along the top, inside the tile's rounded corners
    band = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(band).rectangle([0, 0, S, int(S * 0.075)], fill=RED)
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, S - 1, S - 1], radius=int(S * 0.22), fill=255)
    img.paste(band, (0, 0), Image.composite(band.getchannel("A"), Image.new("L", (S, S), 0), mask))
    mark_a(d, 0, int(S * 0.03), S)
    return done(img)


# --- B: the monogram. "SS" in a heavy slanted cut on red, cut by a dark line: one name, two seats
def mark_b(d, x0, y0, s, fg=WHITE, cut=RED):
    f = font(int(s * 0.62), condensed=True)
    text = "SS"
    bb = d.textbbox((0, 0), text, font=f)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    layer = Image.new("RGBA", (int(tw * 1.5), int(th * 1.6)), (0, 0, 0, 0))
    ld = ImageDraw.Draw(layer)
    ld.text((int(tw * 0.25) - bb[0], int(th * 0.3) - bb[1]), text, font=f, fill=fg)
    layer = layer.transform(layer.size, Image.AFFINE, (1, 0.22, -layer.height * 0.11, 0, 1, 0), Image.BICUBIC)
    # the speed cut across the middle
    cd = ImageDraw.Draw(layer)
    mid = int(th * 0.3 + th / 2)
    cd.rectangle([0, mid - int(s * 0.022), layer.width, mid + int(s * 0.022)], fill=(0, 0, 0, 0))
    return layer


def icon_b(s=512):
    img, d = canvas(s, s)
    S = s * X
    tile(d, S, fill=RED)
    # a darker corner, for depth
    shade = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    sd = ImageDraw.Draw(shade)
    sd.polygon([(S * 0.55, S), (S, S * 0.45), (S, S)], fill=(0, 0, 0, 70))
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, S - 1, S - 1], radius=int(S * 0.22), fill=255)
    img.paste(Image.alpha_composite(img, shade), (0, 0), mask)
    layer = mark_b(d, 0, 0, S)
    img.alpha_composite(layer, (int((S - layer.width) / 2), int((S - layer.height) / 2)))
    return done(img)


# --- C: the roundel. Two arrows chasing each other round a disc: the market's merry-go-round of seats
def mark_c(d, x0, y0, s, ring=RED, arrows=WHITE, disc=DARK):
    cx, cy, r = x0 + s / 2, y0 + s / 2, s * 0.46
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=disc)
    d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=ring, width=int(s * 0.045))
    ra, wid = s * 0.27, int(s * 0.075)
    rm = ra - wid / 2  # the stroke's middle (PIL draws an arc's width inwards)
    for start, col in ((200, arrows), (20, ring)):
        span = 120
        d.arc([cx - ra, cy - ra, cx + ra, cy + ra], start, start + span, fill=col, width=wid)
        end = math.radians(start + span)
        ex, ey = cx + rm * math.cos(end), cy + rm * math.sin(end)  # the stroke's end, on its middle
        tx, ty = -math.sin(end), math.cos(end)                     # clockwise: where the arrow goes
        ox, oy = math.cos(end), math.sin(end)                      # outwards
        hw, hl = wid * 1.05, wid * 1.25
        d.polygon([(ex + ox * hw, ey + oy * hw), (ex - ox * hw, ey - oy * hw), (ex + tx * hl, ey + ty * hl)], fill=col)
    f = font(int(s * 0.16), condensed=True)
    bb = d.textbbox((0, 0), "SS", font=f)
    d.text((cx - (bb[2] - bb[0]) / 2 - bb[0], cy - (bb[3] - bb[1]) / 2 - bb[1]), "SS", font=f, fill=WHITE)


def icon_c(s=512):
    img, d = canvas(s, s)
    S = s * X
    tile(d, S, fill=PANEL)
    mark_c(d, 0, 0, S)
    return done(img)


ICONS = {"A": icon_a, "B": icon_b, "C": icon_c}
NAMES = {"A": "A · Doble barra", "B": "B · Monograma SS", "C": "C · Carrusel"}


def header(kind, w=1200, h=300, mono=False):
    """The horizontal lock-up: the mark, then SILLY SEASON in two weights, on the dark panel colour."""
    img, d = canvas(w, h, DARK if not mono else (0, 0, 0, 0))
    W, H = w * X, h * X
    m = int(H * 0.74)
    x0, y0 = int(H * 0.13), int((H - m) / 2)
    light, accent = (WHITE, WHITE if mono else RED)
    if kind == "A":
        mark_a(d, x0, y0, m, light, accent)
    elif kind == "B":
        d.rounded_rectangle([x0, y0, x0 + m, y0 + m], radius=int(m * 0.22), fill=accent if not mono else (0, 0, 0, 0),
                            outline=None if not mono else WHITE, width=int(m * 0.05))
        layer = mark_b(d, 0, 0, m, fg=WHITE)
        img.alpha_composite(layer, (x0 + int((m - layer.width) / 2), y0 + int((m - layer.height) / 2)))
    else:
        mark_c(d, x0, y0, m, ring=accent, arrows=WHITE, disc=DARK if not mono else (0, 0, 0, 0))
    tx = x0 + m + int(H * 0.16)
    big, small = font(int(H * 0.34), condensed=True), font(int(H * 0.13), weight="SemiBold")
    d.text((tx, int(H * 0.20)), "SILLY", font=big, fill=WHITE)
    sb = d.textbbox((tx, int(H * 0.20)), "SILLY ", font=big)
    d.text((sb[2], int(H * 0.20)), "SEASON", font=big, fill=accent if kind != "B" or mono else RED)
    d.text((tx + int(H * 0.01), int(H * 0.64)), "THE DRIVER MARKET  ·  F1 25", font=small, fill=GREY)
    return done(img)


def proposals(out):
    os.makedirs(out, exist_ok=True)
    row_h, pad = 300, 36
    sheet = Image.new("RGBA", (pad * 2 + 256 + 24 + 128 + 24 + 64 + 40 + 1200, pad + 3 * (row_h + 70)), (10, 11, 14, 255))
    sd = ImageDraw.Draw(sheet)
    label = font(30, weight="SemiBold")
    y = pad
    for k in "ABC":
        icon = ICONS[k](512)
        icon.save(os.path.join(out, f"propuesta_{k}_icono.png"))
        hd = header(k)
        hd.save(os.path.join(out, f"propuesta_{k}_encabezado.png"))
        sd.text((pad, y), NAMES[k], font=label, fill=WHITE)
        y += 46
        x = pad
        for size in (256, 128, 64):
            sheet.alpha_composite(icon.resize((size, size), Image.LANCZOS), (x, y + (256 - size) // 2))
            x += size + 24
        x += 16
        sheet.alpha_composite(hd.resize((1200 // 2 * 2 // 2, 300 // 2), Image.LANCZOS), (x, y))
        mono = header(k, mono=True)
        bg = Image.new("RGBA", (600, 150), (40, 42, 50, 255))
        bg.alpha_composite(mono.resize((600, 150), Image.LANCZOS))
        sheet.alpha_composite(bg, (x + 610, y))
        sd.text((x, y + 160), "encabezado (F7, Team HQ, GitHub)", font=font(20, weight="SemiBold"), fill=GREY)
        sd.text((x + 610, y + 160), "monocromo (avisos en el juego)", font=font(20, weight="SemiBold"), fill=GREY)
        y += row_h + 24
    sheet.convert("RGB").save(os.path.join(out, "propuestas.png"))
    print("propuestas en", os.path.join(out, "propuestas.png"))


def build(kind, out):
    os.makedirs(out, exist_ok=True)
    ICONS[kind](512).save(os.path.join(out, "icon.png"))
    ICONS[kind](128).save(os.path.join(out, "mark.png"))  # the in-game texture (data/ui/mark.png)
    header(kind).save(os.path.join(out, "header.png"))
    header(kind, mono=True).save(os.path.join(out, "header_mono.png"))
    print("logo", kind, "en", out)


if __name__ == "__main__":
    if len(sys.argv) >= 3 and sys.argv[1] == "proposals":
        proposals(sys.argv[2])
    elif len(sys.argv) >= 4 and sys.argv[1] == "build" and sys.argv[2] in ICONS:
        build(sys.argv[2], sys.argv[3])
    else:
        print(__doc__)
        sys.exit(2)
