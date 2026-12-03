"""The store's vendor folders: what is missing, filling, pruning, discarding."""

# Covers: shared-store R11, R12, R13, R36, R48
from __future__ import annotations

import subprocess
import sys
import threading
import time
from pathlib import Path

import pytest

from tools.store import entries, main, vendor

ROOT = Path(__file__).resolve().parents[2]
KERNEL = "org.kernel.linux@6.1.2-0123456789ab"
MUSL = "org.musl@1.2.5-abcdef012345"


def make_folder(store: Path, name: str) -> Path:
    """Make a vendor folder holding one file."""
    folder = store / "vendor" / name
    folder.mkdir(parents=True)
    (folder / "file").write_text(name, encoding="utf-8")
    return folder


def run_store(store: Path, *args: str) -> int:
    return main(["--store", str(store), *args])


def test_missing_names_the_folders_the_store_lacks(tmp_path: Path) -> None:
    make_folder(tmp_path, KERNEL)

    assert vendor.missing(tmp_path, [KERNEL, MUSL]) == [MUSL]


def test_missing_names_nothing_when_every_folder_is_there(tmp_path: Path) -> None:
    make_folder(tmp_path, KERNEL)

    assert vendor.missing(tmp_path, [KERNEL]) == []


def test_missing_with_no_vendor_folder_at_all_names_every_one(tmp_path: Path) -> None:
    assert vendor.missing(tmp_path, [KERNEL, MUSL]) == [KERNEL, MUSL]


def test_a_folder_name_with_a_slash_is_refused(tmp_path: Path) -> None:
    assert run_store(tmp_path, "vendor", "missing", "a/b") == 2


def test_fill_runs_the_command_with_vendor_src_an_empty_folder(tmp_path: Path) -> None:
    script = 'test -z "$(ls -A "$VENDOR_SRC")" && echo got >"$VENDOR_SRC/file"'

    status = vendor.fill(tmp_path, KERNEL, ["sh", "-c", script])

    assert status == 0
    assert (tmp_path / "vendor" / KERNEL / "file").read_text(
        encoding="utf-8"
    ) == "got\n"


def test_a_fill_leaves_no_stage(tmp_path: Path) -> None:
    vendor.fill(tmp_path, KERNEL, ["sh", "-c", 'echo x >"$VENDOR_SRC/f"'])

    assert list((tmp_path / "stage").iterdir()) == []


def test_a_present_folder_runs_nothing_and_succeeds(tmp_path: Path) -> None:
    folder = make_folder(tmp_path, KERNEL)
    marker = tmp_path / "ran"

    status = vendor.fill(tmp_path, KERNEL, ["touch", str(marker)])

    assert status == 0
    assert not marker.exists()
    assert (folder / "file").read_text(encoding="utf-8") == KERNEL


def test_a_failing_command_publishes_nothing_and_passes_its_status(
    tmp_path: Path,
) -> None:
    script = 'echo partial >"$VENDOR_SRC/f"; exit 7'

    status = vendor.fill(tmp_path, KERNEL, ["sh", "-c", script])

    assert status == 7
    assert not (tmp_path / "vendor" / KERNEL).exists()
    assert list((tmp_path / "stage").iterdir()) == []


def test_a_killed_command_publishes_nothing(tmp_path: Path) -> None:
    script = 'echo partial >"$VENDOR_SRC/f"; kill -9 $$'

    status = vendor.fill(tmp_path, KERNEL, ["sh", "-c", script])

    assert status != 0
    assert not (tmp_path / "vendor" / KERNEL).exists()
    assert list((tmp_path / "stage").iterdir()) == []


def test_a_command_that_does_not_exist_fails_with_127(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    assert run_store(tmp_path, "vendor", "fill", KERNEL, "--", "no-such-here") == 127
    assert capsys.readouterr().err == "store: cannot run no-such-here\n"


def test_the_next_fill_after_a_failed_one_starts_from_empty(tmp_path: Path) -> None:
    vendor.fill(tmp_path, KERNEL, ["sh", "-c", 'echo old >"$VENDOR_SRC/old"; exit 1'])

    status = vendor.fill(tmp_path, KERNEL, ["sh", "-c", 'echo new >"$VENDOR_SRC/new"'])

    assert status == 0
    assert sorted(p.name for p in (tmp_path / "vendor" / KERNEL).iterdir()) == ["new"]


@pytest.mark.subprocess
def test_two_fills_of_one_folder_at_once_run_the_command_once_and_both_succeed(
    tmp_path: Path,
) -> None:
    log = tmp_path / "log"
    script = f'echo run >>{log}; sleep 0.4; echo x >"$VENDOR_SRC/f"'
    command = [sys.executable, "-m", "tools.store", "--store", str(tmp_path / "s")]
    command += ["vendor", "fill", KERNEL, "--", "sh", "-c", script]

    first = subprocess.Popen(command, cwd=ROOT)  # noqa: S603 - fixed arguments
    time.sleep(0.1)
    second = subprocess.Popen(command, cwd=ROOT)  # noqa: S603 - fixed arguments

    assert (first.wait(), second.wait()) == (0, 0)
    assert log.read_text(encoding="utf-8").split() == ["run"]
    assert (tmp_path / "s" / "vendor" / KERNEL / "f").is_file()


def test_prune_removes_only_what_is_not_kept_and_prints_each_folder(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    make_folder(tmp_path, KERNEL)
    make_folder(tmp_path, MUSL)

    status = run_store(tmp_path, "vendor", "prune", "--keep", KERNEL)

    assert status == 0
    assert capsys.readouterr().out == f"vendor {MUSL}\n"
    assert (tmp_path / "vendor" / KERNEL / "file").is_file()
    assert not (tmp_path / "vendor" / MUSL).exists()


def test_prune_with_no_keep_removes_every_folder(tmp_path: Path) -> None:
    make_folder(tmp_path, KERNEL)

    assert run_store(tmp_path, "vendor", "prune") == 0

    assert list((tmp_path / "vendor").iterdir()) == []


def test_prune_dry_run_prints_and_removes_nothing(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    make_folder(tmp_path, MUSL)

    status = run_store(tmp_path, "vendor", "prune", "--dry-run", "--keep", KERNEL)

    assert status == 0
    assert capsys.readouterr().out == f"vendor {MUSL}\n"
    assert (tmp_path / "vendor" / MUSL / "file").is_file()


def test_prune_goes_through_discard_and_leaves_no_trash(tmp_path: Path) -> None:
    make_folder(tmp_path, MUSL)

    vendor.prune(tmp_path, keep=[], dry_run=False)

    assert list((tmp_path / "trash").iterdir()) == []


def test_prune_waits_for_a_fill_holding_the_folders_lock(tmp_path: Path) -> None:
    make_folder(tmp_path, MUSL)
    removed = threading.Event()

    def prune() -> None:
        vendor.prune(tmp_path, keep=[], dry_run=False)
        removed.set()

    with entries.locked(tmp_path, f"vendor-{MUSL}"):
        worker = threading.Thread(target=prune)
        worker.start()
        assert not removed.wait(0.3)
        assert (tmp_path / "vendor" / MUSL).exists()

    worker.join(timeout=10)
    assert removed.is_set()
    assert not (tmp_path / "vendor" / MUSL).exists()


def test_discard_removes_a_folder_whole(tmp_path: Path) -> None:
    folder = tmp_path / "x" / "entry"
    (folder / "deep").mkdir(parents=True)
    (folder / "deep" / "f").write_text("1", encoding="utf-8")

    assert entries.discard(tmp_path, folder) is True

    assert not folder.exists()
    assert list((tmp_path / "trash").iterdir()) == []


def test_discard_of_a_folder_already_gone_says_so(tmp_path: Path) -> None:
    assert entries.discard(tmp_path, tmp_path / "gone") is False


@pytest.mark.subprocess
def test_two_discards_at_once_each_delete_only_their_own_trash_folder(
    tmp_path: Path,
) -> None:
    for name in ("a", "b"):
        (tmp_path / name / "x").mkdir(parents=True)
        (tmp_path / name / "x" / "f").write_text(name, encoding="utf-8")
    code = (
        "import sys, time\n"
        "from pathlib import Path\n"
        "from tools.store import entries\n"
        "store, name = Path(sys.argv[1]), sys.argv[2]\n"
        "real = entries.shutil.rmtree\n"
        "def slow(path, *args, **kwargs):\n"
        "    time.sleep(0.6)\n"
        "    real(path, *args, **kwargs)\n"
        "entries.shutil.rmtree = slow\n"
        "entries.discard(store, store / name)\n"
    )
    children = [
        subprocess.Popen(  # noqa: S603 - fixed arguments
            [sys.executable, "-c", code, str(tmp_path), name], cwd=ROOT
        )
        for name in ("a", "b")
    ]

    assert [child.wait(timeout=20) for child in children] == [0, 0]
    assert not (tmp_path / "a").exists()
    assert not (tmp_path / "b").exists()
    assert list((tmp_path / "trash").iterdir()) == []


@pytest.mark.parametrize(
    "args",
    [
        ["vendor"],
        ["vendor", "nothing"],
        ["vendor", "fill", KERNEL],
        ["vendor", "fill", KERNEL, "--"],
        ["vendor", "prune", "--keep"],
        ["vendor", "prune", "extra"],
    ],
)
def test_vendor_misuse_prints_the_message_and_returns_2(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], args: list[str]
) -> None:
    assert run_store(tmp_path, *args) == 2
    assert capsys.readouterr().err.startswith("store: ")


@pytest.mark.parametrize(
    "args",
    [
        ["init"],
        ["lock", "n", "--", "true"],
        ["vendor", "missing"],
        ["records", "key"],
    ],
)
def test_every_command_makes_the_top_folders_first(
    tmp_path: Path, args: list[str]
) -> None:
    store = tmp_path / "store"

    status = run_store(store, *args)

    assert status == 0
    assert (store / "vendor").is_dir()
    assert (store / "tidy-cache").is_dir()


def test_a_command_leaves_folders_that_are_there_as_they_are(tmp_path: Path) -> None:
    make_folder(tmp_path, KERNEL)
    (tmp_path / "tidy-cache").mkdir()
    (tmp_path / "tidy-cache" / "record").write_text("r", encoding="utf-8")

    assert run_store(tmp_path, "init") == 0

    assert (tmp_path / "vendor" / KERNEL / "file").is_file()
    assert (tmp_path / "tidy-cache" / "record").is_file()
