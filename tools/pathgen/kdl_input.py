"""Edge: parses KDL v2 text into raw nodes. The only KDL library import."""

from __future__ import annotations

from collections.abc import Iterable

import ckdl

from .tree import PathgenError, RawNode


class KdlInputError(PathgenError):
    """The text is not valid KDL v2."""


def parse(text: str) -> tuple[RawNode, ...]:
    """Parses KDL v2 text into the top-level nodes it holds.

    Raises:
        KdlInputError: With the parser's message, when the text is invalid.
    """
    try:
        document = ckdl.parse(text, version=2)
    except ckdl.ParseError as error:
        raise KdlInputError(str(error)) from error
    return tuple(_convert(node) for node in document.nodes)


def _convert(node: ckdl.Node) -> RawNode:
    args = [_plain(value) for value in node.args]
    props = {key: _plain(value) for key, value in node.properties.items()}
    values: Iterable[object] = [*node.args, *node.properties.values()]
    annotated = node.type_annotation is not None or any(
        isinstance(value, ckdl.Value) and value.type_annotation is not None
        for value in values
    )
    children = tuple(_convert(child) for child in node.children)
    return RawNode(node.name, tuple(args), props, children, annotated)


def _plain(value: object) -> object:
    return value.value if isinstance(value, ckdl.Value) else value
