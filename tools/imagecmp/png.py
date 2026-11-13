"""Read and write the PNG files of the display's references.

Only 8-bit RGB, not interlaced, is read, with every filter, and none is used
on write.
"""

from __future__ import annotations

import struct
import zlib

from tools.imagecmp.ppm import Image

_SIGNATURE = b"\x89PNG\r\n\x1a\n"
_BYTES_PER_PIXEL = 3
_CHUNK_HEAD = 8  # length and type
_CRC = 4


def _chunk(kind: bytes, data: bytes) -> bytes:
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))


def encode(image: Image) -> bytes:
    """Return the PNG file of an image."""
    stride = image.width * _BYTES_PER_PIXEL
    rows = b"".join(
        b"\x00" + image.pixels[y * stride : (y + 1) * stride]
        for y in range(image.height)
    )
    header = struct.pack(">IIBBBBB", image.width, image.height, 8, 2, 0, 0, 0)
    return (
        _SIGNATURE
        + _chunk(b"IHDR", header)
        + _chunk(b"IDAT", zlib.compress(rows))
        + _chunk(b"IEND", b"")
    )


def _chunks(data: bytes) -> list[tuple[bytes, bytes]]:
    """Split a file into its checked chunks."""
    if data[: len(_SIGNATURE)] != _SIGNATURE:
        raise ValueError("not a PNG: bad signature")
    chunks: list[tuple[bytes, bytes]] = []
    at = len(_SIGNATURE)
    while True:
        if at + _CHUNK_HEAD > len(data):
            raise ValueError("truncated PNG")
        (length,) = struct.unpack(">I", data[at : at + 4])
        end = at + _CHUNK_HEAD + length
        if end + _CRC > len(data):
            raise ValueError("truncated PNG")
        kind, body = data[at + 4 : at + _CHUNK_HEAD], data[at + _CHUNK_HEAD : end]
        if struct.unpack(">I", data[end : end + _CRC]) != (zlib.crc32(kind + body),):
            raise ValueError(f"bad checksum in {kind.decode('latin-1')} chunk")
        if kind == b"IEND":
            return chunks
        chunks.append((kind, body))
        at = end + _CRC


def _paeth(left: int, above: int, corner: int) -> int:
    estimate = left + above - corner
    nearest = min(
        (abs(estimate - left), 0, left),
        (abs(estimate - above), 1, above),
        (abs(estimate - corner), 2, corner),
    )
    return nearest[2]


def _unfilter(kind: int, row: bytearray, above: bytes) -> None:
    """Undo filter ``kind`` on ``row`` in place, given the row above."""
    step = _BYTES_PER_PIXEL
    for i in range(len(row)):
        left = row[i - step] if i >= step else 0
        corner = above[i - step] if i >= step else 0
        if kind == 1:
            predictor = left
        elif kind == 2:
            predictor = above[i]
        elif kind == 3:
            predictor = (left + above[i]) // 2
        else:
            predictor = _paeth(left, above[i], corner)
        row[i] = (row[i] + predictor) & 255


def decode(data: bytes) -> Image:
    """Return the image in PNG ``data``.

    Raises:
        ValueError: The file is damaged, or is not a non-interlaced 8-bit RGB
            PNG.
    """
    chunks = _chunks(data)
    if not chunks or chunks[0][0] != b"IHDR":
        raise ValueError("a PNG starts with its IHDR chunk")
    width, height, depth, colour, _, _, interlace = struct.unpack(
        ">IIBBBBB", chunks[0][1]
    )
    if (depth, colour) != (8, 2):
        raise ValueError("only 8-bit RGB PNGs are read")
    if interlace:
        raise ValueError("interlaced PNGs are not read")
    raw = zlib.decompress(b"".join(body for kind, body in chunks if kind == b"IDAT"))
    stride = width * _BYTES_PER_PIXEL
    if len(raw) != height * (stride + 1):
        raise ValueError("the pixel data is not one filtered row per row")
    rows: list[bytes] = []
    above = bytes(stride)
    for y in range(height):
        kind = raw[y * (stride + 1)]
        row = bytearray(raw[y * (stride + 1) + 1 : (y + 1) * (stride + 1)])
        if kind > 4:
            raise ValueError(f"unknown PNG filter {kind}")
        if kind:
            _unfilter(kind, row, above)
        above = bytes(row)
        rows.append(above)
    return Image(width, height, b"".join(rows))
