"""KaiCanvas' icon: a stroke that leaves a pen's tip, in the app's green on a dark
background. Writes icon.jpg (256 x 256) and data/about_icon.png (252 x 252, round corners).

    python tools/make_icon.py

Needs Pillow. The family's icons come from switch2homebrew-submit/tools/make_app_icons.py;
this one is a stand-in until KaiCanvas is in it. icon.jpg carries Mizuiro's seal (brand.py of
switch2homebrew-submit, only read) at the corner, as the other Kai apps'; About's picture doesn't.
"""
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent / "switch2homebrew-submit" / "tools"))

import brand  # noqa: E402

WORK = 1024
LIGHT, DEEP = (0x8C, 0xF0, 0xB0), (0x2E, 0xA8, 0x68)
SEAL_H, SEAL_OPACITY = 46, 0.42  # As KaiPhotos'.


def background() -> Image.Image:
    img = Image.new("RGB", (WORK, WORK))
    draw = ImageDraw.Draw(img)
    for y in range(WORK):
        t = y / WORK
        draw.line([(0, y), (WORK, y)], fill=(int(22 - 8 * t), int(36 - 16 * t), int(30 - 12 * t)))
    return img


def wave_point(t: float) -> tuple[float, float, float]:
    """A signature-like curve from the left to the pen's tip: x, y and radius."""
    x = 190 + 400 * t + 60 * math.sin(t * 2 * math.pi * 2.0)
    y = 700 - 250 * t + 95 * math.cos(t * 2 * math.pi * 2.0 + 0.4)
    return x, y, 20 + 16 * math.sin(t * math.pi)


def symbol_mask() -> Image.Image:
    mask = Image.new("L", (WORK, WORK))
    draw = ImageDraw.Draw(mask)
    for i in range(1500):
        x, y, r = wave_point(i / 1499)
        draw.ellipse([x - r, y - r, x + r, y + r], fill=255)
    tip = wave_point(1.0)
    ux, uy = math.cos(-math.pi / 4), math.sin(-math.pi / 4)
    px, py = -uy, ux

    def at(along: float, across: float) -> tuple[float, float]:
        return tip[0] + ux * along + px * across, tip[1] + uy * along + py * across

    draw.polygon([at(-14, 0), at(96, -62), at(96, 62)], fill=255)
    draw.polygon([at(116, -64), at(116, 64), at(330, 64), at(330, -64)], fill=255)
    draw.polygon([at(352, -64), at(352, 64), at(400, 64), at(400, -64)], fill=255)
    return mask


def gradient() -> Image.Image:
    img = Image.new("RGB", (WORK, WORK))
    draw = ImageDraw.Draw(img)
    for y in range(WORK):
        t = min(max((y - 150) / 700, 0), 1)
        draw.line([(0, y), (WORK, y)], fill=tuple(round(a + (b - a) * t) for a, b in zip(LIGHT, DEEP)))
    return img


def main() -> None:
    mask = symbol_mask()
    img = background()
    glow = mask.filter(ImageFilter.GaussianBlur(60)).point(lambda v: v * 2 // 5)
    img.paste(Image.new("RGB", img.size, DEEP), mask=glow)
    img.paste(gradient(), mask=mask)
    sealed = img.resize((256, 256), Image.LANCZOS).convert("RGBA")
    mark = brand.faded(brand.seal(SEAL_H), SEAL_OPACITY)
    sealed.alpha_composite(mark, (256 - mark.width - 10, 256 - mark.height - 10))
    sealed.convert("RGB").save(ROOT / "icon.jpg", quality=95)
    about = img.resize((252, 252), Image.LANCZOS).convert("RGBA")
    corners = Image.new("L", (1008, 1008))
    ImageDraw.Draw(corners).rounded_rectangle([0, 0, 1007, 1007], 200, fill=255)
    about.putalpha(corners.resize((252, 252), Image.LANCZOS))
    about.save(ROOT / "data" / "about_icon.png")


if __name__ == "__main__":
    main()
