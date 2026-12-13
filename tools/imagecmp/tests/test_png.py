import struct
import zlib

import pytest

from tools.imagecmp.png import decode, encode
from tools.imagecmp.ppm import Image


def chunk(kind: bytes, data: bytes) -> bytes:
    """Return one PNG chunk with its length and CRC."""
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))


def _paeth(left: int, above: int, corner: int) -> int:
    estimate = left + above - corner
    distances = [abs(estimate - value) for value in (left, above, corner)]
    return (left, above, corner)[distances.index(min(distances))]


def _filtered_row(kind: int, row: bytes, above: bytes) -> bytes:
    out = bytearray([kind])
    for i, value in enumerate(row):
        left = row[i - 3] if i >= 3 else 0
        up = above[i]
        corner = above[i - 3] if i >= 3 else 0
        predictors = (0, left, up, (left + up) // 2, _paeth(left, up, corner), 0)
        predictor = predictors[kind]
        out.append((value - predictor) & 255)
    return bytes(out)


def png_bytes(
    image: Image,
    filters: tuple[int, ...] = (0,),
    *,
    colour_type: int = 2,
    bit_depth: int = 8,
    interlace: int = 0,
) -> bytes:
    """Return the PNG of an image, row y filtered by ``filters[y % len]``."""
    stride = image.width * 3
    above = bytes(stride)
    raw = bytearray()
    for y in range(image.height):
        row = image.pixels[y * stride : (y + 1) * stride]
        raw += _filtered_row(filters[y % len(filters)], row, above)
        above = row
    header = struct.pack(
        ">IIBBBBB", image.width, image.height, bit_depth, colour_type, 0, 0, interlace
    )
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", header)
        + chunk(b"IDAT", zlib.compress(bytes(raw)))
        + chunk(b"IEND", b"")
    )


IMAGE = Image(5, 4, bytes((x * 37 + 11) % 256 for x in range(60)))


# Covers: display-core R44
def test_a_png_round_trips() -> None:
    assert decode(encode(IMAGE)) == IMAGE


# Covers: display-core R44
@pytest.mark.parametrize(
    "kind", [0, 1, 2, 3, 4], ids=["none", "sub", "up", "average", "paeth"]
)
def test_it_reads_every_filter(kind: int) -> None:
    assert decode(png_bytes(IMAGE, (kind,))) == IMAGE


# Covers: display-core R44
def test_it_reads_a_png_whose_rows_use_different_filters() -> None:
    assert decode(png_bytes(IMAGE, (4, 3, 2, 1))) == IMAGE


# Covers: display-core R44
def test_it_reads_a_png_with_its_data_in_several_chunks() -> None:
    data = png_bytes(IMAGE)
    head, rest = data[:33], data[33:]
    idat = rest[8:-12]
    split = len(idat) // 2
    rebuilt = (
        head
        + chunk(b"IDAT", idat[:split])
        + chunk(b"tEXt", b"Comment\0x")
        + chunk(b"IDAT", idat[split:])
        + chunk(b"IEND", b"")
    )

    assert decode(rebuilt) == IMAGE


@pytest.mark.parametrize(
    ("data", "message"),
    [
        (b"not a png", "signature"),
        (png_bytes(IMAGE, colour_type=6), "8-bit RGB"),
        (png_bytes(IMAGE, bit_depth=16), "8-bit RGB"),
        (png_bytes(IMAGE, interlace=1), "interlaced"),
        (png_bytes(IMAGE, (5,)), "filter"),
    ],
)
def test_it_rejects_what_it_does_not_read(data: bytes, message: str) -> None:
    with pytest.raises(ValueError, match=message):
        decode(data)


def test_it_rejects_a_chunk_with_a_wrong_checksum() -> None:
    data = bytearray(png_bytes(IMAGE))
    data[-1] ^= 1

    with pytest.raises(ValueError, match="checksum"):
        decode(bytes(data))


def test_it_rejects_a_file_cut_short() -> None:
    with pytest.raises(ValueError, match="truncated"):
        decode(png_bytes(IMAGE)[:-5])


def test_it_rejects_a_png_without_a_header_first() -> None:
    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IEND", b"")

    with pytest.raises(ValueError, match="IHDR"):
        decode(data)


def test_it_rejects_a_header_chunk_of_the_wrong_size() -> None:
    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", b"\x00" * 12) + chunk(b"IEND", b"")
    with pytest.raises(ValueError, match="IHDR"):
        decode(data)


def test_it_rejects_pixel_data_of_the_wrong_length() -> None:
    header = struct.pack(">IIBBBBB", 2, 2, 8, 2, 0, 0, 0)
    data = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", header)
        + chunk(b"IDAT", zlib.compress(bytes(5)))
        + chunk(b"IEND", b"")
    )

    with pytest.raises(ValueError, match="pixel data"):
        decode(data)
