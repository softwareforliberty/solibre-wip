from __future__ import annotations

from pathlib import Path

import pytest

from tools.icongen import __main__ as cli
from tools.icongen import pam
from tools.icongen.tests.pngs import png_of
from tools.imagecmp import png

WIDTH = 3
HEIGHT = 2
RGBA = bytes((x * 41 + 5) % 256 for x in range(WIDTH * HEIGHT * 4))
RGB = bytes((x * 29 + 3) % 256 for x in range(WIDTH * HEIGHT * 3))
EXPECTED_HEADER = (
    b"P7\nWIDTH 3\nHEIGHT 2\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n"
)


def with_alpha(rgb: bytes) -> bytes:
    """Return the RGBA pixels of RGB ones, every alpha 255."""
    return b"".join(rgb[i : i + 3] + b"\xff" for i in range(0, len(rgb), 3))


def run(tmp_path: Path, data: bytes) -> tuple[int, Path]:
    """Run the command on a PNG of ``data``, and return its status and PAM path."""
    source = tmp_path / "icon.png"
    source.write_bytes(data)
    target = tmp_path / "icon.pam"
    return cli.main(["icongen", str(source), str(target)]), target


# Covers: desktop R43
def test_pam_is_a_header_and_the_straight_rgba_pixels() -> None:
    assert pam.encode(WIDTH, HEIGHT, RGBA) == EXPECTED_HEADER + RGBA


# Covers: desktop R43
def test_an_rgba_png_is_taken_as_it_is(tmp_path: Path) -> None:
    status, target = run(tmp_path, png_of(WIDTH, HEIGHT, RGBA, 6))

    assert status == 0
    assert target.read_bytes() == EXPECTED_HEADER + RGBA


# Covers: desktop R43
def test_an_rgb_png_gets_alpha_255(tmp_path: Path) -> None:
    status, target = run(tmp_path, png_of(WIDTH, HEIGHT, RGB, 2))

    assert status == 0
    assert target.read_bytes() == EXPECTED_HEADER + with_alpha(RGB)


# Covers: desktop R43
@pytest.mark.parametrize(
    "kind", [0, 1, 2, 3, 4], ids=["none", "sub", "up", "average", "paeth"]
)
def test_it_unfilters_four_byte_pixels(kind: int) -> None:
    data = png_of(WIDTH, HEIGHT, RGBA, 6, filters=(kind,))

    assert png.decode_rgba(data) == (WIDTH, HEIGHT, RGBA)


# Covers: desktop R43
@pytest.mark.parametrize(
    "kind", [0, 1, 2, 3, 4], ids=["none", "sub", "up", "average", "paeth"]
)
def test_it_unfilters_three_byte_pixels(kind: int) -> None:
    data = png_of(WIDTH, HEIGHT, RGB, 2, filters=(kind,))

    assert png.decode_rgba(data) == (WIDTH, HEIGHT, with_alpha(RGB))


# Covers: desktop R43
@pytest.mark.parametrize(
    "data",
    [
        pytest.param(png_of(WIDTH, HEIGHT, bytes(WIDTH * HEIGHT), 0), id="grey"),
        pytest.param(png_of(WIDTH, HEIGHT, RGBA, 6, idat=b"\x00damaged"), id="idat"),
        pytest.param(b"not a png", id="signature"),
    ],
)
def test_any_other_png_fails_with_one_line_and_exit_1(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], data: bytes
) -> None:
    status, target = run(tmp_path, data)

    assert status == 1
    assert (
        capsys.readouterr().err
        == f"icongen: {tmp_path / 'icon.png'}: unsupported PNG\n"
    )
    assert not target.exists()


# Covers: desktop R43
def test_a_missing_png_fails_with_one_line_and_exit_1(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    missing = tmp_path / "missing.png"

    assert cli.main(["icongen", str(missing), str(tmp_path / "x.pam")]) == 1
    assert capsys.readouterr().err == f"icongen: {missing}: No such file or directory\n"


# Covers: desktop R43
def test_the_wrong_number_of_arguments_prints_the_usage(
    capsys: pytest.CaptureFixture[str],
) -> None:
    assert cli.main(["icongen"]) == 2
    assert capsys.readouterr().err == "usage: python -m tools.icongen <png> <pam>\n"
