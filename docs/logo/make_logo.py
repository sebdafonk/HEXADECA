"""Logo HEXADECA : ecrit les SVG (traces seuls, sans police) et les PNG a partir des memes polygones.

Usage : python docs/logo/make_logo.py
Blanc et violet seulement. Le X est le crossfader (deux voies qui se croisent) ; les seize barres sont
les seize pistes.
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

OUT = Path(__file__).resolve().parent
ASSETS = OUT.parents[1] / "DecaTrack_assets"  # le pack graphique du plugin
TRACKS = 16
CAP = 100            # hauteur des lettres
LETTER_GAP = 14
BAR_TOP, BAR_HEIGHT, BAR_GAP = 118, 12, 7
WORD = "HEXADECA"
SS = 4               # surechantillonnage des PNG

WHITE, VIOLET = "#ffffff", "#9b6cff"
DARK = {"ink": WHITE, "a": VIOLET, "b": VIOLET}          # sur fond sombre
LIGHT = {"ink": VIOLET, "a": VIOLET, "b": VIOLET}        # sur fond clair
ICON = {"ink": WHITE, "a": WHITE, "b": WHITE}            # sur le fond violet de l'icone
PANEL = "#1b1c1e"


def rect(x, y, w, h):
    return [(x, y), (x + w, y), (x + w, y + h), (x, y + h)]


# nom -> (largeur, [(couleur, polygone)])
GLYPHS = {
    "H": (88, [("ink", [(0, 0), (22, 0), (22, 39), (66, 39), (66, 0), (88, 0), (88, 100), (66, 100),
                        (66, 60), (22, 60), (22, 100), (0, 100)])]),
    # Les contrepoinçons (A, D) sont reliés au contour par une fente : un seul polygone.
    "A": (96, [("ink", [(0, 100), (36, 0), (48, 0), (48, 28), (37.5, 60), (58.5, 60), (48, 28), (48, 0),
                        (60, 0), (96, 100), (73, 100), (66, 80), (30, 80), (23, 100)])]),
    "D": (88, [("ink", [(0, 0), (54, 0), (88, 30), (88, 70), (54, 100), (0, 100), (0, 0), (22, 21),
                        (22, 79), (50, 79), (66, 64), (66, 36), (50, 21), (22, 21), (0, 0)])]),
    "C": (80, [("ink", [(30, 0), (80, 0), (80, 21), (36, 21), (22, 35), (22, 65), (36, 79), (80, 79),
                        (80, 100), (30, 100), (0, 72), (0, 28)])]),
    # La voie ambre passe dessous : coupee en deux, 6 unites de jour autour de la voie turquoise.
    "X": (96, [("a", [(0, 0), (28, 0), (45, 25), (31, 45.6)]),
               ("a", [(65, 54.4), (96, 100), (68, 100), (51, 75)]),
               ("b", [(68, 0), (96, 0), (28, 100), (0, 100)])]),
    "E": (68, [("ink", [(0, 0), (68, 0), (68, 21), (22, 21), (22, 39), (62, 39), (62, 60),
                        (22, 60), (22, 79), (68, 79), (68, 100), (0, 100)])]),
}

# Approche optique : les diagonales laissent deja de l'air.
KERN = {("X", "A"): -10, ("A", "D"): -2, ("C", "A"): -8}


def moved(points, dx, dy, k=1.0):
    return [(dx + x * k, dy + y * k) for x, y in points]


def bars(x, y, width, height, gap, colours):
    w = (width - gap * (TRACKS - 1)) / TRACKS
    return [(colours["a"], rect(x + i * (w + gap), y, w, height))
            for i in range(TRACKS)]


def wordmark(colours):
    """Rend (largeur, hauteur, [(couleur, polygone)])."""
    shapes, x, previous = [], 0, None
    for letter in WORD:
        if previous:
            x += LETTER_GAP + KERN.get((previous, letter), 0)
        width, parts = GLYPHS[letter]
        shapes += [(colours[name], moved(p, x, 0)) for name, p in parts]
        x, previous = x + width, letter
    shapes += bars(0, BAR_TOP, x, BAR_HEIGHT, BAR_GAP, colours)
    return x, BAR_TOP + BAR_HEIGHT, shapes


def icon(with_bars=True):
    """Icone carree 512 : le X et les seize barres (le X seul, plus grand, aux petites tailles)."""
    k, top = (2.6, 82) if with_bars else (3.4, 86)
    left = (512 - 96 * k) / 2
    shapes = [(ICON[name], moved(p, left, top, k)) for name, p in GLYPHS["X"][1]]
    if with_bars:
        shapes += bars(68, 392, 376, 40, 8, ICON)
    return 512, 512, shapes


def svg(path, width, height, shapes, pad=0, background=None, radius=0):
    w, h = width + 2 * pad, height + 2 * pad
    lines = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w:g}" height="{h:g}" '
             f'viewBox="0 0 {w:g} {h:g}">']
    if background:
        lines.append(f'  <rect width="{w:g}" height="{h:g}" rx="{radius}" fill="{background}"/>')
    for colour, points in shapes:
        d = " L".join(f"{round(x + pad, 2):g} {round(y + pad, 2):g}" for x, y in points)
        lines.append(f'  <path fill="{colour}" d="M{d} Z"/>')
    lines.append("</svg>")
    path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


def png(path, width, height, shapes, out_width, pad=0, background=None, radius=0):
    w, h = width + 2 * pad, height + 2 * pad
    out = (out_width, round(out_width * h / w))
    k = out_width * SS / w
    image = Image.new("RGBA", (out[0] * SS, out[1] * SS), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    if background:
        draw.rounded_rectangle([0, 0, image.width - 1, image.height - 1], radius * k, fill=background)
    for colour, points in shapes:
        draw.polygon([((x + pad) * k, (y + pad) * k) for x, y in points], fill=colour)
    image.resize(out, Image.LANCZOS).save(path)


def facade():
    """logo.png du pack (300 x 90 en 1x) : mot-symbole serigraphie avec son ombre portee."""
    width, height, shapes = wordmark(DARK)
    for scale in (1, 2):
        size = (300 * scale * SS, 90 * scale * SS)
        k = 270 * scale * SS / width
        left, top = 6 * scale * SS, 13 * scale * SS
        shadow, ink = (Image.new("RGBA", size, (0, 0, 0, 0)) for _ in range(2))
        drop = ImageDraw.Draw(shadow)
        draw = ImageDraw.Draw(ink)
        for colour, points in shapes:
            drop.polygon(moved(points, left, top + 2 * scale * SS, k), fill=(0, 0, 0, 215))
            draw.polygon(moved(points, left, top, k), fill=colour)
        shadow = shadow.filter(ImageFilter.GaussianBlur(scale * SS))
        image = Image.alpha_composite(shadow, ink)
        image.resize((300 * scale, 90 * scale), Image.LANCZOS).save(ASSETS / f"{scale}x" / "logo.png")


if __name__ == "__main__":
    facade()

    for suffix, colours, background in (("", DARK, PANEL), ("-light", LIGHT, "#ffffff")):
        width, height, shapes = wordmark(colours)
        svg(OUT / f"hexadeca-logo{suffix}.svg", width, height, shapes)
        png(OUT / f"hexadeca-logo{suffix}.png", width, height, shapes, 1200)
        png(OUT / f"apercu{suffix or '-dark'}.png", width, height, shapes, 900, 60, background)

    width, height, shapes = icon()
    svg(OUT / "hexadeca-icon.svg", width, height, shapes, background=VIOLET, radius=96)
    for size in (1024, 256, 64, 32):
        width, height, shapes = icon(with_bars=size > 64)
        png(OUT / f"hexadeca-icon-{size}.png", width, height, shapes, size, background=VIOLET, radius=96)
