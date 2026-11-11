"""The plain node a KDL document becomes, and the error for bad KDL."""

from collections.abc import Mapping
from dataclasses import dataclass, field


class KdlInputError(Exception):
    """The text is not valid KDL v2."""


@dataclass(frozen=True)
class RawNode:
    """A KDL node as plain values, with the parser's types stripped.

    `annotated` is true when the node or any of its values has a type
    annotation.
    """

    name: str
    args: tuple[object, ...] = ()
    props: Mapping[str, object] = field(default_factory=dict)
    children: "tuple[RawNode, ...]" = ()
    annotated: bool = False
