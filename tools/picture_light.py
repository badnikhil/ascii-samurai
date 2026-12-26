#!/usr/bin/env python3
"""How dark and how bright a picture is: python3 tools/picture_light.py a.ppm b.png ...

Grey 0 to 255 over the whole picture: where the darkest tenth ends, the middle, where the brightest
tenth and the brightest hundredth begin, and the share under 20. Then the brightest block of 16 px in
the middle of the picture, where she stands, and the brightest one elsewhere.

Then the colours, in OKLab (Ottosson, 2020), over what is not black: how strong they are (mean chroma times
100), the hue that most of the colour has (degrees: 30 red, 60 orange, 110 yellow, 140 green, 195 teal, 260
blue, 310 violet), the strongest one at least 50 degrees off it, that one's share, and how far apart
the two are. One even carpet has a share near 0. Needs Pillow and numpy.
"""
import sys

import numpy as np
from PIL import Image

BLACK = 20
BLOCK_PX = 16
HER_HALF_WIDTH, HER_HALF_HEIGHT = 0.05, 0.13  # of the picture's height, seen from 24 m

HUE_BINS, OTHER_HUE_DEG = 36, 50


def light_of(grey):
    dark, middle, bright, brightest = np.percentile(grey, (10, 50, 90, 99))
    return dark, middle, bright, brightest, 100 * np.mean(grey < BLACK)


def her_and_rest(grey):
    rows, cols = grey.shape[0] // BLOCK_PX, grey.shape[1] // BLOCK_PX
    whole = grey[: rows * BLOCK_PX, : cols * BLOCK_PX]
    blocks = whole.reshape(rows, BLOCK_PX, cols, BLOCK_PX).mean(axis=(1, 3))
    y, x = np.mgrid[0:rows, 0:cols]
    off_x = np.abs((x + 0.5) * BLOCK_PX - grey.shape[1] / 2)
    off_y = np.abs((y + 0.5) * BLOCK_PX - grey.shape[0] / 2)
    is_her = (off_x < HER_HALF_WIDTH * grey.shape[0]) & (off_y < HER_HALF_HEIGHT * grey.shape[0])
    return blocks[is_her].max(), blocks[~is_her].max()


def oklab(rgb):
    display = rgb / 255
    light = np.where(display <= 0.04045, display / 12.92, ((display + 0.055) / 1.055) ** 2.4)
    cones = np.cbrt(light @ np.array(((0.4122, 0.2119, 0.0883), (0.5363, 0.6807, 0.2817), (0.0515, 0.1074, 0.6300))))
    return cones @ np.array(((0.2105, 1.9780, 0.0259), (0.7936, -2.4286, 0.7828), (-0.0041, 0.4506, -0.8087)))


def colours_of(rgb, grey):
    lab = oklab(rgb[grey >= BLACK])
    chroma = np.hypot(lab[:, 1], lab[:, 2])
    hue = np.degrees(np.arctan2(lab[:, 2], lab[:, 1])) % 360
    bins = np.bincount((hue * HUE_BINS / 360).astype(int) % HUE_BINS, chroma, HUE_BINS)
    near = bins + np.roll(bins, 1) + np.roll(bins, -1)  # 30 degrees count as one hue
    middle = (np.arange(HUE_BINS) + 0.5) * 360 / HUE_BINS
    first = int(near.argmax())
    apart = np.abs((middle - middle[first] + 180) % 360 - 180)
    second = int(np.where(apart >= OTHER_HUE_DEG, near, -1).argmax())
    share = 100 * near[second] / max(near.sum() / 3, 1e-9)
    return 100 * chroma.mean(), middle[first], middle[second], share, apart[second]


def main(paths):
    print(f"{'picture':28}{'dark 10%':>9}{'middle':>8}{'top 10%':>9}{'top 1%':>8}{'< 20':>7}{'she':>6}{'rest':>6}"
          f"{'colour':>8}{'hue':>5}{'other':>6}{'share':>7}{'apart':>6}")
    for path in paths:
        picture = Image.open(path).convert("RGB")
        grey = np.asarray(picture.convert("L"), dtype=float)
        dark, middle, bright, brightest, black = light_of(grey)
        her, rest = her_and_rest(grey)
        strong, hue, other, share, apart = colours_of(np.asarray(picture, dtype=float), grey)
        name = path.rsplit("/", 1)[-1].rsplit(".", 1)[0]
        print(f"{name:28}{dark:9.0f}{middle:8.0f}{bright:9.0f}{brightest:8.0f}{black:6.0f}%{her:6.0f}{rest:6.0f}"
              f"{strong:8.1f}{hue:5.0f}{other:6.0f}{share:6.0f}%{apart:6.0f}")


if __name__ == "__main__":
    main(sys.argv[1:])
