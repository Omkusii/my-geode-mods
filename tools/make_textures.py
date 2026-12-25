#!/usr/bin/env python3
"""Generate the Omkusii Mod Installer button texture and logo.

Design (from the spec): a paper plane flying through the letter "O",
motion-style, green Geometry Dash background, black + white outline
like the original GD buttons. Drawn at 4x and downscaled for clean edges.
Outputs:
  resources/installer-button.png  128x128 (the in-game button sprite)
  logo.png                        336x336 (Geode mod logo)
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
S = 1024  # master canvas
FONT_CANDIDATES = [
    "/usr/share/fonts/truetype/noto/NotoSans-Black.ttf",
    "/usr/share/fonts/truetype/noto/NotoSans-ExtraBold.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
]
FONT = next((p for p in FONT_CANDIDATES if Path(p).exists()), FONT_CANDIDATES[0])


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))


def draw_master() -> Image.Image:
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    # --- green rounded-square base with vertical gradient ---
    box = (36, 36, S - 36, S - 36)
    radius = 190
    grad = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    gd = ImageDraw.Draw(grad)
    top, bottom = (124, 252, 0), (0, 168, 24)  # GD green
    for y in range(S):
        gd.line([(0, y), (S, y)], fill=lerp(top, bottom, y / S) + (255,))
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle(box, radius=radius, fill=255)
    img.paste(grad, (0, 0), mask)
    d = ImageDraw.Draw(img)

    # subtle top gloss
    gloss = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(gloss).rounded_rectangle(
        (70, 60, S - 70, 430), radius=150, fill=(255, 255, 255, 46)
    )
    gloss.putalpha(
        Image.composite(gloss.split()[3], Image.new("L", (S, S), 0), mask)
    )
    img.alpha_composite(gloss)
    d = ImageDraw.Draw(img)

    # --- black + white outline, GD button style ---
    d.rounded_rectangle(box, radius=radius, outline=(0, 0, 0, 255), width=44)
    inset = 58
    d.rounded_rectangle(
        (box[0] + inset, box[1] + inset, box[2] - inset, box[3] - inset),
        radius=radius - inset + 20,
        outline=(255, 255, 255, 255),
        width=20,
    )

    # --- motion trail behind the plane (dashed swoosh) ---
    trail = [(132, 806), (268, 752), (392, 682), (492, 606)]
    for i in range(len(trail) - 1):
        w = 26 - i * 5
        d.line([trail[i], trail[i + 1]], fill=(255, 255, 255, 200), width=w)
    for x, y, r in [(132, 806, 18), (214, 778, 14), (312, 730, 11)]:
        d.ellipse((x - r, y - r, x + r, y + r), fill=(255, 255, 255, 220))

    # --- big letter O, white with black outline ---
    font = ImageFont.truetype(FONT, 580)
    d.text(
        (S / 2 - 110, S / 2 + 90),
        "O",
        font=font,
        anchor="mm",
        fill=(255, 255, 255, 255),
        stroke_width=34,
        stroke_fill=(0, 0, 0, 255),
    )

    # --- paper plane flying up-right through the O ---
    # nose top-right, tail bottom-left; three facets like folded paper
    nose = (896, 208)
    tail_top = (478, 452)
    tail_bot = (612, 738)
    fold = (652, 528)
    wing = (408, 648)
    plane = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    pd = ImageDraw.Draw(plane)
    pd.polygon([nose, tail_top, fold], fill=(255, 255, 255, 255))        # top wing
    pd.polygon([nose, fold, tail_bot], fill=(205, 225, 240, 255))        # side
    pd.polygon([fold, wing, tail_bot], fill=(160, 190, 215, 255))        # underside
    for pts in ([nose, tail_top, fold], [nose, fold, tail_bot], [fold, wing, tail_bot]):
        pd.line(pts + [pts[0]], fill=(0, 0, 0, 255), width=26, joint="curve")
    pd.line([nose, fold], fill=(0, 0, 0, 255), width=18)
    img.alpha_composite(plane)

    # speed lines near the nose
    d = ImageDraw.Draw(img)
    for (x1, y1, x2, y2) in [(596, 196, 706, 168), (560, 292, 664, 266)]:
        d.line([(x1, y1), (x2, y2)], fill=(255, 255, 255, 235), width=22)
    return img


def main() -> None:
    master = draw_master()
    (ROOT / "resources").mkdir(exist_ok=True)
    master.resize((128, 128), Image.LANCZOS).save(ROOT / "resources" / "installer-button.png")
    master.resize((336, 336), Image.LANCZOS).save(ROOT / "logo.png")
    master.save(ROOT / "tools" / "texture-master-1024.png")
    print("wrote resources/installer-button.png (128x128), logo.png (336x336)")


if __name__ == "__main__":
    main()
