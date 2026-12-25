#!/usr/bin/env python3
"""How dark and how bright a picture is: python3 tools/picture_light.py a.ppm b.png ...

Grey 0 to 255 over the whole picture: where the darkest tenth ends, the middle, where the brightest
tenth and the brightest hundredth begin, and the share under 20. Then the brightest block of 16 px in
the middle of the picture, where she stands, and the brightest one elsewhere. Needs Pillow and numpy.
"""
import sys

import numpy as np
from PIL import Image

BLACK = 20
BLOCK_PX = 16
HER_HALF_WIDTH, HER_HALF_HEIGHT = 0.05, 0.13  # of the picture's height, seen from 24 m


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


def main(paths):
    print(f"{'picture':28}{'dark 10%':>9}{'middle':>8}{'top 10%':>9}{'top 1%':>8}{'< 20':>7}{'she':>6}{'rest':>6}")
    for path in paths:
        grey = np.asarray(Image.open(path).convert("L"), dtype=float)
        dark, middle, bright, brightest, black = light_of(grey)
        her, rest = her_and_rest(grey)
        name = path.rsplit("/", 1)[-1].rsplit(".", 1)[0]
        print(f"{name:28}{dark:9.0f}{middle:8.0f}{bright:9.0f}{brightest:8.0f}{black:6.0f}%{her:6.0f}{rest:6.0f}")


if __name__ == "__main__":
    main(sys.argv[1:])
