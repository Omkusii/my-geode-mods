#!/usr/bin/env python3
"""Generate the Jade-style UI textures for Omkusii Mod Installer.

Outputs (UHD, Geode downscales them itself):
  resources/panel-bg.png       1840x1200  dark panel, teal frame
  resources/icon-download.png  256x256    green circle, white down arrow
  resources/icon-update.png    256x256    orange circle, white up arrow
  resources/icon-installed.png 256x256    teal circle, white gear
  resources/icon-blocked.png   256x256    gray circle, white X
  resources/icon-loading.png   256x256    gray circle, white dots
"""
import math
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
RES = ROOT / "resources"
RES.mkdir(exist_ok=True)


def vgradient(size, top, bottom):
    w, h = size
    img = Image.new("RGB", (1, h))
    for y in range(h):
        t = y / max(h - 1, 1)
        img.putpixel((0, y), tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3)))
    return img.resize((w, h))


def panel():
    # Popup is 460x300 GD units; UHD texture is 4x.
    W, H = 1840, 1200
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    # White outline + black edge, like GD panels.
    d.rounded_rectangle([4, 4, W - 5, H - 5], radius=36, fill=(255, 255, 255, 255))
    d.rounded_rectangle([14, 14, W - 15, H - 15], radius=30, fill=(10, 10, 12, 255))

    # Teal frame body with vertical gradient.
    frame = vgradient((W, H), (74, 184, 146), (26, 104, 80)).convert("RGBA")
    mask = Image.new("L", (W, H), 0)
    ImageDraw.Draw(mask).rounded_rectangle([24, 24, W - 25, H - 25], radius=24, fill=255)
    img.paste(frame, (0, 0), mask)
    d = ImageDraw.Draw(img)

    # Frame geometry (px): top/bottom bars and side bars.
    top_h, bot_h, side_w = 150, 150, 76
    inner = [24 + side_w, 24 + top_h, W - 25 - side_w, H - 25 - bot_h]

    # Dark inner body.
    body = vgradient((inner[2] - inner[0], inner[3] - inner[1]),
                     (46, 51, 60), (32, 36, 43)).convert("RGBA")
    img.paste(body, (inner[0], inner[1]))
    d = ImageDraw.Draw(img)

    # Inner shadow lines where frame meets body.
    d.rectangle([inner[0], inner[1], inner[2], inner[1] + 6], fill=(0, 0, 0, 110))
    d.rectangle([inner[0], inner[3] - 6, inner[2], inner[3]], fill=(255, 255, 255, 40))

    # Segment grooves on the frame (Jade-style panel joints).
    groove = (16, 70, 54, 255)
    highlight = (140, 230, 195, 120)
    for x in (24 + 190, W - 25 - 190):  # top bar joints
        d.rectangle([x, 24, x + 8, 24 + top_h], fill=groove)
        d.rectangle([x + 8, 24, x + 12, 24 + top_h], fill=highlight)
    for x in (24 + 300, W // 2 - 90, W // 2 + 82, W - 25 - 308):  # bottom joints
        d.rectangle([x, H - 25 - bot_h, x + 8, H - 25], fill=groove)
        d.rectangle([x + 8, H - 25 - bot_h, x + 12, H - 25], fill=highlight)

    # Glossy highlight along the top bar.
    gloss = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(gloss)
    gd.rounded_rectangle([24, 24, W - 25, 24 + 46], radius=24, fill=(255, 255, 255, 46))
    img.alpha_composite(gloss)

    img.save(RES / "panel-bg.png")
    print("panel-bg.png", img.size)


def circle_icon(name, top, bottom, draw_glyph):
    S = 256
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    # White outline, black edge.
    d = ImageDraw.Draw(img)
    d.ellipse([4, 4, S - 5, S - 5], fill=(255, 255, 255, 255))
    d.ellipse([13, 13, S - 14, S - 14], fill=(10, 10, 12, 255))
    grad = vgradient((S, S), top, bottom).convert("RGBA")
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).ellipse([21, 21, S - 22, S - 22], fill=255)
    img.paste(grad, (0, 0), mask)
    d = ImageDraw.Draw(img)
    # Top gloss.
    gloss = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(gloss).ellipse([38, 26, S - 39, 108], fill=(255, 255, 255, 52))
    img.alpha_composite(gloss)
    d = ImageDraw.Draw(img)
    draw_glyph(d, S)
    img.save(RES / name)
    print(name, img.size)


def arrow(direction):
    def glyph(d, S):
        cx = S // 2
        if direction == "down":
            d.rectangle([cx - 17, 62, cx + 17, 138], fill=(255, 255, 255, 255))
            d.polygon([(cx - 46, 128), (cx + 46, 128), (cx, 198)], fill=(255, 255, 255, 255))
        else:
            d.rectangle([cx - 17, 118, cx + 17, 194], fill=(255, 255, 255, 255))
            d.polygon([(cx - 46, 128), (cx + 46, 128), (cx, 58)], fill=(255, 255, 255, 255))
    return glyph


def gear(d, S):
    cx = cy = S // 2
    for i in range(8):
        a = math.radians(i * 45)
        x, y = cx + 52 * math.cos(a), cy + 52 * math.sin(a)
        d.ellipse([x - 21, y - 21, x + 21, y + 21], fill=(255, 255, 255, 255))
    d.ellipse([cx - 58, cy - 58, cx + 58, cy + 58], fill=(255, 255, 255, 255))
    d.ellipse([cx - 26, cy - 26, cx + 26, cy + 26], fill=(38, 140, 110, 255))


def cross(d, S):
    w = 20
    d.line([84, 84, S - 84, S - 84], fill=(255, 255, 255, 255), width=w)
    d.line([S - 84, 84, 84, S - 84], fill=(255, 255, 255, 255), width=w)


def dots(d, S):
    cy = S // 2
    for cx in (78, 128, 178):
        d.ellipse([cx - 15, cy - 15, cx + 15, cy + 15], fill=(255, 255, 255, 255))


if __name__ == "__main__":
    panel()
    circle_icon("icon-download.png", (140, 230, 70), (52, 168, 24), arrow("down"))
    circle_icon("icon-update.png", (255, 196, 64), (232, 126, 16), arrow("up"))
    circle_icon("icon-installed.png", (84, 196, 158), (30, 128, 98), gear)
    circle_icon("icon-blocked.png", (150, 154, 162), (96, 100, 108), cross)
    circle_icon("icon-loading.png", (150, 154, 162), (96, 100, 108), dots)
