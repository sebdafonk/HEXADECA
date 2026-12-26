"""Images en relief de la façade matérielle (DecaTrack_assets/hw), calculées : hauteur -> normales ->
lumière. Aucune image source. A relancer après un changement, puis recompiler.

    python tools/ihm/make_hw_assets.py

Échelle : 3,102 pixels par unité de la façade (les images « 2x » du reste du pack). Les marges et les
bords à découper (juce::Slice) doivent correspondre à ceux de ui/src/PanelSkin.cpp.
"""
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

OUT = Path(__file__).resolve().parents[2] / "DecaTrack_assets" / "hw"
UNIT = 1.551                    # unités « 1x » par unité de façade
S = 2 * UNIT                    # pixels par unité de façade
LIGHT = np.array([-0.35, -0.75, 0.56])
LIGHT /= np.linalg.norm(LIGHT)
HALF = LIGHT + np.array([0, 0, 1.0])
HALF /= np.linalg.norm(HALF)
rng = np.random.default_rng(16)


def px(v):
    return int(round(v * S))


def grid(w, h):
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    return x + 0.5, y + 0.5


def sdf_round(x, y, cx, cy, hw, hh, r):
    qx = np.abs(x - cx) - (hw - r)
    qy = np.abs(y - cy) - (hh - r)
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


def shade(height, base, diffuse=0.75, spec=0.35, gloss=28, ambient=0.52, grain=0.0):
    gy, gx = np.gradient(height)
    n = np.dstack((-gx, -gy, np.ones_like(height)))
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    lam = np.clip((n * LIGHT).sum(2), 0, 1)
    k = (ambient + diffuse * lam + diffuse * 0.05) / (ambient + diffuse * LIGHT[2] + diffuse * 0.05)
    sp = np.clip((n * HALF).sum(2), 0, 1) ** gloss
    sp = np.clip(sp - HALF[2] ** gloss, 0, 1)
    rgb = np.array(base, np.float32)[None, None, :] * k[:, :, None] + 255 * spec * sp[:, :, None]
    if grain:
        rgb += rng.normal(0, grain, height.shape)[:, :, None]
    return np.clip(rgb, 0, 255)


def fillet(d, radius):
    t = np.clip(-d / radius, 0, 1)
    return radius * np.sqrt(np.clip(1 - (1 - t) ** 2, 0, 1))


def to_img(rgb, d):
    alpha = np.clip(0.5 - d, 0, 1) * 255
    return Image.fromarray(np.dstack((rgb, alpha)).astype(np.uint8), "RGBA")


class Canvas:
    def __init__(self, w, h):
        self.im = Image.new("RGBA", (w, h), (0, 0, 0, 0))

    def add(self, image, x=0, y=0):
        layer = Image.new("RGBA", self.im.size, (0, 0, 0, 0))
        layer.paste(image, (x, y))
        self.im = Image.alpha_composite(self.im, layer)

    def shadow(self, box, radius, blur, alpha, dx, dy):
        layer = Image.new("RGBA", self.im.size, (0, 0, 0, 0))
        ImageDraw.Draw(layer).rounded_rectangle(
            (box[0] + px(dx), box[1] + px(dy), box[2] + px(dx), box[3] + px(dy)), px(radius), fill=(0, 0, 0, alpha))
        self.im = Image.alpha_composite(self.im, layer.filter(ImageFilter.GaussianBlur(px(blur))))

    def block(self, box, radius, base, bevel, **kw):
        """Pièce en plastique à arête arrondie, ajustée à box (pixels)."""
        w, h = box[2] - box[0], box[3] - box[1]
        x, y = grid(w, h)
        d = sdf_round(x, y, w / 2, h / 2, w / 2, h / 2, radius)
        rgb = shade(fillet(d, bevel), base, **kw)
        ramp = np.linspace(1.10, 0.90, h, dtype=np.float32)[:, None, None]
        self.add(to_img(np.clip(rgb * ramp, 0, 255), d), box[0], box[1])

    def save(self, name):
        self.im.save(OUT / name, optimize=True)
        print(name, self.im.size)


def sized(width, height, pads):
    """Toile d'une pièce width x height (unités « 1x ») avec ses marges ; renvoie la boîte de la pièce."""
    left, top, right, bottom = pads
    canvas = Canvas((width + left + right) * 2, (height + top + bottom) * 2)
    return canvas, (left * 2, top * 2, (left + width) * 2, (top + height) * 2)


LIGHT_TINT = (176, 178, 182)     # « Light aluminium » (menu SKIN)


def cap(canvas, box, radius, depth, grain=0.0, tint=(44, 46, 51)):
    """Touche : logement noir, flanc (l'épaisseur), dessus légèrement creusé."""
    x0, y0, x1, y1 = box
    canvas.shadow(box, radius, blur=4.5, alpha=210, dx=2, dy=6)
    canvas.block((x0 - px(1.5), y0 - px(1.5), x1 + px(1.5), y1 + px(1.5)), px(radius + 1.5), (9, 9, 10), px(2), spec=0.08)
    canvas.block(box, px(radius), tuple(int(c * 0.55) for c in tint), px(3.5), spec=0.22)
    canvas.block((x0 + px(2), y0 + px(1), x1 - px(2), y1 - px(depth)), px(radius - 1), tint, px(3.2),
                 spec=0.42, gloss=22, grain=grain)


KEY_PADS = (12, 8, 20, 28)      # juce::Slice : marges gauche, haut, droite, bas


def keys():
    for name, depth in (("hw_key.png", 5.0), ("hw_key_down.png", 2.0)):
        canvas, box = sized(62, 56, KEY_PADS)
        cap(canvas, box, 7, depth)
        canvas.save(name)

    # Pad : 62 x 66 unités de façade, taille fixe.
    canvas, box = sized(round(62 * UNIT), round(66 * UNIT), KEY_PADS)
    cap(canvas, box, 9, 6.0, grain=1.6)
    canvas.save("hw_pad.png")


def light_keys():
    """Touches et pad gris clair, à la surface brossée ; mêmes tailles que les sombres."""
    for name, size, radius, depth in (("hw_key_light.png", (62, 56), 7, 5.0), ("hw_key_down_light.png", (62, 56), 7, 2.0),
                                      ("hw_pad_light.png", (round(62 * UNIT), round(66 * UNIT)), 9, 6.0)):
        canvas, box = sized(*size, KEY_PADS)
        cap(canvas, box, radius, depth, grain=1.2, tint=LIGHT_TINT)
        canvas.save(name)


def knob(name="hw_knob.png", light=False):
    """Encodeur de 52 unités sans son repère (tracé par le plugin), dans un carré de 116 unités."""
    size = px(116)
    canvas = Canvas(size, size)
    c = size / 2
    r = px(28)
    canvas.shadow((int(c - r), int(c - r), int(c + r), int(c + r)), 28, blur=7, alpha=235, dx=6, dy=11)
    x, y = grid(size, size)

    d = np.hypot(x - c, y - (c + r * 0.10)) - r * 1.02                  # embase
    canvas.add(to_img(shade(fillet(d, r * 0.18), (16, 16, 18), spec=0.18), d))

    for i in range(10):                                                 # flanc cranté, de bas en haut
        t = i / 9
        dx, dy = x - c, y - (c + r * (0.06 - 0.22 * t))
        rad, ang = np.hypot(dx, dy), np.arctan2(dy, dx)
        ridges = 0.5 + 0.5 * np.cos(ang * 38)
        d = rad - r * (0.86 - 0.03 * t) - ridges * r * 0.025
        lit = np.clip(-(dx * 0.45 + dy * 0.9) / (rad + 1e-3), 0, 1)
        lum = 13 + 30 * ridges * (0.35 + 0.65 * lit) + 9 * t + 26 * lit * np.clip((rad / r - 0.7) * 5, 0, 1)
        if light:
            lum = 62 + lum * 1.9
        canvas.add(to_img(np.clip(np.dstack((lum, lum, lum * (1.02 if light else 1.08))), 0, 255), d))

    rc = r * 0.66                                                       # chapeau brossé
    dx, dy = x - c, y - (c - r * 0.17)
    rad, ang = np.hypot(dx, dy), np.arctan2(dy, dx)
    d = rad - rc
    rgb = shade(fillet(d, r * 0.10), (184, 186, 190) if light else (48, 50, 55), spec=0.55, gloss=18)
    conic = 20 * np.cos(2 * (ang + 2.25)) + 9 * np.cos(4 * (ang + 0.6))
    rings = rng.normal(0, 3.0, int(rc) + 3)[np.clip(rad.astype(int), 0, int(rc) + 2)]
    rgb += ((conic * np.clip(rad / rc, 0, 1) + rings) * (rad < rc - r * 0.08))[:, :, None]
    canvas.add(to_img(np.clip(rgb, 0, 255), d))
    canvas.save(name)


def screw():
    size = px(40)
    canvas = Canvas(size, size)
    c = size / 2
    canvas.shadow((int(c - px(10)), int(c - px(10)), int(c + px(10)), int(c + px(10))), 10, blur=3, alpha=230, dx=2, dy=3)
    x, y = grid(size, size)
    for radius, base, bevel, kw in ((11, (10, 10, 11), 3, dict(spec=0.1)), (8, (150, 153, 160), 3.5, dict(spec=0.55, gloss=14))):
        d = np.hypot(x - c, y - c) - px(radius)
        canvas.add(to_img(shade(fillet(d, px(bevel)), base, **kw), d))
    points = []
    for i in range(12):
        a = i * math.pi / 6 + 0.3
        r = 5.0 if i % 2 == 0 else 2.7
        points.append((c + px(r) * math.cos(a), c + px(r) * math.sin(a)))
    ImageDraw.Draw(canvas.im).polygon(points, fill=(14, 14, 15, 255))
    canvas.save("hw_screw.png")


def fader_cap():
    canvas, box = sized(round(22 * UNIT), round(44 * UNIT), KEY_PADS)
    canvas.shadow(box, 4, blur=4, alpha=230, dx=4, dy=6)
    canvas.block(box, px(4), (24, 25, 28), px(3), spec=0.5)
    canvas.block((box[0] + px(3), box[1] + px(2), box[2] - px(3), box[3] - px(5)), px(3), (70, 73, 80), px(4),
                 spec=0.7, gloss=14, grain=1.5)
    x = (box[0] + box[2]) / 2
    ImageDraw.Draw(canvas.im).rectangle((x - px(1.5), box[1] + px(2), x + px(1.5), box[3] - px(5)), fill=(250, 250, 250, 255))
    canvas.save("hw_fader_cap.png")


def bezel():
    """Cadre de l'écran : plastique noir, creux noir ; l'intérieur de l'écran est peint par le plugin."""
    canvas, box = sized(124, 124, (30, 24, 44, 56))
    canvas.shadow(box, 18, blur=9, alpha=230, dx=4, dy=9)
    canvas.block(box, px(18), (24, 25, 28), px(5), spec=0.5, gloss=20)
    ImageDraw.Draw(canvas.im).rounded_rectangle(
        (box[0] + px(10), box[1] + px(10), box[2] - px(10), box[3] - px(10)), px(10), fill=(2, 2, 2, 255))
    canvas.save("hw_bezel.png")


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    keys()
    knob()
    screw()
    fader_cap()
    bezel()
    light_keys()                # après les sombres : leur tirage aléatoire ne change pas
    knob("hw_knob_light.png", light=True)
