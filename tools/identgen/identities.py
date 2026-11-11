"""Validate the identities and render the C header. Pure logic."""

import re
from collections.abc import Sequence
from dataclasses import dataclass

from tools.kdlnodes.nodes import RawNode

_NAME = re.compile(r"[a-z][a-z0-9]*(-[a-z0-9]+)*")
_FIRST_ID = 100
_LAST_ID = 999


class IdentityError(Exception):
    """A node of identities.kdl breaks a rule."""


@dataclass(frozen=True)
class Identity:
    """One identity: a name, a uid and a gid."""

    name: str
    uid: int
    gid: int


def check(nodes: Sequence[RawNode]) -> list[Identity]:
    """Check the nodes in file order and return an identity per node.

    Raises:
        IdentityError: At the first node that breaks a rule, naming the
            first rule it breaks.
    """
    identities: list[Identity] = []
    for place, node in enumerate(nodes, start=1):
        problem = _problem(node, identities)
        if problem is not None:
            raise IdentityError(f"{_label(node, place)}: {problem}")
        identities.append(
            Identity(str(node.args[0]), _id(node, "uid"), _id(node, "gid"))
        )
    return identities


def render_header(source: str, identities: Sequence[Identity]) -> str:
    """Return the C header for the identities, in the order given."""
    lines = [
        f"/* Generated from {source}. Do not edit. */",
        "#ifndef SOLIBRE_IDENTITIES_H",
        "#define SOLIBRE_IDENTITIES_H",
        "",
    ]
    for identity in identities:
        macro = identity.name.upper().replace("-", "_")
        lines.append(f"#define SOLIBRE_IDENTITY_{macro}_UID {identity.uid}")
        lines.append(f"#define SOLIBRE_IDENTITY_{macro}_GID {identity.gid}")
    lines += ["", "#endif /* SOLIBRE_IDENTITIES_H */", ""]
    return "\n".join(lines)


def _id(node: RawNode, key: str) -> int:
    return int(str(node.props[key]))


def _label(node: RawNode, place: int) -> str:
    if node.args and isinstance(node.args[0], str):
        return node.args[0]
    return f"node {place}"


def _in_range(value: object) -> bool:
    return (
        isinstance(value, int)
        and not isinstance(value, bool)
        and _FIRST_ID <= value <= _LAST_ID
    )


def _malformed(node: RawNode) -> bool:
    return (
        node.name != "identity"
        or len(node.args) != 1
        or not isinstance(node.args[0], str)
        or not set(node.props) <= {"uid", "gid"}
        or bool(node.children)
        or node.annotated
    )


def _problem(node: RawNode, earlier: Sequence[Identity]) -> str | None:
    """Return the printed problem of the first row the node breaks."""
    if _malformed(node):
        return "malformed identity"
    if "uid" not in node.props:
        return "missing uid"
    if "gid" not in node.props:
        return "missing gid"
    name, uid, gid = str(node.args[0]), node.props["uid"], node.props["gid"]
    problems = (
        ("invalid name", not _NAME.fullmatch(name)),
        ("uid out of range", not _in_range(uid)),
        ("gid out of range", not _in_range(gid)),
        ("duplicate name", any(i.name == name for i in earlier)),
        (f"duplicate uid {uid}", any(i.uid == uid for i in earlier)),
        (f"duplicate gid {gid}", any(i.gid == gid for i in earlier)),
    )
    return next((text for text, broken in problems if broken), None)
