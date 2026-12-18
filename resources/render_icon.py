"""Generate the QFlutter application icon (PNG sizes + multi-size Windows .ico).

Usage:  python resources/render_icon.py
Output: resources/icons/app_{1024,512,256,64,32}.png and resources/app.ico
Requires Pillow (pip install pillow).
"""

from __future__ import annotations

import os

from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
OUT_DIR = os.path.join(HERE, "icons")

# Work at 4x the 1024 master so every curve is supersampled before downscaling.
MASTER = 1024
SCALE = 2
S = MASTER * SCALE


def lerp(a: float, b: float, t: float) -> float:
    return a + (b - a) * t


def blend(c0: tuple[int, int, int], c1: tuple[int, int, int], t: float) -> tuple[int, int, int]:
    return (round(lerp(c0[0], c1[0], t)), round(lerp(c0[1], c1[1], t)), round(lerp(c0[2], c1[2], t)))


def gradient_background() -> Image.Image:
    """Diagonal navy -> blue -> deep indigo gradient with a cyan glow top-left."""
    stops = [
        (0.00, (59, 130, 246)),    # #3B82F6
        (0.52, (29, 64, 175)),     # #1D40AF
        (1.00, (9, 13, 44)),       # #090D2C
    ]
    grad = Image.new("RGB", (S, S))
    px = grad.load()
    for y in range(S):
        ty = y / (S - 1)
        for x in range(S):
            t = (x / (S - 1) + ty) * 0.5
            if t <= stops[1][0]:
                u = t / stops[1][0]
                c = blend(stops[0][1], stops[1][1], u)
            else:
                u = (t - stops[1][0]) / (1.0 - stops[1][0])
                c = blend(stops[1][1], stops[2][1], u)
            px[x, y] = c

    # Soft cyan radial glow in the upper-left corner. The radial sprite is made
    # large enough to fade to zero well before the canvas edges (no seams).
    glow = Image.radial_gradient("L")  # 256x256, 0 at centre -> 255 at edge
    glow_size = int(S * 1.7)
    glow = glow.resize((glow_size, glow_size), Image.LANCZOS)
    glow = glow.point(lambda v: max(0, 255 - v))
    glow = glow.point(lambda v: int(v * 0.30))
    glow_layer = Image.new("RGB", (S, S), (125, 211, 252))  # #7DD3FC
    full_glow = Image.new("L", (S, S), 0)
    full_glow.paste(
        glow,
        (int(S * 0.26 - glow_size / 2), int(S * 0.18 - glow_size / 2)),
    )
    grad = Image.composite(glow_layer, grad, full_glow)

    # Squircle mask (rounded square).
    radius = int(S * 0.225)
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, S - 1, S - 1), radius=radius, fill=255)

    out = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    out.paste(grad, (0, 0), mask)

    # Subtle inner highlight rim for a glassy edge.
    rim = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    rd = ImageDraw.Draw(rim)
    inset = int(S * 0.006)
    rd.rounded_rectangle(
        (inset, inset, S - 1 - inset, S - 1 - inset),
        radius=radius - inset,
        outline=(255, 255, 255, 54),
        width=int(S * 0.008),
    )
    out = Image.alpha_composite(out, rim)
    return out


def glyph_layer() -> Image.Image:
    """White 'Q' monogram: thick ring + diagonal tail, drawn on its own layer."""
    layer = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)

    cx, cy = S * 0.5, S * 0.488
    ring_r = S * 0.211        # centreline radius
    stroke = S * 0.094        # ring / tail thickness

    box = (cx - ring_r, cy - ring_r, cx + ring_r, cy + ring_r)
    draw.ellipse(box, outline=(255, 255, 255, 255), width=round(stroke))

    # Tail: starts on the ring at 48 deg and runs out at 45 deg to the corner.
    import math

    angle = math.radians(47.0)
    start = (cx + ring_r * math.cos(angle), cy + ring_r * math.sin(angle))
    end = (S * 0.757, S * 0.761)
    r = stroke * 0.5
    draw.line([start, end], fill=(255, 255, 255, 255), width=round(stroke))
    draw.ellipse([end[0] - r, end[1] - r, end[0] + r, end[1] + r], fill=(255, 255, 255, 255))
    draw.ellipse([start[0] - r, start[1] - r, start[0] + r, start[1] + r], fill=(255, 255, 255, 255))

    # Soft vertical tint so the glyph is not flat pure white.
    tint = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    td = ImageDraw.Draw(tint)
    td.rectangle((0, 0, S, S), fill=(214, 235, 255, 255))
    alpha = layer.getchannel("A")
    layer = Image.composite(tint, layer, alpha.point(lambda v: int(v * 0.55)))
    return layer


def build_master() -> Image.Image:
    bg = gradient_background()
    glyph = glyph_layer()

    # Drop shadow under the glyph.
    shadow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    shadow.paste((6, 10, 38, 255), (0, 0), glyph.getchannel("A"))
    shadow.putalpha(glyph.getchannel("A").point(lambda v: int(v * 0.55)))
    shadow = shadow.filter(ImageFilter.GaussianBlur(S * 0.022))
    shadow = shadow.transform(
        (S, S), Image.AFFINE, (1, 0, 0, 0, 1, -int(S * 0.016)), Image.BICUBIC
    )

    out = Image.alpha_composite(bg, shadow)
    out = Image.alpha_composite(out, glyph)
    return out


def main() -> None:
    os.makedirs(OUT_DIR, exist_ok=True)
    master = build_master()

    png_sizes = [1024, 512, 256, 64, 32]
    images = {}
    for size in png_sizes:
        img = master.resize((size, size), Image.LANCZOS)
        images[size] = img
        path = os.path.join(OUT_DIR, f"app_{size}.png")
        img.save(path, "PNG", optimize=True)
        print("wrote", path)

    ico_path = os.path.join(HERE, "app.ico")
    ico_sizes = [256, 192, 128, 96, 64, 48, 40, 32, 24, 20, 16]
    master.resize((1024, 1024), Image.LANCZOS).save(
        ico_path, format="ICO", sizes=[(s, s) for s in ico_sizes]
    )
    print("wrote", ico_path)


if __name__ == "__main__":
    main()
