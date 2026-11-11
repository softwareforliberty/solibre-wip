from __future__ import annotations

import pytest

from tools.identgen.identities import Identity, IdentityError, check, render_header
from tools.kdlnodes.nodes import RawNode


def ident(*args: object, **props: object) -> RawNode:
    return RawNode("identity", args, props)


GOOD = ident("display", uid=100, gid=100)


def message_of(*nodes: RawNode) -> str:
    with pytest.raises(IdentityError) as error:
        check(nodes)
    return str(error.value)


# Covers: process-identities R3
@pytest.mark.parametrize(
    ("node", "message"),
    [
        (RawNode("user", ("a",), {"uid": 100, "gid": 100}), "a: malformed identity"),
        (ident(uid=100, gid=100), "node 1: malformed identity"),
        (ident(7, uid=100, gid=100), "node 1: malformed identity"),
        (ident("a", "b", uid=100, gid=100), "a: malformed identity"),
        (ident("a", uid=100, gid=100, x=1), "a: malformed identity"),
        (RawNode("identity", ("a",), {}, (RawNode("x"),)), "a: malformed identity"),
        (RawNode("identity", ("a",), {}, annotated=True), "a: malformed identity"),
        (ident("a", gid=100), "a: missing uid"),
        (ident("a", uid=100), "a: missing gid"),
        (ident("Bad", uid=100, gid=100), "Bad: invalid name"),
        (ident("a--b", uid=100, gid=100), "a--b: invalid name"),
        (ident("", uid=100, gid=100), ": invalid name"),
        (ident("a", uid=99, gid=100), "a: uid out of range"),
        (ident("a", uid=1000, gid=100), "a: uid out of range"),
        (ident("a", uid="100", gid=100), "a: uid out of range"),
        (ident("a", uid=True, gid=100), "a: uid out of range"),
        (ident("a", uid=100.0, gid=100), "a: uid out of range"),
        (ident("a", uid=100, gid=99), "a: gid out of range"),
        (ident("a", uid=100, gid=1000), "a: gid out of range"),
        (ident("a", uid=100, gid=True), "a: gid out of range"),
    ],
)
def test_a_node_breaking_a_row_is_reported(node: RawNode, message: str) -> None:
    assert message_of(node) == message


# Covers: process-identities R3
@pytest.mark.parametrize("value", [100, 999])
def test_the_ends_of_the_id_range_are_valid(value: int) -> None:
    assert check([ident("a", uid=value, gid=value)]) == [Identity("a", value, value)]


# Covers: process-identities R3
@pytest.mark.parametrize(
    ("second", "message"),
    [
        (ident("display", uid=101, gid=101), "display: duplicate name"),
        (ident("b", uid=100, gid=101), "b: duplicate uid 100"),
        (ident("b", uid=101, gid=100), "b: duplicate gid 100"),
    ],
)
def test_a_repeat_of_an_earlier_node_is_reported(second: RawNode, message: str) -> None:
    assert message_of(GOOD, second) == message


# Covers: process-identities R3
def test_only_the_first_offender_is_reported() -> None:
    assert (
        message_of(GOOD, ident("b", uid=5, gid=5), ident("c", gid=1))
        == "b: uid out of range"
    )


# Covers: process-identities R3
def test_a_node_without_a_string_name_is_labelled_by_its_place() -> None:
    assert message_of(GOOD, ident(3, uid=101, gid=101)) == "node 2: malformed identity"


# Covers: process-identities R3
@pytest.mark.parametrize(
    ("node", "message"),
    [
        (ident("a", uid=100, gid=100, x=1, y=2), "a: malformed identity"),
        (ident("Bad", uid=5, gid=100), "Bad: invalid name"),
        (ident("Bad", gid=100), "Bad: missing uid"),
        (ident("b", uid=5, gid=100), "b: uid out of range"),
        (ident("b", uid=101, gid=5), "b: gid out of range"),
        (ident("display", uid=100, gid=5), "display: gid out of range"),
        (ident("display", uid=5, gid=100), "display: uid out of range"),
        (ident("display", uid=100, gid=100), "display: duplicate name"),
        (ident("b", uid=100, gid=100), "b: duplicate uid 100"),
    ],
)
def test_a_node_breaking_two_rows_gives_the_earlier_one(
    node: RawNode, message: str
) -> None:
    assert message_of(GOOD, node) == message


# Covers: process-identities R1
def test_valid_nodes_become_identities_in_order() -> None:
    nodes = [GOOD, ident("display-worker", uid=101, gid=102)]

    assert check(nodes) == [
        Identity("display", 100, 100),
        Identity("display-worker", 101, 102),
    ]


# Covers: process-identities R3
def test_no_nodes_give_no_identities() -> None:
    assert check([]) == []


# Covers: process-identities R2
def test_the_header_defines_each_identity_in_order() -> None:
    text = render_header(
        "config/identities.kdl",
        [Identity("display", 100, 100), Identity("display-worker", 101, 102)],
    )

    assert text == (
        "/* Generated from config/identities.kdl. Do not edit. */\n"
        "#ifndef SOLIBRE_IDENTITIES_H\n"
        "#define SOLIBRE_IDENTITIES_H\n"
        "\n"
        "#define SOLIBRE_IDENTITY_DISPLAY_UID 100\n"
        "#define SOLIBRE_IDENTITY_DISPLAY_GID 100\n"
        "#define SOLIBRE_IDENTITY_DISPLAY_WORKER_UID 101\n"
        "#define SOLIBRE_IDENTITY_DISPLAY_WORKER_GID 102\n"
        "\n"
        "#endif /* SOLIBRE_IDENTITIES_H */\n"
    )


# Covers: process-identities R2
def test_the_header_names_the_input_it_is_given() -> None:
    first_line = render_header("elsewhere/ids.kdl", []).splitlines()[0]

    assert first_line == "/* Generated from elsewhere/ids.kdl. Do not edit. */"
