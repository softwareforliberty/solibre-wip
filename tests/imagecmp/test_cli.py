import io
import os
import subprocess
import sys
from collections.abc import Callable, Iterator
from pathlib import Path

import pytest

from tools.imagecmp import __main__ as cli
from tools.imagecmp import png, ppm
from tools.imagecmp.ppm import Image

IMAGE = Image(20, 10, bytes(range(256)) * 2 + bytes(88))


def write_png(path: Path, image: Image) -> str:
    path.write_bytes(png.encode(image))
    return str(path)


@pytest.fixture
def one_pixel_off(tmp_path: Path) -> tuple[str, str]:
    """The screenshot, whose first pixel is white, and the reference, as PNG paths."""
    changed = bytearray(IMAGE.pixels)
    changed[:3] = b"\xff\xff\xff"
    shot = write_png(tmp_path / "a.png", Image(20, 10, bytes(changed)))
    return shot, write_png(tmp_path / "b.png", IMAGE)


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
def test_region_and_only_take_x_y_w_h(one_pixel_off: tuple[str, str]) -> None:
    shot, reference = one_pixel_off

    assert cli.main(["compare", shot, reference, "--region", "0,0,1,1"]) == 1
    assert cli.main(["compare", shot, reference, "--region", "2,0,1,1"]) == 0
    assert cli.main(["compare", shot, reference, "--only", "0,0,2,2"]) == 1
    assert (
        cli.main(["compare", shot, reference, "--only", "2,2,2,1", "--only", "2,0,2,2"])
        == 0
    )


# Covers: toolkit-demo R71
def test_ignore_takes_x_y_w_h(one_pixel_off: tuple[str, str]) -> None:
    shot, reference = one_pixel_off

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


def serve(
    monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str], *lines: str
) -> tuple[int, list[str], str]:
    """Run `serve` on request lines: its status, reply lines and standard error."""
    monkeypatch.setattr(sys, "stdin", io.StringIO("".join(f"{x}\n" for x in lines)))
    status = cli.main(["serve"])
    captured = capsys.readouterr()
    return status, captured.out.splitlines(), captured.err


# Covers: smoke-speed R5, smoke-speed R8
def test_serve_replies_with_the_status_of_each_request(
    one_pixel_off: tuple[str, str],
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
    tmp_path: Path,
) -> None:
    shot, reference = one_pixel_off
    out = tmp_path / "out.ppm"

    status, replies, _ = serve(
        monkeypatch,
        capsys,
        f"compare {reference} {reference}",
        f"compare {shot} {reference} --only 0,0,2,2",
        f"compare {shot} {reference} --only 2,2,2,2",
        f"decode {reference} {out}",
        "",
        "serve",
        "compare one",
        f"compare {shot} {reference} --other 1,2,3,4",
        f"compare {tmp_path}/missing.png {reference}",
    )

    assert status == 0
    assert replies == ["0", "1", "0", "0", "2", "2", "2", "2", "1"]
    assert ppm.parse(out.read_bytes()) == IMAGE


# Covers: smoke-speed R8
def test_serve_prints_no_share_line_and_sends_messages_to_standard_error(
    one_pixel_off: tuple[str, str],
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
    tmp_path: Path,
) -> None:
    shot, reference = one_pixel_off

    _, replies, err = serve(
        monkeypatch,
        capsys,
        f"compare {shot} {reference}",
        f"compare {tmp_path}/missing.png {reference}",
        "frobnicate",
    )

    assert replies == ["0", "1", "2"]
    assert f"{tmp_path}/missing.png: " in err
    assert err.count("usage: imagecmp") == 1


class Between:
    """Standard input of two requests that runs an action between them."""

    def __init__(self, request: str, action: Callable[[], None]) -> None:
        self.request = request
        self.action = action

    def __iter__(self) -> Iterator[str]:
        yield self.request
        self.action()
        yield self.request


# Covers: smoke-speed R5
@pytest.mark.parametrize("size_changed", [False, True])
def test_serve_reads_a_reference_again_when_its_size_or_time_changed(
    size_changed: bool,
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
    tmp_path: Path,
) -> None:
    shot = write_png(tmp_path / "a.png", Image(20, 10, bytes([100]) * 600))
    reference = tmp_path / "b.png"
    reference.write_bytes(png.encode(Image(20, 10, bytes([100]) * 600)))
    first = reference.stat()
    other = Image(20, 10, bytes([200]) * 600)
    if size_changed:  # Another size of file, at the time of the first.
        other = Image(20, 10, bytes(range(256)) * 2 + bytes(88))
    else:  # The same size of file, at a later time.
        assert len(png.encode(other)) == first.st_size

    def rewrite() -> None:
        reference.write_bytes(png.encode(other))
        time = first.st_mtime_ns if size_changed else first.st_mtime_ns + 5_000_000_000
        os.utime(reference, ns=(time, time))

    request = f"compare {shot} {reference}\n"
    monkeypatch.setattr(sys, "stdin", Between(request, rewrite))
    assert cli.main(["serve"]) == 0
    assert capsys.readouterr().out.splitlines() == ["0", "1"]


# Covers: smoke-speed R5
def test_serve_never_keeps_a_ppm(
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
    tmp_path: Path,
) -> None:
    reference = write_png(tmp_path / "b.png", IMAGE)
    dump = tmp_path / "dump.ppm"
    dump.write_bytes(ppm.serialize(IMAGE))
    stat = dump.stat()
    request = f"compare {dump} {reference}\n"

    def rewrite() -> None:
        dump.write_bytes(ppm.serialize(Image(20, 10, bytes([200]) * 600)))
        os.utime(dump, ns=(stat.st_atime_ns, stat.st_mtime_ns))

    monkeypatch.setattr(sys, "stdin", Between(request, rewrite))
    assert cli.main(["serve"]) == 0
    assert capsys.readouterr().out.splitlines() == ["0", "1"]


# Covers: smoke-speed R8
def test_serve_with_arguments_prints_the_usage_and_exits_two(
    capsys: pytest.CaptureFixture[str],
) -> None:
    assert cli.main(["serve", "x"]) == 2
    captured = capsys.readouterr()
    assert captured.out == ""
    assert "imagecmp serve" in captured.err


# Covers: smoke-speed R8
def test_serve_exits_zero_at_the_end_of_its_input(
    monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    assert serve(monkeypatch, capsys) == (0, [], "")


# Covers: smoke-speed R8
def test_a_served_reply_is_flushed_before_the_next_request_is_read(
    one_pixel_off: tuple[str, str],
) -> None:
    shot, reference = one_pixel_off
    root = Path(__file__).resolve().parents[2]
    with subprocess.Popen(
        [sys.executable, "-m", "tools.imagecmp", "serve"],
        cwd=root,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        text=True,
    ) as process:
        assert process.stdin is not None
        assert process.stdout is not None
        process.stdin.write(f"compare {shot} {reference}\n")
        process.stdin.flush()
        assert process.stdout.readline() == "0\n"
        process.stdin.close()
        assert process.wait(timeout=10) == 0
