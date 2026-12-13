"""The scope rules: which programs a branch's changes reach.

Pure: it holds values and decisions only. The paths are the checkout's
relative ones, which the command line makes (mutation-scope R2 to R5).
"""

from __future__ import annotations

from collections.abc import Collection, Iterable, Mapping, Sequence
from dataclasses import dataclass
from enum import Enum

# R4: a change to one of these takes up every program. The equivalent-mutant
# list's path is the caller's, so it has one home.
_EVERY_PATHS = frozenset(
    {
        "mull.yml",
        "scripts/mull_score.py",
        "scripts/mutation-describe.mk",
        "scripts/mutation-steps.sh",
        "Dockerfile",
    }
)
_EVERY_FOLDERS = ("docker/", "vendor/")

_SOURCE_SUFFIXES = (".c", ".cc", ".cpp", ".cxx")
_HEADER_SUFFIXES = (".h", ".hh", ".hpp", ".hxx")
_OTHER_SUFFIXES = (".bats", ".py", ".md")

# The name a decoded folder's input gets in the folder, as a data file.
_DECODED_NAME = "decoded"


class Status(Enum):
    """How a branch change touched a path."""

    ADDED = "A"
    MODIFIED = "M"
    DELETED = "D"


@dataclass(frozen=True, slots=True)
class Change:
    """One path the branch changed, and how."""

    status: Status
    path: str


@dataclass(frozen=True, slots=True)
class ProgramInputs:
    """What a program is made from, as the Makefile says.

    Attributes:
        name: The program's name, such as `core/test_path`.
        test_source: The source of its test.
        sources: Every source it compiles, its test source included, and
            the sources it mutates.
        includes: The `-I` folders of its compiles.
    """

    name: str
    test_source: str
    sources: tuple[str, ...]
    includes: tuple[str, ...]


# A program's build description (mutation-scope-narrow R1): its `own` and
# `needs` lines, then the `made` and `wrote` lines of each target it needs, in
# the order the Makefile's description printed them.
Description = tuple[str, ...]


def differing(
    base: Mapping[str, Description], branch: Mapping[str, Description]
) -> frozenset[str]:
    """Return the programs whose build description the Makefile's change alters.

    Args:
        base: Each program's description under the base's `Makefile`.
        branch: Each program's description under the branch's.

    Returns:
        The programs of `branch` whose description `base` lacks or holds
        otherwise.
    """
    return frozenset(name for name, lines in branch.items() if base.get(name) != lines)


def changed_programs(
    changes: Iterable[Change],
    programs: Sequence[ProgramInputs],
    generated: Mapping[str, Collection[str]],
    decoded: Mapping[str, Collection[str]],
    bundles: Collection[str],
    header_lists: Mapping[str, Collection[str]] | None,
    every: Collection[str],
    described: Collection[str] = (),
) -> list[str]:
    """Return the names of the programs a branch's changes reach.

    Args:
        changes: The branch changes.
        programs: Every program, in the listing's order.
        generated: Each generated file with the repository files it is
            made from.
        decoded: Each folder of decoded reference images, ending in a
            slash, with the repository files they are made from.
        bundles: The bundles' folders, such as `src/org.solibre.init`.
        header_lists: The headers each unit's last build included, by
            unit (`<kind>.objs/<source without extension>`), or `None`
            when there are none.
        every: Paths a change to which takes up every program.
        described: The programs a `Makefile` change reaches, which are
            changed whatever else the branch changed.

    Returns:
        The names of the changed programs, in the programs' order.
    """
    reaching = _with_generated(list(changes), generated, decoded)
    if any(_takes_up_every(change.path, every) for change in reaching):
        return [program.name for program in programs]
    return [
        program.name
        for program in programs
        if program.name in described
        or any(_reaches(change, program, bundles, header_lists) for change in reaching)
    ]


def _with_generated(
    changes: list[Change],
    generated: Mapping[str, Collection[str]],
    decoded: Mapping[str, Collection[str]],
) -> list[Change]:
    """Add a change to each generated file or folder an input changed in."""
    paths = {change.path for change in changes}
    reached = [
        Change(Status.MODIFIED, target)
        for target, inputs in generated.items()
        if paths.intersection(inputs)
    ]
    reached += [
        Change(Status.MODIFIED, folder + _DECODED_NAME)
        for folder, inputs in decoded.items()
        if paths.intersection(inputs)
    ]
    return changes + reached


def _takes_up_every(path: str, every: Collection[str]) -> bool:
    return path in _EVERY_PATHS or path in every or path.startswith(_EVERY_FOLDERS)


def _reaches(
    change: Change,
    program: ProgramInputs,
    bundles: Collection[str],
    header_lists: Mapping[str, Collection[str]] | None,
) -> bool:
    path = change.path
    if path in program.sources:
        return True
    if path.endswith(_HEADER_SUFFIXES):
        hit = _included(path, program, header_lists)
    else:
        hit = _is_data(path) and _in_a_bundle_folder(path, program, bundles)
    return hit or (change.status is Status.DELETED and _in_a_folder_of(path, program))


def _included(
    header: str,
    program: ProgramInputs,
    header_lists: Mapping[str, Collection[str]] | None,
) -> bool:
    if header_lists is None:
        return True
    kind = program.name.split("/")[0]
    return any(
        header in header_lists.get(f"{kind}.objs/{_stem(source)}", ())
        for source in program.sources
    )


def _stem(source: str) -> str:
    for suffix in _SOURCE_SUFFIXES:
        if source.endswith(suffix):
            return source.removesuffix(suffix)
    return source


def _is_data(path: str) -> bool:
    return not path.endswith(_SOURCE_SUFFIXES + _OTHER_SUFFIXES) and (
        "docs" not in path.split("/")
    )


def _in_a_bundle_folder(
    path: str, program: ProgramInputs, bundles: Collection[str]
) -> bool:
    return any(_in_folder_of(path, folder) for folder in _bundles_of(program, bundles))


def _bundles_of(program: ProgramInputs, bundles: Collection[str]) -> set[str]:
    """Return the folders of the bundles of the test source and of its sources."""
    return {
        folder
        for source in (program.test_source, *program.sources)
        for folder in bundles
        if _in_folder_of(source, folder)
    }


def _in_folder_of(path: str, folder: str) -> bool:
    """Say whether a path is below a bundle's folder, or its tests' folder.

    The tests' folder is `tests/<name>/` until the tests move into the bundle.
    """
    name = folder.rpartition("/")[2]
    return path.startswith((f"{folder}/", f"tests/{name}/"))


def _in_a_folder_of(path: str, program: ProgramInputs) -> bool:
    if not path.endswith(_SOURCE_SUFFIXES + _HEADER_SUFFIXES):
        return False
    folder = path.rpartition("/")[0]
    folders = {source.rpartition("/")[0] for source in program.sources}
    return folder in folders or folder in program.includes
