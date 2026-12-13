"""The store's build command: a native or target build, made once by its key."""

# Covers: shared-store R19, R20, R43, R44
from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

import pytest

from tools.store import entries, main

ROOT = Path(__file__).resolve().parents[3]

# A stand-in build: counts its runs, writes a file under the prefix of the
# stage and one in its build folder, and says what it was given.
SCRIPT = """
echo run >>"$BUILD_LOG"
mkdir -p "$DESTDIR$STORE_PREFIX/lib"
echo "$BUILD_TEXT" >"$DESTDIR$STORE_PREFIX/lib/made"
echo built >"$STORE_BUILD/tree"
echo "$STORE_PREFIX" >"$DESTDIR$STORE_PREFIX/prefix-was"
[ -z "$BUILD_FAIL" ] || exit "$BUILD_FAIL"
"""


class Build:
    """A scratch store and work folder, and the `build` command over them."""

    def __init__(self, tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
        self.store = tmp_path / "store"
        self.work = tmp_path / "work"
        self.work.mkdir()
        self.log = tmp_path / "builds.log"
        self.prefix = self.work / "name" / "prefix"
        self.stamp = self.work / "stamps" / "name"
        self.pin = self.work / "get.sh"
        self.pin.write_text("VERSION=1\n", encoding="utf-8")
        monkeypatch.setenv("BUILD_LOG", str(self.log))
        monkeypatch.setenv("BUILD_TEXT", "one")
        monkeypatch.setenv("BUILD_FAIL", "")

    def run(
        self,
        *,
        texts: tuple[str, ...] = (),
        afters: tuple[Path, ...] = (),
        script: str = SCRIPT,
        tools: tuple[str, ...] = ("sh",),
    ) -> int:
        """Run the build with the pin as its one input."""
        args = ["--store", str(self.store), "build", "--name", "name"]
        args += ["--prefix", str(self.prefix), "--stamp", str(self.stamp)]
        args += ["--input", str(self.pin)]
        for text in texts:
            args += ["--text", text]
        for tool in tools:
            args += ["--tool", tool]
        for after in afters:
            args += ["--after", str(after)]
        return main([*args, "--", "sh", "-c", script])

    def runs(self) -> int:
        """Return how many times the build command ran."""
        if not self.log.exists():
            return 0
        return len(self.log.read_text(encoding="utf-8").split())

    def key(self) -> str:
        """Return the key the stamp holds."""
        return self.stamp.read_text(encoding="utf-8").strip()


@pytest.fixture
def build(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Build:
    return Build(tmp_path, monkeypatch)


def test_a_miss_runs_the_command_once_and_publishes_what_it_installed(
    build: Build,
) -> None:
    assert build.run() == 0

    assert build.runs() == 1
    entry = entries.find(build.store, "builds", build.key())
    assert entry is not None
    assert (entry / "lib" / "made").read_text(encoding="utf-8") == "one\n"


def test_the_command_is_given_the_prefix_links_own_path(build: Build) -> None:
    build.run()

    entry = entries.find(build.store, "builds", build.key())
    assert entry is not None
    assert (entry / "prefix-was").read_text(encoding="utf-8").strip() == str(
        build.prefix
    )


def test_the_build_folder_is_not_published(build: Build) -> None:
    build.run()

    entry = entries.find(build.store, "builds", build.key())
    assert entry is not None
    assert not (entry / "tree").exists()


def test_the_prefix_becomes_a_link_to_the_entry(build: Build) -> None:
    build.run()

    entry = entries.find(build.store, "builds", build.key())
    assert entry is not None
    assert build.prefix.is_symlink()
    assert build.prefix.resolve() == entry.resolve()
    assert (build.prefix / "lib" / "made").is_file()


def test_the_stamp_holds_the_key_and_its_fragment_names_the_entry(
    build: Build,
) -> None:
    build.run()

    entry = entries.entry_path(build.store, "builds", build.key())
    assert len(build.key()) == 64
    fragment = build.stamp.with_name("name.entry.d")
    assert fragment.read_text(encoding="utf-8") == f"{build.stamp}: {entry}\n"


def test_a_hit_runs_nothing_and_writes_the_links_and_stamp_again(
    build: Build,
) -> None:
    build.run()
    first = build.key()
    build.prefix.unlink()
    build.stamp.unlink()

    assert build.run() == 0

    assert build.runs() == 1
    assert build.key() == first
    assert build.prefix.is_symlink()


def test_a_build_marks_its_entry_used(build: Build) -> None:
    build.run()

    assert (build.store / "used" / build.key()).is_file()


def test_a_hit_marks_its_entry_used_again(build: Build) -> None:
    build.run()
    stamp = build.store / "used" / build.key()
    stamp.touch()
    old = stamp.stat().st_mtime - 1000
    os.utime(stamp, (old, old))

    build.run()

    assert stamp.stat().st_mtime > old + 500


def test_a_changed_input_misses(build: Build) -> None:
    build.run()
    first = build.key()
    build.pin.write_text("VERSION=2\n", encoding="utf-8")

    build.run()

    assert build.runs() == 2
    assert build.key() != first


def test_a_changed_text_misses(build: Build) -> None:
    build.run(texts=("a",))
    first = build.key()

    build.run(texts=("b",))

    assert build.runs() == 2
    assert build.key() != first


def test_a_changed_command_misses(build: Build) -> None:
    build.run()
    first = build.key()

    build.run(script=SCRIPT + "\n# another\n")

    assert build.runs() == 2
    assert build.key() != first


def test_a_build_it_builds_on_that_changed_misses(build: Build) -> None:
    before = build.work / "before.key"
    before.write_text("a" * 64 + "\n", encoding="utf-8")
    build.run(afters=(before,))
    first = build.key()
    before.write_text("b" * 64 + "\n", encoding="utf-8")

    build.run(afters=(before,))

    assert build.runs() == 2
    assert build.key() != first


def test_a_tool_that_changed_misses(
    build: Build, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    folder = tmp_path / "tools"
    folder.mkdir()
    tool = folder / "stubtool"
    tool.write_text("#!/bin/sh\necho one\n", encoding="utf-8")
    tool.chmod(0o755)
    monkeypatch.setenv("PATH", f"{folder}{os.pathsep}{os.environ['PATH']}")
    build.run(tools=("stubtool",))
    first = build.key()
    tool.write_text("#!/bin/sh\necho two\n", encoding="utf-8")

    build.run(tools=("stubtool",))

    assert build.runs() == 2
    assert build.key() != first


def test_two_builds_of_alike_inputs_in_two_work_folders_share_one_entry(
    build: Build, tmp_path: Path
) -> None:
    build.run()
    first = build.key()
    other = Build.__new__(Build)
    other.store = build.store
    other.work = tmp_path / "other"
    other.work.mkdir()
    other.log = build.log
    other.prefix = other.work / "name" / "prefix"
    other.stamp = other.work / "stamps" / "name"
    other.pin = other.work / "get.sh"
    other.pin.write_text("VERSION=1\n", encoding="utf-8")

    other.run()

    assert other.key() == first
    assert build.runs() == 1


def test_a_prefix_that_is_a_folder_of_the_old_layout_becomes_a_link(
    build: Build,
) -> None:
    (build.prefix / "lib").mkdir(parents=True)
    (build.prefix / "lib" / "old").write_text("old", encoding="utf-8")

    assert build.run() == 0

    assert build.prefix.is_symlink()
    assert not (build.prefix / "lib" / "old").exists()


def test_a_failed_build_publishes_nothing_leaves_no_stage_and_passes_the_status(
    build: Build, monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.setenv("BUILD_FAIL", "7")

    assert build.run() == 7

    assert not (build.store / "builds").exists()
    assert list((build.store / "stage").iterdir()) == []
    assert not build.stamp.exists()
    assert not build.prefix.exists()


def test_a_build_that_installs_nothing_under_the_prefix_fails(build: Build) -> None:
    assert build.run(script='echo run >>"$BUILD_LOG"') == 1

    assert not (build.store / "builds").exists()
    assert list((build.store / "stage").iterdir()) == []


def test_a_failed_build_after_a_good_one_leaves_the_good_entry_and_link(
    build: Build, monkeypatch: pytest.MonkeyPatch
) -> None:
    build.run()
    first = build.key()
    build.pin.write_text("VERSION=2\n", encoding="utf-8")
    monkeypatch.setenv("BUILD_FAIL", "3")

    assert build.run() == 3

    assert entries.find(build.store, "builds", first) is not None
    assert build.key() == first


def test_the_command_keeps_the_descriptors_it_was_started_with(
    build: Build, tmp_path: Path
) -> None:
    # make passes its jobserver on in two descriptors; a sub-make in the
    # command must find them, or it builds one job at a time.
    reader, writer = os.pipe()
    os.set_inheritable(reader, True)
    seen = tmp_path / "seen"
    script = f'[ -e /proc/self/fd/{reader} ] && echo open >"{seen}"\n' + SCRIPT
    try:
        assert build.run(script=script) == 0
    finally:
        os.close(reader)
        os.close(writer)

    assert seen.read_text(encoding="utf-8").strip() == "open"


@pytest.mark.subprocess
def test_two_builds_of_one_key_at_once_run_the_command_once(
    build: Build, tmp_path: Path
) -> None:
    command = [sys.executable, "-m", "tools.store", "--store", str(build.store)]
    command += ["build", "--name", "name", "--prefix", str(build.prefix)]
    command += ["--stamp", str(build.stamp), "--input", str(build.pin)]
    command += ["--", "sh", "-c", "sleep 0.5\n" + SCRIPT]
    other_prefix = tmp_path / "other" / "prefix"
    other_stamp = tmp_path / "other" / "stamp"
    second_command = [*command]
    second_command[second_command.index(str(build.prefix))] = str(other_prefix)
    second_command[second_command.index(str(build.stamp))] = str(other_stamp)

    first = subprocess.Popen(command, cwd=ROOT)  # noqa: S603 - fixed arguments
    second = subprocess.Popen(second_command, cwd=ROOT)  # noqa: S603

    assert (first.wait(), second.wait()) == (0, 0)
    assert build.runs() == 1
    assert build.prefix.resolve() == other_prefix.resolve()


@pytest.mark.parametrize(
    "args",
    [
        ["build"],
        ["build", "--name", "n", "--prefix", "p", "--stamp", "s"],
        ["build", "--name", "n", "--prefix", "p", "--stamp", "s", "--"],
        ["build", "--name", "n", "--stamp", "s", "--", "true"],
        ["build", "--name", "n", "--prefix", "p", "--", "true"],
        ["build", "--prefix", "p", "--stamp", "s", "--", "true"],
        ["build", "--name", "a/b", "--prefix", "p", "--stamp", "s", "--", "true"],
    ],
)
def test_a_build_missing_a_part_is_a_usage_error(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], args: list[str]
) -> None:
    assert main(["--store", str(tmp_path), *args]) == 2
    assert capsys.readouterr().err.startswith("store: ")


def test_an_input_that_is_missing_is_a_usage_error(
    build: Build, capsys: pytest.CaptureFixture[str]
) -> None:
    build.pin.unlink()

    assert build.run() == 2
    assert "store: cannot read" in capsys.readouterr().err


def test_a_command_that_does_not_exist_fails_with_127(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    args = ["--store", str(tmp_path / "s"), "build", "--name", "n"]
    args += ["--prefix", str(tmp_path / "p"), "--stamp", str(tmp_path / "k")]
    args += ["--", "no-such-build-command"]

    assert main(args) == 127
    assert capsys.readouterr().err == "store: cannot run no-such-build-command\n"
