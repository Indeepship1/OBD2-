"""Convert every out/*.ppm (P6) to PNG using only the standard library."""
import pathlib
import struct
import sys
import zlib


def ppm_to_png(src: pathlib.Path) -> pathlib.Path:
    data = src.read_bytes()
    parts = data.split(maxsplit=4)
    assert parts[0] == b"P6"
    w, h = int(parts[1]), int(parts[2])
    pixels = parts[4][: w * h * 3]
    raw = b"".join(b"\x00" + pixels[y * w * 3:(y + 1) * w * 3] for y in range(h))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(raw, 9))
           + chunk(b"IEND", b""))
    dst = src.with_suffix(".png")
    dst.write_bytes(png)
    src.unlink()
    return dst


if __name__ == "__main__":
    for p in sorted(pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "out").glob("*.ppm")):
        print("png", ppm_to_png(p))
