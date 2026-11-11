from __future__ import annotations

from collections.abc import Sequence

import pytest

from tools.kdlnodes.nodes import RawNode
from tools.pathgen.tree import (
    PathEntry,
    PathgenError,
    PathsError,
    build_entries,
)


def node(
    kind: str = "dir",
    segment: str = "x",
    node_id: str | None = "x",
    children: Sequence[RawNode] = (),
) -> RawNode:
    props = {} if node_id is None else {"id": node_id}
    return RawNode(kind, (segment,), props, tuple(children))


def message(*nodes: RawNode) -> str:
    with pytest.raises(PathsError) as error:
        build_entries(nodes)
    return str(error.value)


# Covers: filesystem-hierarchy R3
def test_an_empty_tree_has_no_entries() -> None:
    assert build_entries([]) == []


# Covers: filesystem-hierarchy R3, R7
def test_entries_follow_document_order_with_parent_paths() -> None:
    nodes = [
        node(
            segment="apps",
            node_id="apps",
            children=[node("file", "f.img", "apps-f-img")],
        ),
        node(segment="users", node_id="users"),
    ]

    assert build_entries(nodes) == [
        PathEntry("apps", "/apps", None),
        PathEntry("apps-f-img", "/apps/f.img", None),
        PathEntry("users", "/users", None),
    ]


# Covers: filesystem-hierarchy R6, R7
def test_placeholders_become_percent_s_in_the_c_format() -> None:
    nodes = [
        node(
            segment="library",
            node_id="library",
            children=[
                node("dir", "{bundle}", "library-bundle"),
                node("file", "{app-name}-{abi-major}.so", "library-lib-so"),
            ],
        )
    ]

    entries = build_entries(nodes)

    assert [(e.path, e.c_format) for e in entries] == [
        ("/library", None),
        ("/library/{bundle}", "/library/%s"),
        ("/library/{app-name}-{abi-major}.so", "/library/%s-%s.so"),
    ]


# Covers: filesystem-hierarchy R7
def test_a_legacy_name_is_allowed_below_the_top_level() -> None:
    nodes = [node(segment="x", children=[node("dir", "etc", "x-etc")])]

    assert [e.path for e in build_entries(nodes)] == ["/x", "/x/etc"]


# Covers: filesystem-hierarchy R7
def test_path_errors_are_pathgen_errors() -> None:
    assert issubclass(PathsError, PathgenError)


# Covers: filesystem-hierarchy R7
@pytest.mark.parametrize(
    "bad",
    [
        RawNode("link", ("x",), {"id": "x"}),
        RawNode("dir", (), {"id": "x"}),
        RawNode("dir", (1,), {"id": "x"}),
    ],
    ids=["not-dir-or-file", "missing-argument", "non-string-argument"],
)
def test_malformed_node_without_a_segment_reports_the_parent(
    bad: RawNode,
) -> None:
    assert message(bad) == "/: malformed node"
    assert message(node(children=[bad])) == "/x: malformed node"


# Covers: filesystem-hierarchy R7
@pytest.mark.parametrize(
    "bad",
    [
        RawNode("dir", ("apps", "extra"), {"id": "apps"}),
        RawNode("dir", ("apps",), {"id": "apps", "mode": "x"}),
        RawNode("dir", ("apps",), {"mode": "x"}),
        RawNode("dir", ("apps",), {"id": "apps"}, annotated=True),
        RawNode(
            "file",
            ("apps",),
            {"id": "apps"},
            (node(),),
        ),
    ],
    ids=[
        "extra-argument",
        "other-property",
        "other-property-without-id",
        "type-annotation",
        "file-with-children",
    ],
)
def test_malformed_node_with_a_segment_reports_its_own_path(
    bad: RawNode,
) -> None:
    assert message(bad) == "/apps: malformed node"


# Covers: filesystem-hierarchy R7
def test_a_nested_malformed_node_reports_its_own_joined_path() -> None:
    bad = RawNode("file", ("f.img", "extra"), {"id": "f"})

    assert message(node(segment="apps", node_id="apps", children=[bad])) == (
        "/apps/f.img: malformed node"
    )


# Covers: filesystem-hierarchy R7
def test_a_type_annotation_does_not_hide_the_usable_segment() -> None:
    bad = RawNode("dir", ("apps",), {"id": "apps"}, annotated=True)

    assert message(bad) == "/apps: malformed node"


# Covers: filesystem-hierarchy R7
def test_missing_id() -> None:
    assert message(node(node_id=None)) == "/x: missing id"


# Covers: filesystem-hierarchy R7
@pytest.mark.parametrize(
    "bad_id",
    ["X", "1a", "a--b", "a-", "root", "a-fmt", ""],
)
def test_invalid_id(bad_id: str) -> None:
    assert message(node(node_id=bad_id)) == f"/x: invalid id '{bad_id}'"


# Covers: filesystem-hierarchy R7
def test_an_id_that_is_not_a_string_is_invalid() -> None:
    bad = RawNode("dir", ("x",), {"id": 1})

    assert message(bad) == "/x: invalid id '1'"


# Covers: filesystem-hierarchy R7
def test_duplicate_id() -> None:
    assert message(node(), node(segment="y")) == "/y: duplicate id 'x'"


# Covers: filesystem-hierarchy R7
def test_duplicate_id_across_levels() -> None:
    nested = node(children=[node("dir", "y", "x")])

    assert message(nested) == "/x/y: duplicate id 'x'"


# Covers: filesystem-hierarchy R7
def test_a_segment_declared_twice_is_reported_on_the_later_sibling() -> None:
    assert message(node(), node(node_id="y")) == "/x: declared twice"


# Covers: filesystem-hierarchy R7
@pytest.mark.parametrize(
    "segment",
    ["Bad", "a_b", "-a", "a-", "a.b.c", "a b", "a/b", "{bundle}{", "{a,b}", ""],
)
def test_name_breaks_the_naming_rule(segment: str) -> None:
    assert message(node(segment=segment)) == (
        f"/{segment}: name breaks the naming rule"
    )


# Covers: filesystem-hierarchy R7
def test_unknown_placeholder() -> None:
    assert message(node(segment="{nope}")) == ("/{nope}: unknown placeholder '{nope}'")


# Covers: filesystem-hierarchy R7
def test_every_placeholder_in_the_set_is_known() -> None:
    names = [
        "app-name",
        "bundle",
        "abi-major",
        "host-bundle",
        "edition-id",
        "user",
        "volume",
    ]
    nodes = [node(segment=f"{{{n}}}", node_id=f"p-{n}") for n in names]

    assert len(build_entries(nodes)) == len(names)


# Covers: filesystem-hierarchy R7
@pytest.mark.parametrize(
    "legacy",
    [
        "etc", "bin", "usr", "lib", "lib64", "sbin", "dev", "proc", "sys",
        "tmp", "var", "run", "home", "root", "mnt", "media", "opt", "srv",
        "boot",
    ],
)  # fmt: skip
def test_top_level_legacy_directory(legacy: str) -> None:
    assert message(node(segment=legacy, node_id="legacy-x")) == (
        f"/{legacy}: legacy directory not allowed"
    )


# Covers: filesystem-hierarchy R7
def test_the_first_offending_node_in_document_order_is_reported() -> None:
    first = node(segment="a", node_id="a", children=[node("dir", "B", "b")])
    later = node(segment="c", node_id=None)

    assert message(first, later) == "/a/B: name breaks the naming rule"


# Covers: filesystem-hierarchy R7
def test_a_nodes_children_are_checked_before_its_later_siblings() -> None:
    first = node(segment="a", node_id="a", children=[node("dir", "B", "b")])
    later = node(segment="C", node_id="c")

    assert message(first, later) == "/a/B: name breaks the naming rule"


# Covers: filesystem-hierarchy R7
def test_a_node_reports_the_first_table_row_it_breaks() -> None:
    assert message(node(segment="Bad", node_id=None)) == "/Bad: missing id"
    assert message(node(segment="Bad", node_id="X")) == "/Bad: invalid id 'X'"
    assert message(node(), node(segment="Bad", node_id="x")) == (
        "/Bad: duplicate id 'x'"
    )
    assert message(node(), node(node_id="y", segment="x")) == ("/x: declared twice")
    assert message(node(segment="{nope}Bad")) == (
        "/{nope}Bad: name breaks the naming rule"
    )
    assert message(node(segment="etc", node_id="a-fmt")) == ("/etc: invalid id 'a-fmt'")
