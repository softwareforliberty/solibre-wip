"""The store's amd64 root file systems: stage, commit, abandon and drop."""

# Covers: two-instances R38
from __future__ import annotations

import io
import os
import tarfile
from pathlib import Path

import pytest

from tools.store import main, seeds
from tools.store.errors import StoreError

HASH = "c" * 64
OTHER = "d" * 64
AS_ROOT = pytest.mark.skipif(os.geteuid() != 0, reason="owners need root")


def entry(name: str, **fields: object) -> tarfile.TarInfo:
    """Return a tar header with the given fields set."""
    header = tarfile.TarInfo(name)
    for field, value in fields.items():
        setattr(header, field, value)
    return header


def make_rootfs(path: Path) -> Path:
    """Write a tar of a setuid root file, a setgid group-42 file and a link."""
    with tarfile.open(path, "w", format=tarfile.PAX_FORMAT) as archive:
        data = b"#!/bin/sh\n"
        sudo = entry("usr/bin/su", size=len(data), mode=0o4755, uid=0, gid=0)
        archive.addfile(sudo, io.BytesIO(data))
        shadow = entry("etc/shadow", size=3, mode=0o2640, uid=0, gid=42)
        archive.addfile(shadow, io.BytesIO(b"abc"))
        link = entry(
            "usr/bin/su2", type=tarfile.LNKTYPE, linkname="usr/bin/su", mode=0o4755
        )
        archive.addfile(link)
        tagged = entry(
            "etc/tagged",
            size=1,
            mode=0o644,
            pax_headers={"SCHILY.xattr.user.solibre": "yes"},
        )
        archive.addfile(tagged, io.BytesIO(b"t"))
    return path


def stage(store: Path, archive: Path, name: str = HASH) -> None:
    with archive.open("rb") as stream:
        seeds.rootfs_stage(store, name, stream)


@AS_ROOT
def test_a_staged_tar_keeps_owners_modes_links_and_xattrs(tmp_path: Path) -> None:
    store = tmp_path / "store"

    stage(store, make_rootfs(tmp_path / "r.tar"))
    seeds.rootfs_commit(store, HASH)

    root = store / "amd64" / HASH
    su = (root / "usr/bin/su").stat()
    assert (su.st_uid, su.st_mode & 0o7777) == (0, 0o4755)
    shadow = (root / "etc/shadow").stat()
    assert (shadow.st_gid, shadow.st_mode & 0o7777) == (42, 0o2640)
    assert su.st_ino == (root / "usr/bin/su2").stat().st_ino
    assert os.getxattr(root / "etc/tagged", "user.solibre") == b"yes"


def test_a_committed_root_file_system_is_there(tmp_path: Path) -> None:
    archive = make_rootfs(tmp_path / "r.tar")
    stage(tmp_path, archive)

    assert not seeds.rootfs_has(tmp_path, HASH)
    seeds.rootfs_commit(tmp_path, HASH)

    assert seeds.rootfs_has(tmp_path, HASH)
    assert [path.name for path in (tmp_path / "amd64").iterdir()] == [HASH]


def test_a_short_stream_leaves_no_root_file_system(tmp_path: Path) -> None:
    archive = make_rootfs(tmp_path / "r.tar")
    short = tmp_path / "short.tar"
    short.write_bytes(archive.read_bytes()[:700])

    with pytest.raises(StoreError, match="could not unpack"):
        stage(tmp_path, short)
    seeds.rootfs_abandon(tmp_path, HASH)

    assert list((tmp_path / "amd64").iterdir()) == []
    with pytest.raises(StoreError, match="no staged"):
        seeds.rootfs_commit(tmp_path, HASH)


def test_an_empty_stream_leaves_no_root_file_system(tmp_path: Path) -> None:
    empty = tmp_path / "empty.tar"
    empty.write_bytes(b"")

    with pytest.raises(StoreError, match="could not unpack"):
        stage(tmp_path, empty)
    seeds.rootfs_abandon(tmp_path, HASH)

    assert list((tmp_path / "amd64").iterdir()) == []


def test_abandon_removes_a_stage_that_was_made(tmp_path: Path) -> None:
    stage(tmp_path, make_rootfs(tmp_path / "r.tar"))

    seeds.rootfs_abandon(tmp_path, HASH)

    assert list((tmp_path / "amd64").iterdir()) == []


def test_a_stage_removes_the_stage_another_hash_left(tmp_path: Path) -> None:
    left = tmp_path / "amd64" / f".stage-{OTHER}"
    left.mkdir(parents=True)

    stage(tmp_path, make_rootfs(tmp_path / "r.tar"))

    assert not left.exists()


def test_has_skips_stages(tmp_path: Path) -> None:
    (tmp_path / "amd64" / f".stage-{HASH}").mkdir(parents=True)

    assert not seeds.rootfs_has(tmp_path, HASH)


def test_a_second_commit_leaves_the_first_in_place(tmp_path: Path) -> None:
    archive = make_rootfs(tmp_path / "r.tar")
    stage(tmp_path, archive)
    seeds.rootfs_commit(tmp_path, HASH)
    (tmp_path / "amd64" / HASH / "mark").write_text("first", encoding="utf-8")
    stage(tmp_path, archive)

    seeds.rootfs_commit(tmp_path, HASH)

    assert (tmp_path / "amd64" / HASH / "mark").is_file()
    assert [path.name for path in (tmp_path / "amd64").iterdir()] == [HASH]


def test_drop_removes_the_root_file_system_and_says_whether_it_was_there(
    tmp_path: Path,
) -> None:
    (tmp_path / "amd64" / HASH).mkdir(parents=True)

    assert seeds.rootfs_drop(tmp_path, HASH)
    assert not seeds.rootfs_drop(tmp_path, HASH)
    assert not seeds.rootfs_has(tmp_path, HASH)


def test_has_is_the_commands_status(tmp_path: Path) -> None:
    (tmp_path / "amd64" / HASH).mkdir(parents=True)

    assert main(["--store", str(tmp_path), "rootfs", "has", HASH]) == 0
    assert main(["--store", str(tmp_path), "rootfs", "has", OTHER]) == 1


def test_a_rootfs_command_that_is_unknown_is_a_usage_error(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    assert main(["--store", str(tmp_path), "rootfs", "bake", HASH]) == 2
    assert capsys.readouterr().err.startswith("store: usage: rootfs has")
