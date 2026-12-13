from __future__ import annotations

from pathlib import Path

import ckdl
import pytest

from tools.kdlnodes.nodes import KdlInputError, RawNode
from tools.kdlnodes.parse import parse

ROOT = Path(__file__).resolve().parents[3]


# Covers: filesystem-hierarchy R1, R7
def test_the_init_manifest_is_valid_kdl_with_no_nodes() -> None:
    text = (ROOT / "src" / "commands" / "org.solibre.init" / "manifest.kdl").read_text(
        encoding="utf-8"
    )

    assert parse(text) == ()


# Covers: filesystem-hierarchy R7
def test_a_document_of_comments_has_no_nodes() -> None:
    assert parse("// nothing here\n/* or here */\n") == ()


# Covers: filesystem-hierarchy R7
def test_nodes_become_raw_nodes_in_document_order() -> None:
    text = 'dir "apps" id="apps" {\n  file "f.img" id="apps-f-img"\n}\ndir "u"\n'

    assert parse(text) == (
        RawNode(
            "dir",
            ("apps",),
            {"id": "apps"},
            (RawNode("file", ("f.img",), {"id": "apps-f-img"}),),
        ),
        RawNode("dir", ("u",)),
    )


# Covers: filesystem-hierarchy R7
def test_values_keep_their_python_types() -> None:
    (node,) = parse('n "s" 1 #true #null k=2')

    assert node.args == ("s", 1, True, None)
    assert dict(node.props) == {"k": 2}


# Covers: filesystem-hierarchy R7
def test_the_text_is_parsed_as_kdl_v2() -> None:
    (node,) = parse("n #true")

    assert node.args == (True,)


# Covers: filesystem-hierarchy R7
@pytest.mark.parametrize(
    "text",
    ['(t)dir "x"', 'dir (t)"x"', 'dir "x" id=(t)"y"', 'dir "a" "b" (t)1'],
    ids=["node", "argument", "property", "later-argument"],
)
def test_a_type_annotation_marks_the_node(text: str) -> None:
    (node,) = parse(text)

    assert node.annotated


# Covers: filesystem-hierarchy R7
def test_a_node_without_annotations_is_not_marked() -> None:
    (node,) = parse('dir "x" id="y"')

    assert not node.annotated


# Covers: filesystem-hierarchy R7
def test_annotations_are_tracked_per_node() -> None:
    first, second = parse('dir "a"\n(t)dir "b"\n')

    assert (first.annotated, second.annotated) == (False, True)


# Covers: filesystem-hierarchy R7
def test_a_child_with_an_annotation_does_not_mark_its_parent() -> None:
    (node,) = parse('dir "a" {\n  (t)dir "b"\n}\n')

    assert not node.annotated
    assert node.children[0].annotated


# Covers: filesystem-hierarchy R7
def test_invalid_kdl_raises_with_the_parsers_message() -> None:
    with pytest.raises(ckdl.ParseError) as parser:
        ckdl.parse("a=", version=2)

    with pytest.raises(KdlInputError) as error:
        parse("a=")

    assert str(error.value) == str(parser.value)


# Covers: filesystem-hierarchy R7
def test_kdl_v1_text_is_refused() -> None:
    with pytest.raises(KdlInputError):
        parse("n true")
