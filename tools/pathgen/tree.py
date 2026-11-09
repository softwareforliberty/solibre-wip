"""Validates the paths tree and turns it into path entries. Pure logic."""

from __future__ import annotations

import re
from collections.abc import Mapping, Sequence
from dataclasses import dataclass, field

LEGACY_DIRECTORIES = frozenset(
    [
        *("etc", "bin", "usr", "lib", "lib64", "sbin", "dev", "proc"),
        *("sys", "tmp", "var", "run", "home", "root", "mnt", "media"),
        *("opt", "srv", "boot"),
    ]
)
PLACEHOLDERS = frozenset(
    [
        *("app-name", "bundle", "abi-major", "host-bundle"),
        *("edition-id", "user", "volume"),
    ]
)

_KINDS = ("dir", "file")
_ID = re.compile(r"[a-z][a-z0-9]*(-[a-z0-9]+)*")
_NAME = re.compile(r"[a-z0-9]+(-[a-z0-9]+)*(\.[a-z0-9]+)?")
_PLACEHOLDER = re.compile(r"\{([^{},]*)\}")


class PathgenError(Exception):
    """The base of every exception the package raises."""


class PathsError(PathgenError):
    """A node of paths.kdl breaks a rule."""

    def __init__(self, path: str, problem: str) -> None:
        """Records the offending node's path and the printed problem."""
        super().__init__(f"{path}: {problem}")
        self.path = path
        self.problem = problem


@dataclass(frozen=True)
class RawNode:
    """A KDL node as plain values, with the parser's types stripped.

    `annotated` is true when the node or any of its values has a type
    annotation.
    """

    name: str
    args: tuple[object, ...] = ()
    props: Mapping[str, object] = field(default_factory=dict)
    children: tuple[RawNode, ...] = ()
    annotated: bool = False


@dataclass(frozen=True)
class PathEntry:
    """One hierarchy path.

    `c_format` is the path with each placeholder written as `%s`, or `None`
    when it has none.
    """

    name: str
    path: str
    c_format: str | None


def build_entries(nodes: Sequence[RawNode]) -> list[PathEntry]:
    """Checks the nodes in document order and returns an entry per node.

    Raises:
        PathsError: At the first node that breaks a rule, naming the first
            rule it breaks.
    """
    entries: list[PathEntry] = []
    _walk(nodes, "/", entries, set())
    return entries


def _walk(
    nodes: Sequence[RawNode],
    parent: str,
    entries: list[PathEntry],
    seen_ids: set[str],
) -> None:
    segments: set[str] = set()
    for node in nodes:
        entry = _check(node, parent, segments, seen_ids)
        segments.add(str(node.args[0]))
        seen_ids.add(entry.name)
        entries.append(entry)
        _walk(node.children, entry.path, entries, seen_ids)


def _check(
    node: RawNode, parent: str, segments: set[str], seen_ids: set[str]
) -> PathEntry:
    segment = _usable_segment(node)
    path = parent if segment is None else _join(parent, segment)
    if segment is None or _is_malformed(node):
        raise PathsError(path, "malformed node")
    node_id = _check_id(node, path, seen_ids)
    if segment in segments:
        raise PathsError(path, "declared twice")
    _check_segment(segment, path, top_level=parent == "/")
    has_placeholder = _PLACEHOLDER.search(path) is not None
    c_format = _PLACEHOLDER.sub("%s", path) if has_placeholder else None
    return PathEntry(node_id, path, c_format)


def _usable_segment(node: RawNode) -> str | None:
    if node.name in _KINDS and node.args and isinstance(node.args[0], str):
        return node.args[0]
    return None


def _join(parent: str, segment: str) -> str:
    return parent.rstrip("/") + "/" + segment


def _is_malformed(node: RawNode) -> bool:
    return (
        node.annotated
        or len(node.args) != 1
        or bool(set(node.props) - {"id"})
        or (node.name == "file" and bool(node.children))
    )


def _check_id(node: RawNode, path: str, seen_ids: set[str]) -> str:
    if "id" not in node.props:
        raise PathsError(path, "missing id")
    node_id = node.props["id"]
    if (
        not isinstance(node_id, str)
        or not _ID.fullmatch(node_id)
        or node_id == "root"
        or node_id.endswith("-fmt")
    ):
        raise PathsError(path, f"invalid id '{node_id}'")
    if node_id in seen_ids:
        raise PathsError(path, f"duplicate id '{node_id}'")
    return node_id


def _check_segment(segment: str, path: str, *, top_level: bool) -> None:
    if not _NAME.fullmatch(_PLACEHOLDER.sub("x", segment)):
        raise PathsError(path, "name breaks the naming rule")
    for name in _PLACEHOLDER.findall(segment):
        if name not in PLACEHOLDERS:
            raise PathsError(path, f"unknown placeholder '{{{name}}}'")
    if top_level and segment in LEGACY_DIRECTORIES:
        raise PathsError(path, "legacy directory not allowed")
