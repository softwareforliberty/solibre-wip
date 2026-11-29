"""Read and write the PNG files of the display's references.

Only 8-bit RGB, not interlaced, is read, with every filter, and none is used
on write. ``decode_rgba`` also reads 8-bit RGBA, for the icons.
"""

from __future__ import annotations

import struct
import zlib

from tools.imagecmp.ppm import Image

_SIGNATURE = b"\x89PNG\r\n\x1a\n"
_BYTES_PER_PIXEL = 3
_LENGTH = 4  # the length field of a chunk
_CHUNK_HEAD = 8  # length and type
_CRC = 4
_BYTE_MASK = 0xFF
_IHDR_SIZE = 13
_DEPTH = 8
_COLOUR_RGB = 2
_COLOUR_RGBA = 6
_BYTES_RGBA = 4
_FILTER_NONE = 0
_FILTER_SUB = 1
_FILTER_UP = 2
_FILTER_AVERAGE = 3
_FILTER_PAETH = 4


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
    header = struct.pack(
        ">IIBBBBB", image.width, image.height, _DEPTH, _COLOUR_RGB, 0, 0, 0
    )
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
        (length,) = struct.unpack(">I", data[at : at + _LENGTH])
        end = at + _CHUNK_HEAD + length
        if end + _CRC > len(data):
            raise ValueError("truncated PNG")
        kind, body = data[at + _LENGTH : at + _CHUNK_HEAD], data[at + _CHUNK_HEAD : end]
        if struct.unpack(">I", data[end : end + _CRC]) != (zlib.crc32(kind + body),):
            raise ValueError(f"bad checksum in {kind.decode('latin-1')} chunk")
        if kind == b"IEND":
            return chunks
        chunks.append((kind, body))
        at = end + _CRC


def _paeth(left: int, above: int, corner: int) -> int:
    estimate = left + above - corner
    return min((left, above, corner), key=lambda neighbour: abs(estimate - neighbour))


def _unfilter(
    kind: int, row: bytearray, above: bytes, step: int = _BYTES_PER_PIXEL
) -> None:
    """Undo filter ``kind`` on ``row`` in place, given the row above."""
    for i in range(len(row)):
        left = row[i - step] if i >= step else 0
        corner = above[i - step] if i >= step else 0
        if kind == _FILTER_SUB:
            predictor = left
        elif kind == _FILTER_UP:
            predictor = above[i]
        elif kind == _FILTER_AVERAGE:
            predictor = (left + above[i]) // 2
        else:
            predictor = _paeth(left, above[i], corner)
        row[i] = (row[i] + predictor) & _BYTE_MASK


def _size(
    chunks: list[tuple[bytes, bytes]], colours: tuple[int, ...] = (_COLOUR_RGB,)
) -> tuple[int, int, int]:
    """Return the width, height and colour type of a PNG, from its IHDR chunk."""
    if not chunks or chunks[0][0] != b"IHDR" or len(chunks[0][1]) != _IHDR_SIZE:
        raise ValueError("a PNG starts with its IHDR chunk")
    width, height, depth, colour, _, _, interlace = struct.unpack(
        ">IIBBBBB", chunks[0][1]
    )
    if depth != _DEPTH or colour not in colours:
        raise ValueError("only 8-bit RGB PNGs are read")
    if interlace:
        raise ValueError("interlaced PNGs are not read")
    return width, height, colour


def _rows(raw: bytes, width: int, height: int, step: int = _BYTES_PER_PIXEL) -> bytes:
    """Return the pixels of filtered rows, each led by its filter byte."""
    stride = width * step
    if len(raw) != height * (stride + 1):
        raise ValueError("the pixel data is not one filtered row per row")
    rows: list[bytes] = []
    above = bytes(stride)
    for y in range(height):
        kind = raw[y * (stride + 1)]
        row = bytearray(raw[y * (stride + 1) + 1 : (y + 1) * (stride + 1)])
        if kind > _FILTER_PAETH:
            raise ValueError(f"unknown PNG filter {kind}")
        if kind != _FILTER_NONE:
            _unfilter(kind, row, above, step)
        above = bytes(row)
        rows.append(above)
    return b"".join(rows)


def decode(data: bytes) -> Image:
    """Return the image in PNG ``data``.

    Raises:
        ValueError: The file is damaged, or is not a non-interlaced 8-bit RGB
            PNG.
    """
    chunks = _chunks(data)
    width, height, _ = _size(chunks)
    raw = zlib.decompress(b"".join(body for kind, body in chunks if kind == b"IDAT"))
    return Image(width, height, _rows(raw, width, height))


def decode_rgba(data: bytes) -> tuple[int, int, bytes]:
    """Return the width, height and RGBA pixels of 8-bit PNG ``data``.

    An RGB image (colour type 2, which ``rsvg-convert`` writes for a fully
    opaque one) gets alpha 255; an RGBA image (colour type 6) is taken as it
    is, with straight alpha.

    Raises:
        ValueError: The file is damaged, is interlaced, or is any other kind
            of PNG.
    """
    chunks = _chunks(data)
    width, height, colour = _size(chunks, (_COLOUR_RGB, _COLOUR_RGBA))
    try:
        raw = zlib.decompress(
            b"".join(body for kind, body in chunks if kind == b"IDAT")
        )
    except zlib.error as error:
        raise ValueError("the pixel data is damaged") from error
    step = _BYTES_RGBA if colour == _COLOUR_RGBA else _BYTES_PER_PIXEL
    pixels = _rows(raw, width, height, step)
    if colour == _COLOUR_RGBA:
        return width, height, pixels
    out = bytearray()
    for at in range(0, len(pixels), _BYTES_PER_PIXEL):
        out += pixels[at : at + _BYTES_PER_PIXEL] + b"\xff"
    return width, height, bytes(out)
