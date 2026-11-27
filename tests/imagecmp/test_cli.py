from pathlib import Path

import pytest

from tools.imagecmp import __main__ as cli
from tools.imagecmp import png, ppm
from tools.imagecmp.ppm import Image

IMAGE = Image(20, 10, bytes(range(256)) * 2 + bytes(88))


def write_png(path: Path, image: Image) -> str:
    path.write_bytes(png.encode(image))
    return str(path)


# Covers: display-core R44
def test_compare_exits_zero_on_a_match_and_prints_the_share(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    shot = write_png(tmp_path / "a.png", IMAGE)
    reference = write_png(tmp_path / "b.png", IMAGE)

    assert cli.main(["compare", shot, reference]) == 0
    assert capsys.readouterr().out == "100.0% match\n"


# Covers: display-core R44
def test_compare_exits_one_on_a_mismatch_and_prints_the_share(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    shot = write_png(tmp_path / "a.png", Image(20, 10, bytes(600)))
    reference = write_png(tmp_path / "b.png", Image(20, 10, bytes([200]) * 600))

    assert cli.main(["compare", shot, reference]) == 1
    assert capsys.readouterr().out == "0.0% match\n"


# Covers: display-core R44
def test_compare_reads_a_ppm_screendump(tmp_path: Path) -> None:
    shot = tmp_path / "a.ppm"
    shot.write_bytes(ppm.serialize(IMAGE))
    reference = write_png(tmp_path / "b.png", IMAGE)

    assert cli.main(["compare", str(shot), reference]) == 0


# Covers: display-core R44
# jscpd:ignore-start (cases repeat their setup so each reads alone)
def test_region_and_only_take_x_y_w_h(tmp_path: Path) -> None:
    changed = bytearray(IMAGE.pixels)
    changed[:3] = b"\xff\xff\xff"
    shot = write_png(tmp_path / "a.png", Image(20, 10, bytes(changed)))
    reference = write_png(tmp_path / "b.png", IMAGE)

    assert cli.main(["compare", shot, reference, "--region", "0,0,1,1"]) == 1
    # jscpd:ignore-end
    assert cli.main(["compare", shot, reference, "--region", "2,0,1,1"]) == 0
    assert cli.main(["compare", shot, reference, "--only", "0,0,2,2"]) == 1
    assert (
        cli.main(["compare", shot, reference, "--only", "2,2,2,1", "--only", "2,0,2,2"])
        == 0
    )


# Covers: toolkit-demo R71
def test_ignore_takes_x_y_w_h(tmp_path: Path) -> None:
    changed = bytearray(IMAGE.pixels)
    changed[:3] = b"\xff\xff\xff"
    shot = write_png(tmp_path / "a.png", Image(20, 10, bytes(changed)))
    reference = write_png(tmp_path / "b.png", IMAGE)

    assert cli.main(["compare", shot, reference, "--only", "0,0,2,2"]) == 1
    assert cli.main(["compare", shot, reference, "--ignore", "0,0,1,1"]) == 0
    assert (
        cli.main(
            ["compare", shot, reference, "--only", "0,0,2,2", "--ignore", "0,0,1,1"]
        )
        == 0
    )
    assert cli.main(["compare", shot, reference, "--ignore", "2,2,1,1"]) == 1


# Covers: display-core R44
def test_decode_then_encode_round_trips(tmp_path: Path) -> None:
    source = write_png(tmp_path / "a.png", IMAGE)
    middle = tmp_path / "a.ppm"
    last = tmp_path / "b.png"

    assert cli.main(["decode", source, str(middle)]) == 0
    assert ppm.parse(middle.read_bytes()) == IMAGE
    assert cli.main(["encode", str(middle), str(last)]) == 0
    assert png.decode(last.read_bytes()) == IMAGE


# Covers: display-core R44
@pytest.mark.parametrize(
    "argv",
    [
        [],
        ["frobnicate"],
        ["compare", "one"],
        ["decode", "one"],
        ["encode", "one", "two", "three"],
        ["compare", "a", "b", "--region"],
        ["compare", "a", "b", "--region", "1,2,3"],
        ["compare", "a", "b", "--only", "x,2,3,4"],
        ["compare", "a", "b", "--other", "1,2,3,4"],
        ["compare", "a", "b", "--ignore"],
        ["compare", "a", "b", "--ignore", "1,2,3"],
    ],
)
def test_a_wrong_command_line_exits_two_with_the_usage(
    argv: list[str], capsys: pytest.CaptureFixture[str]
) -> None:
    assert cli.main(argv) == 2
    assert capsys.readouterr().err.startswith("usage: imagecmp")


# Covers: display-core R44
def test_a_missing_or_broken_file_exits_one_and_names_it(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    broken = tmp_path / "broken.png"
    broken.write_bytes(b"nope")
    good = write_png(tmp_path / "good.png", IMAGE)

    assert cli.main(["compare", str(broken), good]) == 1
    assert capsys.readouterr().err.startswith(f"{broken}: ")
    missing = str(tmp_path / "missing.png")
    assert cli.main(["compare", good, missing]) == 1
    assert capsys.readouterr().err.startswith(f"{missing}: ")
