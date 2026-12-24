#!/usr/bin/env python3
"""Makes assets/images/pen.png and pen_shadow.png from a CC0 photograph.

The pen (a clear one with blue gel ink, 14.2 cm long on the ruler of the
picture) lies flat with its clear cap on. It is cut out of the grey table
without the cap: the metal cone is seen through it. What is clear plastic
becomes translucent, so the table or the paper shows through.

Usage: tools/make_pen.py [--cache DIR]
Needs Pillow; downloads the photograph into the cache the first time.
"""
import argparse
import hashlib
import urllib.request
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
PHOTO = ('https://upload.wikimedia.org/wikipedia/commons/b/b6/'
         'SH72_soldering_iron_with_pen_and_ruler_for_scale.jpg')
SHA256 = '7f35f0cc5c4078c49e21d15d9ba23e9fbc8236281bdbca8df769f13b64dd69b0'

# In pixels of the photograph.
CONE = [(404, 325), (413, 320), (442, 314), (449, 309), (567, 285), (642, 281),
        (668, 281), (668, 377), (642, 377), (567, 374), (449, 346), (442, 338), (413, 331)]
BARREL = [(640, 279), (660, 275), (1942, 277), (1952, 271), (1974, 273), (1981, 280),
          (2064, 281), (2080, 290), (2089, 308), (2092, 330), (2088, 353), (2078, 369),
          (2064, 377), (1976, 379), (1952, 383), (1942, 381), (660, 384), (640, 381)]
# The tube of ink, seen slightly askew.
INK = [(690, 302), (950, 303), (1150, 316), (1588, 318), (1588, 361), (1150, 353), (690, 350)]
PLUG = (1976, 281, 2094, 379)  # the blue end
JOINT = 706                   # before it, the threads the cap was on
CAP_CLIP = 872                # before it, the cap's clip shows through
WIDTH = 660                   # of the picture made
PAD = 7


def fetch(cache):
    target = cache / 'pen_photo.jpg'
    if not target.exists():
        cache.mkdir(parents=True, exist_ok=True)
        print('downloading', PHOTO)
        request = urllib.request.Request(PHOTO, headers={
            'User-Agent': 'dum-spiro-spero/0.1 (https://github.com/ElenaFri/dum-spiro-spero)'})
        with urllib.request.urlopen(request, timeout=120) as answer:
            target.write_bytes(answer.read())
    if hashlib.sha256(target.read_bytes()).hexdigest() != SHA256:
        raise SystemExit('%s is not the photograph expected; delete it and run again' % target)
    return Image.open(target).convert('RGB')


def mask_of(size, *polygons):
    mask = Image.new('L', size, 0)
    for points in polygons:
        ImageDraw.Draw(mask).polygon(points, fill=255)
    return mask


def lum(p):
    return 0.3 * p[0] + 0.59 * p[1] + 0.11 * p[2]


def clamp(v):
    return max(0, min(255, round(v)))


def inside(x, y, box):
    return box[0] <= x < box[2] and box[1] <= y < box[3]


def cut_out(photo):
    """The pen, tip to the left, and its silhouette."""
    size = photo.size
    mask = mask_of(size, CONE, BARREL)
    cone = mask_of(size, CONE)
    ink = mask_of(size, INK)
    wall = mask.filter(ImageFilter.MinFilter(9))  # the outline minus its wall
    source, m, c, w = photo.load(), mask.load(), cone.load(), wall.load()
    k = ink.load()

    # The table's brightness behind each column, sampled just above the pen.
    table = {}
    for x in range(CAP_CLIP, 2110):
        column = sorted(lum(source[x, y]) for y in range(240, 262))
        table[x] = column[len(column) // 2]
    table = {x: sum(table[j] for j in range(max(CAP_CLIP, x - 15), min(2110, x + 16)))
             / (min(2110, x + 16) - max(CAP_CLIP, x - 15)) for x in table}

    out = Image.new('RGBA', size, (0, 0, 0, 0))
    o = out.load()
    for y in range(265, 392):
        for x in range(400, 2096):
            if not m[x, y]:
                continue
            clear = True
            if c[x, y] and x < 650:  # the metal cone: opaque, more contrast
                r, g, b = source[x, y]
                color, a = tuple(clamp((v - 128) * 1.18 + 128) for v in (r, g, b)), 1.0
                if x < 445:  # the ball, thin and pale: darkened to show
                    color = tuple(clamp(v * 0.62) for v in color)
                clear = False
            if clear:
                # The barrel is the same all along: where the cap's clip shows
                # through, take it from further on.
                at = x + 200 if JOINT <= x < CAP_CLIP else x
                r, g, b = source[at, y]
                if x < JOINT:
                    r = g = b = round(lum((r, g, b)))  # without the cap's blue
                behind = table[max(at, CAP_CLIP)]
                if k[at, y] and lum((r, g, b)) < 150:  # to the drawing's blue
                    color, a = (clamp(r * 0.45), clamp(g * 0.52), clamp(b * 0.75 + 45)), 1.0
                elif inside(x, y, PLUG) and b > r + 40:
                    color, a = (r, g, clamp(b * 1.05)), 1.0
                else:
                    d = lum((r, g, b)) - behind
                    color = tuple(clamp(base + 1.5 * d) for base in (214, 224, 236))
                    a = 0.24 + abs(d) / 85
                    if not w[x, y]:
                        a += 0.32  # the wall seen edge-on
                    a = min(a, 0.92)
            o[x, y] = (*color, round(a * 255))
    return out, mask


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--cache', type=Path, default=ROOT / 'build' / 'pen')
    parser.add_argument('--out', type=Path, default=ROOT / 'assets' / 'images')
    args = parser.parse_args()

    pen, mask = cut_out(fetch(args.cache))
    box = mask.getbbox()
    scale = (WIDTH - 2 * PAD) / (box[2] - box[0])
    size = (WIDTH, round((box[3] - box[1]) * scale) + 2 * PAD)
    pad = PAD / scale
    around = (box[0] - pad, box[1] - pad, box[2] + pad, box[3] + pad)

    def fitted(picture):
        # The application wants the tip to the right.
        return picture.resize(size, Image.LANCZOS, box=around).transpose(Image.FLIP_LEFT_RIGHT)

    small = fitted(pen.convert('RGBa')).convert('RGBA')
    small = small.filter(ImageFilter.UnsharpMask(radius=0.8, percent=60, threshold=2))
    small.save(args.out / 'pen.png', optimize=True)
    shadow = Image.new('RGBA', size, (20, 10, 2, 0))
    shadow.putalpha(fitted(mask).filter(ImageFilter.GaussianBlur(3.5)))
    shadow.save(args.out / 'pen_shadow.png', optimize=True)

    # What src/scene.c needs to know, read off the picture: the ball shows
    # where it is solid enough.
    alpha = small.getchannel('A')
    tip_x = max(x for x in range(WIDTH) if alpha.crop((x, 0, x + 1, size[1])).getextrema()[1] > 220)
    rows = [y for y in range(size[1]) if alpha.getpixel((tip_x - 1, y)) > 128]
    tip_y = (rows[0] + rows[-1] + 1) / 2
    length = tip_x - PAD
    print('size %dx%d, PEN_TIP_X %.1f, PEN_TIP_Y %.1f, PEN_LENGTH %.1f' % (*size, tip_x, tip_y, length))


if __name__ == '__main__':
    main()
