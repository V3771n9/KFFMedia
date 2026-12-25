"""Build a normal PAL PSID preview containing bounded SID register frames.
The launcher only reads the frames. The optional SD player is byte-checked.
Run without dependencies on Windows, Linux or macOS.
"""
import argparse
import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MAX_FRAMES = (0x8000 - 0x4102) // 25


def player():
    # Assembled from sid_driver/player.s; embed it so the converter stays portable.
    return bytes.fromhex(
        "4c06404c1640a9028d3740a9418d3840"
        "a9008d4e4060ad4e40d018ad3740cd00"
        "41d011ad3840cd0141d009ee4e40a900"
        "8d18d460a218bd02419d00d4ca10f718"
        "ad374069198d374090e9ee3840600000"
    ).ljust(256,b'\0')


def make_psid(frames, title):
    if len(frames) % 25 or not 25 <= len(frames) <= MAX_FRAMES * 25:
        raise ValueError("expected 1 to %d whole frames" % MAX_FRAMES)
    hdr = bytearray(124)
    hdr[:4] = b'PSID'
    struct.pack_into('>7HI', hdr, 4, 2, 124, 0x4000, 0x4000, 0x4003, 1, 1, 0)
    name = title.encode('ascii', 'replace')[:31]
    hdr[22:22 + len(name)] = name
    struct.pack_into('>H', hdr, 118, 4)  # PAL, VBI
    return (hdr + player() + struct.pack('<H', 0x4102 + len(frames)) + frames
            + struct.pack('<I', zlib.crc32(frames)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('frames', nargs='?', type=Path, help='25 register bytes per frame at 50 Hz')
    parser.add_argument('output', nargs='?', type=Path)
    args = parser.parse_args()
    if not args.frames or not args.output:
        parser.error('supply an input frame file and an output SID')
    with args.output.open('xb') as out:
        out.write(make_psid(args.frames.read_bytes(), args.output.stem))

if __name__ == '__main__':
    main()
