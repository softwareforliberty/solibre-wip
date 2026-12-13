"""Build the 8-bit PNG files the icon tests read, in colour type 2 or 6."""

from __future__ import annotations

import struct
import zlib

_SIGNATURE = b"\x89PNG\r\n\x1a\n"
_COLOUR_BYTES = {2: 3, 6: 4}
_SUB = 1
_UP = 2
_AVERAGE = 3
_PAETH = 4


def chunk(kind: bytes, data: bytes) -> bytes:
    """Return one PNG chunk with its length and CRC."""
    body = kind + data
    return len(data).to_bytes(4, "big") + body + zlib.crc32(body).to_bytes(4, "big")


def _paeth(left: int, above: int, corner: int) -> int:
    estimate = left + above - corner
    return min((left, above, corner), key=lambda near: abs(estimate - near))


def _filtered(kind: int, row: bytes, above: bytes, step: int) -> bytes:
    out = bytearray([kind])
    for i, value in enumerate(row):
        left = row[i - step] if i >= step else 0
        corner = above[i - step] if i >= step else 0
        predictor = {
            0: 0,
            _SUB: left,
            _UP: above[i],
            _AVERAGE: (left + above[i]) // 2,
            _PAETH: _paeth(left, above[i], corner),
        }[kind]
        out.append((value - predictor) & 255)
    return bytes(out)


def png_of(
    width: int,
    height: int,
    pixels: bytes,
    colour_type: int,
    *,
    filters: tuple[int, ...] = (0,),
    idat: bytes | None = None,
) -> bytes:
    """Return the PNG of ``pixels``, row y filtered by ``filters[y % len]``.

    ``idat`` replaces the compressed pixel data, to make a damaged file.
    """
    step = _COLOUR_BYTES.get(colour_type, 1)
    stride = width * step
    above = bytes(stride)
    raw = bytearray()
    for y in range(height):
        row = pixels[y * stride : (y + 1) * stride]
        raw += _filtered(filters[y % len(filters)], row, above, step)
        above = row
    header = struct.pack(">IIBBBBB", width, height, 8, colour_type, 0, 0, 0)
    return (
        _SIGNATURE
        + chunk(b"IHDR", header)
        + chunk(b"IDAT", zlib.compress(bytes(raw)) if idat is None else idat)
        + chunk(b"IEND", b"")
    )
