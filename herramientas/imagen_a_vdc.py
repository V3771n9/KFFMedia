#!/usr/bin/env python3
"""Convert PNG/JPEG etc. into the KFFMedia POC5 KVD1 bitmap format.
Requires Pillow: python -m pip install pillow
The source image is never changed. 16 KB VDC compatible, monochrome.
"""
import argparse
from pathlib import Path
from PIL import Image, ImageOps


def convert(src, dst, fg=15, bg=0, dither=True):
    with Image.open(src) as source:
        image = ImageOps.exif_transpose(source).convert('RGBA')
        opaque = Image.new('RGBA', image.size, (0, 0, 0, 255))
        opaque.alpha_composite(image)
        image = opaque.convert('L')
        # Fit on a 4:3 display; 640x200 VDC pixels are not square on a CRT.
        image = ImageOps.pad(image, (640, 480), method=Image.Resampling.LANCZOS, color=0)
        image = image.resize((640, 200), Image.Resampling.LANCZOS)
        mono = image.convert('1', dither=Image.Dither.FLOYDSTEINBERG if dither else Image.Dither.NONE)
        raw = mono.tobytes()
    if len(raw) != 16000:
        raise ValueError(f'Unexpected bitmap length: {len(raw)}')
    dst = Path(dst)
    if Path(src).resolve() == dst.resolve():
        raise ValueError('Input and output must be different files')
    dst.write_bytes(b'KVD1' + bytes([(fg << 4) | bg]) + raw)
    print(f'{dst}: {dst.stat().st_size} bytes (KVD1 640x200)')


def color(s):
    n = int(s, 0)
    if not 0 <= n <= 15:
        raise argparse.ArgumentTypeError('color must be between 0 and 15')
    return n


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('input', type=Path)
    p.add_argument('output', type=Path, nargs='?')
    p.add_argument('--fg', type=color, default=15, help='VDC foreground (0-15)')
    p.add_argument('--bg', type=color, default=0, help='VDC background (0-15)')
    p.add_argument('--no-dither', action='store_true')
    a = p.parse_args()
    convert(a.input, a.output or a.input.with_suffix('.vdc'), a.fg, a.bg, not a.no_dither)
