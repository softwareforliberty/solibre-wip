"""The digest of a program's inputs, and which paths lie inside the root."""

from __future__ import annotations

import hashlib
import os
from pathlib import Path

import pytest

from tools.inputtrace import digest
from tools.inputtrace.inputs import Access, Input


def _sha(text: str) -> str:
    return hashlib.sha256(text.encode()).hexdigest()


def _content(path: Path) -> Input:
    return Input(Access.CONTENT, str(path))


# Covers: gate-speed-3 R30
def test_a_path_under_the_root_is_inside(tmp_path: Path) -> None:
    assert digest.inside(tmp_path, str(tmp_path / "a" / "b"))


# Covers: gate-speed-3 R30
def test_the_root_itself_is_inside(tmp_path: Path) -> None:
    assert digest.inside(tmp_path, str(tmp_path))


# Covers: gate-speed-3 R30
def test_a_sibling_whose_name_starts_like_the_root_is_outside(
    tmp_path: Path,
) -> None:
    root = tmp_path / "os"
    assert not digest.inside(root, str(tmp_path / "os-other" / "a"))


# Covers: gate-speed-3 R30
def test_a_path_elsewhere_is_outside(tmp_path: Path) -> None:
    root = tmp_path / "os"
    root.mkdir()
    assert not digest.inside(root, "/proc/self/status")


# Covers: gate-speed-3 R30
def test_dots_cannot_climb_out_of_the_root(tmp_path: Path) -> None:
    root = tmp_path / "os"
    (root / "a").mkdir(parents=True)
    assert not digest.inside(root, str(root / "a" / ".." / ".." / "x"))


# Covers: gate-speed-3 R30
def test_a_path_outside_that_a_link_inside_names_is_inside(tmp_path: Path) -> None:
    root = tmp_path / "os"
    root.mkdir()
    target = tmp_path / "elsewhere"
    target.write_text("x")
    (root / "link").symlink_to(target)
    assert digest.inside(root, str(root / "link"))


# Covers: gate-speed-3 R30
def test_a_path_outside_that_names_a_file_inside_is_inside(tmp_path: Path) -> None:
    root = tmp_path / "os"
    root.mkdir()
    (root / "real").write_text("x")
    (tmp_path / "link").symlink_to(root / "real")
    assert digest.inside(root, str(tmp_path / "link"))


# Covers: gate-speed-3 R15
def test_the_digest_of_a_file_changes_with_its_content(tmp_path: Path) -> None:
    file = tmp_path / "a"
    file.write_text("one")
    before = digest.digest([_content(file)])
    file.write_text("two")
    assert digest.digest([_content(file)]) != before


# Covers: gate-speed-3 R15
def test_the_digest_is_the_sha_of_one_line_for_each_input(tmp_path: Path) -> None:
    file = tmp_path / "a"
    file.write_text("one")
    line = f"content\t{file}\t{_sha('one')}\n"
    assert digest.digest([_content(file)]) == _sha(line)


# Covers: gate-speed-3 R15
def test_lines_are_sorted_by_path_then_access(tmp_path: Path) -> None:
    (tmp_path / "b").write_text("b")
    (tmp_path / "a").write_text("a")
    inputs = [
        Input(Access.PRESENCE, str(tmp_path / "b")),
        _content(tmp_path / "b"),
        _content(tmp_path / "a"),
    ]
    paths = [line.split("\t")[:2] for line in digest.lines(inputs)]
    assert paths == [
        ["content", str(tmp_path / "a")],
        ["content", str(tmp_path / "b")],
        ["presence", str(tmp_path / "b")],
    ]


# Covers: gate-speed-3 R15
def test_adding_a_file_to_a_listed_folder_changes_the_digest(tmp_path: Path) -> None:
    (tmp_path / "a").write_text("")
    listing = [Input(Access.LISTING, str(tmp_path))]
    before = digest.digest(listing)
    (tmp_path / "b").write_text("")
    assert digest.digest(listing) != before


# Covers: gate-speed-3 R15
def test_removing_a_file_from_a_listed_folder_changes_the_digest(
    tmp_path: Path,
) -> None:
    (tmp_path / "a").write_text("")
    listing = [Input(Access.LISTING, str(tmp_path))]
    before = digest.digest(listing)
    (tmp_path / "a").unlink()
    assert digest.digest(listing) != before


# Covers: gate-speed-3 R15
def test_a_listing_ignores_the_content_of_its_files(tmp_path: Path) -> None:
    (tmp_path / "a").write_text("one")
    listing = [Input(Access.LISTING, str(tmp_path))]
    before = digest.digest(listing)
    (tmp_path / "a").write_text("two")
    assert digest.digest(listing) == before


# Covers: gate-speed-3 R15
def test_a_folder_opened_for_reading_has_its_kind_not_its_content(
    tmp_path: Path,
) -> None:
    (tmp_path / "a").write_text("one")
    opened = [_content(tmp_path)]
    before = digest.digest(opened)
    (tmp_path / "a").write_text("two")
    (tmp_path / "b").write_text("two")
    assert digest.digest(opened) == before


# Covers: gate-speed-3 R15
def test_a_path_that_appears_changes_its_presence(tmp_path: Path) -> None:
    presence = [Input(Access.PRESENCE, str(tmp_path / "a"))]
    before = digest.digest(presence)
    (tmp_path / "a").write_text("")
    assert digest.digest(presence) != before


# Covers: gate-speed-3 R15
def test_a_path_that_changes_its_kind_changes_its_presence(tmp_path: Path) -> None:
    path = tmp_path / "a"
    path.write_text("")
    presence = [Input(Access.PRESENCE, str(path))]
    before = digest.digest(presence)
    path.unlink()
    path.mkdir()
    assert digest.digest(presence) != before


# Covers: gate-speed-3 R15
def test_a_present_path_ignores_its_content(tmp_path: Path) -> None:
    path = tmp_path / "a"
    path.write_text("one")
    presence = [Input(Access.PRESENCE, str(path))]
    before = digest.digest(presence)
    path.write_text("two")
    assert digest.digest(presence) == before


# Covers: gate-speed-3 R30
def test_a_path_that_is_a_link_differs_from_one_that_is_not(tmp_path: Path) -> None:
    path = tmp_path / "a"
    path.write_text("")
    presence = [Input(Access.PRESENCE_LINK, str(path))]
    before = digest.digest(presence)
    path.unlink()
    (tmp_path / "t").write_text("")
    path.symlink_to(tmp_path / "t")
    assert digest.digest(presence) != before


# Covers: gate-speed-3 R30
def test_a_followed_stat_of_a_link_sees_its_target(tmp_path: Path) -> None:
    (tmp_path / "t").write_text("")
    (tmp_path / "l").symlink_to(tmp_path / "t")
    followed = digest.digest([Input(Access.PRESENCE, str(tmp_path / "l"))])
    not_followed = digest.digest([Input(Access.PRESENCE_LINK, str(tmp_path / "l"))])
    assert followed != not_followed


# Covers: gate-speed-3 R30
def test_a_link_in_a_folder_of_the_path_gives_the_same_input(tmp_path: Path) -> None:
    (tmp_path / "real").mkdir()
    (tmp_path / "real" / "a").write_text("one")
    (tmp_path / "via").symlink_to(tmp_path / "real")
    direct = digest.digest([_content(tmp_path / "real" / "a")])
    through = digest.digest([_content(tmp_path / "via" / "a")])
    assert direct == through


# Covers: gate-speed-3 R28
def test_a_file_it_cannot_read_is_named(tmp_path: Path) -> None:
    missing = tmp_path / "gone"
    with pytest.raises(digest.CannotReadError, match=f"cannot read {missing}"):
        digest.digest([_content(missing)])


# Covers: gate-speed-3 R28
def test_a_listing_of_a_missing_folder_is_named(tmp_path: Path) -> None:
    missing = tmp_path / "gone"
    with pytest.raises(digest.CannotReadError, match=f"cannot read {missing}"):
        digest.digest([Input(Access.LISTING, str(missing))])


def test_no_inputs_have_a_digest() -> None:
    assert digest.digest([]) == _sha("")


# Covers: gate-speed-3 R15
def test_a_digest_joins_its_lines_with_newlines(tmp_path: Path) -> None:
    (tmp_path / "a").write_text("one")
    (tmp_path / "b").write_text("two")
    found = [_content(tmp_path / "a"), _content(tmp_path / "b")]
    text = (
        f"content\t{tmp_path / 'a'}\t{_sha('one')}\n"
        f"content\t{tmp_path / 'b'}\t{_sha('two')}\n"
    )
    assert digest.digest(found) == _sha(text)


# Covers: gate-speed-3 R15
def test_a_path_that_is_not_utf8_has_a_digest(tmp_path: Path) -> None:
    name = os.fsdecode(b"odd\xff")
    (tmp_path / name).write_text("one")
    text = f"content\t{tmp_path / name}\t{_sha('one')}\n"
    expected = hashlib.sha256(text.encode("utf-8", "surrogateescape")).hexdigest()
    assert digest.digest([_content(tmp_path / name)]) == expected


# Covers: gate-speed-3 R15
def test_a_listing_is_the_sha_of_the_sorted_names_joined_by_nul(
    tmp_path: Path,
) -> None:
    names = ["b", "a", os.fsdecode(b"odd\xff")]
    for name in names:
        (tmp_path / name).write_text("")
    expected = hashlib.sha256(
        "\0".join(sorted(names)).encode("utf-8", "surrogateescape")
    ).hexdigest()
    [line] = digest.lines([Input(Access.LISTING, str(tmp_path))])
    assert line == f"listing\t{tmp_path}\t{expected}"


# Covers: gate-speed-3 R15
def test_a_presence_names_the_kind_of_what_it_finds(tmp_path: Path) -> None:
    (tmp_path / "file").write_text("")
    (tmp_path / "dir").mkdir()
    (tmp_path / "link").symlink_to(tmp_path / "file")
    os.mkfifo(tmp_path / "fifo")
    values = {
        name: digest.lines([Input(access, str(tmp_path / name))])[0].split("\t")[2]
        for name, access in [
            ("file", Access.PRESENCE),
            ("dir", Access.PRESENCE),
            ("link", Access.PRESENCE_LINK),
            ("fifo", Access.PRESENCE),
            ("gone", Access.PRESENCE),
        ]
    }
    assert values == {
        "file": "file",
        "dir": "dir",
        "link": "link",
        "fifo": "other",
        "gone": "missing",
    }


# Covers: gate-speed-3 R30
def test_a_path_below_a_file_is_missing_not_unreadable(tmp_path: Path) -> None:
    (tmp_path / "file").write_text("")
    [line] = digest.lines([Input(Access.PRESENCE, str(tmp_path / "file" / "x"))])
    assert line.endswith("\tmissing")


# Covers: gate-speed-3 R30
def test_a_followed_presence_is_the_targets_kind(tmp_path: Path) -> None:
    (tmp_path / "t").write_text("")
    (tmp_path / "l").symlink_to(tmp_path / "t")
    [line] = digest.lines([Input(Access.PRESENCE, str(tmp_path / "l"))])
    assert line.endswith("\tfile")


# Covers: gate-speed-3 R15
def test_the_content_of_a_folder_is_dir_and_of_a_fifo_is_other(
    tmp_path: Path,
) -> None:
    os.mkfifo(tmp_path / "fifo")
    values = [
        digest.lines([_content(path)])[0].split("\t")[2]
        for path in (tmp_path, tmp_path / "fifo")
    ]
    assert values == ["dir", "other"]


# Covers: gate-speed-3 R15
@pytest.mark.parametrize("tail", ["/.", "/..", "/sub/.."])
def test_a_path_that_ends_in_dots_is_resolved_whole(tmp_path: Path, tail: str) -> None:
    (tmp_path / "sub").mkdir()
    (tmp_path / "via").symlink_to(tmp_path / "sub")
    path = f"{tmp_path}/via{tail}"
    assert digest._canonical(path) == os.path.realpath(path)


# Covers: gate-speed-3 R15
def test_a_path_ending_in_a_slash_loses_it(tmp_path: Path) -> None:
    (tmp_path / "sub").mkdir()
    assert digest._canonical(f"{tmp_path}/sub/") == str(tmp_path / "sub")


# Covers: gate-speed-3 R30
def test_a_link_at_the_end_of_a_path_is_kept(tmp_path: Path) -> None:
    (tmp_path / "t").write_text("")
    (tmp_path / "l").symlink_to(tmp_path / "t")
    assert digest._canonical(str(tmp_path / "l")) == str(tmp_path / "l")


# Covers: gate-speed-3 R30
def test_everything_is_inside_the_filesystem_root() -> None:
    assert digest.inside(Path("/"), "/etc/passwd")
