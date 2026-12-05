"""The store's seed trees: prepare, publish, abandon, list and prune."""

# Covers: two-instances R9
from __future__ import annotations

import io
import tarfile
from collections.abc import Callable
from pathlib import Path

import pytest

from tools.store import main, seeds
from tools.store.errors import StoreError

COMMIT = "a" * 40
OTHER = "b" * 40


def make_archive(path: Path, files: dict[str, str]) -> Path:
    """Write a tar of the named files, as ``git archive`` would."""
    with tarfile.open(path, "w") as archive:
        for name, text in files.items():
            data = text.encode()
            info = tarfile.TarInfo(name)
            info.size = len(data)
            archive.addfile(info, io.BytesIO(data))
    return path


def prepare(store: Path, work: Path, archive: Path, commit: str = COMMIT) -> None:
    with archive.open("rb") as stream:
        seeds.seed_prepare(store, commit, stream, work)


def build(work: Path, text: str = "built") -> None:
    """Stand in for the seed build: write the object tree under ``/os``."""
    (work / "build" / "obj").mkdir(parents=True)
    (work / "build" / "obj" / "a.o").write_text(text, encoding="utf-8")


def test_prepare_empties_the_work_folder_and_unpacks_the_archive(
    tmp_path: Path,
) -> None:
    work = tmp_path / "os"
    (work / "old" / "deep").mkdir(parents=True)
    (work / "old" / "deep" / "f").write_text("x", encoding="utf-8")
    archive = make_archive(tmp_path / "a.tar", {"Makefile": "_seed:\n"})

    prepare(tmp_path / "store", work, archive)

    assert sorted(path.name for path in work.iterdir()) == ["Makefile"]


def test_prepare_removes_a_stage_a_killed_build_left(tmp_path: Path) -> None:
    store, work = tmp_path / "store", tmp_path / "os"
    stale = store / "seed" / f".stage-{OTHER}"
    stale.mkdir(parents=True)
    (stale / "f").write_text("x", encoding="utf-8")
    archive = make_archive(tmp_path / "a.tar", {"f": "x"})

    prepare(store, work, archive)

    assert not stale.exists()


def test_prepare_refuses_an_archive_that_does_not_unpack(tmp_path: Path) -> None:
    work = tmp_path / "os"
    bad = tmp_path / "bad.tar"
    bad.write_bytes(b"this is not a tar")

    with pytest.raises(StoreError, match="could not unpack"):
        prepare(tmp_path / "store", work, bad)


def test_publish_puts_the_built_tree_in_place_and_empties_the_work_folder(
    tmp_path: Path,
) -> None:
    store, work = tmp_path / "store", tmp_path / "os"
    build(work)

    seeds.seed_publish(store, COMMIT, work)

    assert (store / "seed" / COMMIT / "a.o").read_text(encoding="utf-8") == "built"
    assert list(work.iterdir()) == []
    assert [path.name for path in (store / "seed").iterdir()] == [COMMIT]


def test_publish_is_once_a_second_leaves_the_first(tmp_path: Path) -> None:
    store, work = tmp_path / "store", tmp_path / "os"
    build(work, "first")
    seeds.seed_publish(store, COMMIT, work)
    build(work, "second")

    seeds.seed_publish(store, COMMIT, work)

    assert (store / "seed" / COMMIT / "a.o").read_text(encoding="utf-8") == "first"
    assert list(work.iterdir()) == []
    assert [path.name for path in (store / "seed").iterdir()] == [COMMIT]


def test_a_failed_publish_leaves_no_stage_and_no_seed(tmp_path: Path) -> None:
    store, work = tmp_path / "store", tmp_path / "os"
    work.mkdir()

    with pytest.raises(StoreError, match="could not copy"):
        seeds.seed_publish(store, COMMIT, work)

    assert list((store / "seed").iterdir()) == []


def test_abandon_leaves_no_stage_and_no_seed_and_an_empty_work_folder(
    tmp_path: Path,
) -> None:
    store, work = tmp_path / "store", tmp_path / "os"
    build(work)
    (store / "seed" / f".stage-{COMMIT}").mkdir(parents=True)

    seeds.seed_abandon(store, work)

    assert list((store / "seed").iterdir()) == []
    assert list(work.iterdir()) == []


def test_list_names_the_published_commits_and_skips_dot_names(
    tmp_path: Path,
) -> None:
    (tmp_path / "seed" / OTHER).mkdir(parents=True)
    (tmp_path / "seed" / COMMIT).mkdir()
    (tmp_path / "seed" / f".stage-{COMMIT}").mkdir()

    assert seeds.seed_list(tmp_path) == [COMMIT, OTHER]


def test_prune_keeps_what_it_is_told_and_skips_dot_names(tmp_path: Path) -> None:
    (tmp_path / "seed" / OTHER).mkdir(parents=True)
    (tmp_path / "seed" / COMMIT).mkdir()
    stage = tmp_path / "seed" / f".stage-{OTHER}"
    stage.mkdir()

    removed = seeds.seed_prune(tmp_path, [COMMIT])

    assert removed == [OTHER]
    assert seeds.seed_list(tmp_path) == [COMMIT]
    assert stage.is_dir()


def test_prune_with_nothing_kept_removes_every_seed(tmp_path: Path) -> None:
    (tmp_path / "seed" / COMMIT).mkdir(parents=True)

    assert seeds.seed_prune(tmp_path, []) == [COMMIT]


def test_a_commit_that_is_not_one_name_is_refused(tmp_path: Path) -> None:
    with pytest.raises(StoreError, match="bad name"):
        seeds.seed_publish(tmp_path, "../x", tmp_path / "os")


def test_the_seed_commands_list_and_prune(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    (tmp_path / "seed" / COMMIT).mkdir(parents=True)
    (tmp_path / "seed" / OTHER).mkdir()

    assert main(["--store", str(tmp_path), "seed", "list"]) == 0
    assert capsys.readouterr().out == f"{COMMIT}\n{OTHER}\n"
    assert main(["--store", str(tmp_path), "seed", "prune", "--keep", COMMIT]) == 0
    assert capsys.readouterr().out == f"seed {OTHER}\n"


def test_a_seed_command_that_is_unknown_is_a_usage_error(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    assert main(["--store", str(tmp_path), "seed", "bake"]) == 2
    assert capsys.readouterr().err.startswith("store: usage: seed prepare")


@pytest.mark.parametrize(
    "words",
    [
        ["seed"],
        ["seed", "list", "x"],
        ["seed", "prune", "--keep"],
        ["seed", "prune", "--drop", COMMIT],
        ["seed", "prepare"],
        ["seed", "publish"],
        ["seed", "abandon", "x"],
    ],
)
def test_a_seed_command_with_the_wrong_arguments_is_a_usage_error(
    tmp_path: Path, capsys: pytest.CaptureFixture[str], words: list[str]
) -> None:
    assert main(["--store", str(tmp_path), *words]) == 2
    assert capsys.readouterr().err.startswith("store: usage: seed prepare")


def test_each_seed_command_reaches_its_own_operation(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    calls: list[tuple[str, tuple[object, ...]]] = []

    def record(name: str) -> Callable[..., None]:
        def call(store: Path, *args: object) -> None:
            calls.append((name, (store, *args)))

        return call

    for name in ("prepare", "publish", "abandon"):
        monkeypatch.setattr(seeds, f"seed_{name}", record(name))
    store = ["--store", str(tmp_path)]

    assert main([*store, "seed", "prepare", COMMIT]) == 0
    assert main([*store, "seed", "publish", COMMIT]) == 0
    assert main([*store, "seed", "abandon"]) == 0

    assert [(name, args[:2]) for name, args in calls] == [
        ("prepare", (tmp_path, COMMIT)),
        ("publish", (tmp_path, COMMIT)),
        ("abandon", (tmp_path,)),
    ]
