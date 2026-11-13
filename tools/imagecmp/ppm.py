"""The 8-bit binary PPM (P6) format, which QEMU's screendump writes."""

from __future__ import annotations

from dataclasses import dataclass

_WHITESPACE = b" \t\r\n"


@dataclass(frozen=True)
class Image:
    """An image of RGB pixels, three bytes each, row by row from the top."""

    width: int
    height: int
    pixels: bytes


def _fields(data: bytes, count: int) -> tuple[list[bytes], int]:
    """Read ``count`` header fields, skipping comments, and the offset after."""
    fields: list[bytes] = []
    at = 0
    while len(fields) < count:
        while at < len(data) and data[at] in _WHITESPACE:
            at += 1
        if at < len(data) and data[at : at + 1] == b"#":
            at = data.find(b"\n", at)
            if at < 0:
                break
            continue
        start = at
        while at < len(data) and data[at] not in _WHITESPACE:
            at += 1
        if start == at:
            break
        fields.append(data[start:at])
    # Exactly one whitespace byte separates the header from the pixels.
    return fields, at + 1


def parse(data: bytes) -> Image:
    """Return the image in P6 ``data``.

    Raises:
        ValueError: The data is not an 8-bit P6 image.
    """
    fields, at = _fields(data, 4)
    if fields[:1] != [b"P6"]:
        raise ValueError("not a P6 image")
    if len(fields) < 4 or not all(f.isdigit() for f in fields[1:]):
        raise ValueError("bad P6 header")
    width, height, depth = (int(f) for f in fields[1:])
    if depth != 255:
        raise ValueError("only 255 is a P6 maximum value")
    if width == 0 or height == 0:
        raise ValueError("an image has a size")
    pixels = data[at:]
    if len(pixels) != width * height * 3:
        raise ValueError("the pixels are not width x height x 3 bytes")
    return Image(width, height, pixels)


def serialize(image: Image) -> bytes:
    """Return the P6 file of an image."""
    return f"P6\n{image.width} {image.height}\n255\n".encode("ascii") + image.pixels
