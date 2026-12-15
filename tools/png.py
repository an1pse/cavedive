"""Minimal PNG writer using only the standard library."""
import struct
import zlib


def _chunk(tag, data):
    body = tag + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))


def write_png(path, width, height, rgba_bytes):
    """Write width*height*4 bytes of 8-bit RGBA, top row first, as a PNG."""
    stride = width * 4
    if len(rgba_bytes) != stride * height:
        raise ValueError("rgba_bytes must be width * height * 4 bytes")
    raw = b"".join(b"\x00" + rgba_bytes[y * stride:(y + 1) * stride] for y in range(height))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(_chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)))
        f.write(_chunk(b"IDAT", zlib.compress(raw, 6)))
        f.write(_chunk(b"IEND", b""))
