from __future__ import annotations

import pytest

from tools.kdlnodes.parse import parse
from tools.protogen.layout import descriptor_count, largest_size
from tools.protogen.model import Field, IntType, ListType, MemfdType, StringType
from tools.protogen.schema import SchemaError, check

HEAD = 'interface "t" version=1 max-size=64 {\n  side "a"\n  side "b"\n'


def schema(body: str, head: str = HEAD) -> str:
    return f"{head}{body}}}\n"


def message(*fields: str, name: str = "m") -> str:
    lines = "".join(f" {field}\n" for field in fields)
    return f'message "{name}" id=1 from="a" {{\n{lines}}}\n'


def problem(text: str) -> tuple[str, str]:
    with pytest.raises(SchemaError) as caught:
        check(parse(text))
    return caught.value.where, caught.value.problem


def first_field(body: str) -> Field:
    return check(parse(schema(body))).messages[1].fields[0]


# Covers: scene-workers R1, R3
def test_a_good_schema_gains_hello() -> None:
    text = schema(
        'enum "e" {\n value "x" 0\n}\n'
        'struct "s" {\n field "n" "u8"\n}\n'
        + message(
            'field "l" "list" of="s" max=2',
            'field "f" "memfd" max=9',
            'field "k" "enum" of="e"',
        )
    )

    interface = check(parse(text))

    assert [m.name for m in interface.messages] == ["hello", "m"]
    assert interface.messages[0].id == 0
    assert interface.messages[0].sender is None
    assert interface.messages[1].fields[0].type == ListType("s")
    assert interface.sides == ("a", "b")
    assert interface.max_size == 64


# Covers: scene-workers R1
def test_integers_default_to_their_full_range() -> None:
    field = first_field(message('field "n" "i32"'))

    assert field.type == IntType("i32")
    assert (field.min, field.max) == (-(2**31), 2**31 - 1)


# Covers: scene-workers R1
def test_strings_and_lists_take_a_min_that_defaults_to_zero() -> None:
    text = schema(
        'struct "s" {\n field "n" "u8"\n}\n'
        + message(
            'field "a" "string" max=9',
            'field "b" "string" min=2 max=9',
            'field "c" "list" of="s" max=3',
            'field "d" "list" of="s" min=1 max=3',
        )
    )

    fields = check(parse(text)).messages[1].fields

    assert [(f.min, f.max) for f in fields] == [(0, 9), (2, 9), (0, 3), (1, 3)]
    assert fields[0].type == StringType()


# Covers: scene-workers R1, R4
def test_a_memfd_takes_a_min_that_defaults_to_one() -> None:
    fields = (
        check(
            parse(
                schema(
                    message('field "a" "memfd" max=9', 'field "b" "memfd" min=4 max=9')
                )
            )
        )
        .messages[1]
        .fields
    )

    assert [(f.min, f.max) for f in fields] == [(1, 9), (4, 9)]
    assert fields[0].type == MemfdType()


# Covers: scene-workers R3
@pytest.mark.parametrize(
    ("body", "expected"),
    [
        ('thing "x"\n', ("node 3", "malformed node")),
        ('message "m" id="1" from="a"\n', ("m", "malformed node")),
        (message('field "n"'), ("m", "malformed node")),
        ('message "M" id=1 from="a"\n', ("M", "invalid name")),
        (message('field "F" "u8"'), ("F", "invalid name")),
        ('message "m" id=1 from="a"\nmessage "m" id=2 from="a"\n', ("m", "duplicate")),
        ('message "m" id=1 from="a"\nmessage "n" id=1 from="a"\n', ("n", "duplicate")),
        ('message "hello" id=1 from="a"\n', ("hello", "duplicate")),
        (message('field "f" "u8"', 'field "f" "u8"'), ("f", "duplicate")),
        ('enum "e" {\n value "x" 0\n value "x" 1\n}\n', ("x", "duplicate")),
        ('enum "e" {\n value "x" 0\n value "y" 0\n}\n', ("y", "duplicate")),
        (message('field "f" "float"'), ("f", "unknown type")),
        ('struct "s" {\n field "f" "fd"\n}\n', ("f", "unknown type")),
        ('struct "s" {\n field "f" "memfd" max=4\n}\n', ("f", "unknown type")),
        (message('field "f" "enum" of="e"'), ("f", "unknown enum")),
        (message('field "f" "list" of="s" max=1'), ("f", "unknown struct")),
        ('message "m" id=1 from="z"\n', ("m", "unknown side")),
        (message('field "f" "string"'), ("f", "missing max")),
        (message('field "f" "memfd"'), ("f", "missing max")),
        (message('field "f" "list" of="s"'), ("f", "unknown struct")),
        ('message "m" id=256 from="a"\n', ("m", "out of range")),
        ('message "m" id=0 from="a"\n', ("m", "out of range")),
        ('enum "e" {\n value "x" 256\n}\n', ("x", "out of range")),
        ('enum "e" {\n}\n', ("e", "out of range")),
        (message('field "f" "u8" min=5 max=4'), ("f", "out of range")),
        (message('field "f" "u8" max=256'), ("f", "out of range")),
        (message('field "f" "string" max=65536'), ("f", "out of range")),
        (message('field "f" "string" min=5 max=4'), ("f", "out of range")),
        (message('field "f" "memfd" min=0 max=4'), ("f", "out of range")),
        (message('field "f" "memfd" min=5 max=4'), ("f", "out of range")),
        (
            message(*(f'field "f{n}" "fd"' for n in range(5))),
            ("m", "too many descriptors"),
        ),
        (message('field "f" "string" max=64'), ("m", "too large")),
    ],
)
def test_each_broken_rule_names_where_and_problem(
    body: str, expected: tuple[str, str]
) -> None:
    assert problem(schema(body)) == expected


# Covers: scene-workers R3
@pytest.mark.parametrize(
    ("text", "expected"),
    [
        ('a "b"\n', ("node 1", "malformed node")),
        ("", ("node 0", "malformed node")),
        ('interface "t" max-size=9 {\n}\n', ("t", "malformed node")),
        (
            'interface "t" version=1 max-size=9 {\n side "a"\n}\n',
            ("t", "malformed node"),
        ),
        ('interface "T" version=1 max-size=9\n', ("T", "invalid name")),
        ('interface "t" version=0 max-size=9\n', ("t", "out of range")),
        (
            'interface "t" version=1 max-size=9 {\n side "a"\n side "a"\n}\n',
            ("a", "duplicate"),
        ),
    ],
)
def test_the_interface_node_is_checked(text: str, expected: tuple[str, str]) -> None:
    assert problem(text) == expected


# Covers: scene-workers R3
@pytest.mark.parametrize(
    "body",
    [
        'enum "x" {\n value "v" 0\n}\nmessage "x" id=1 from="a"\n',
        'enum "x" {\n value "v" 0\n}\nstruct "x" {\n field "n" "u8"\n}\n',
        'struct "x" {\n field "n" "u8"\n}\nmessage "x" id=1 from="a"\n',
        'struct "x" {\n field "n" "u8"\n}\nstruct "x" {\n field "n" "u8"\n}\n',
    ],
)
def test_enums_structs_and_messages_share_one_name_space(body: str) -> None:
    assert problem(schema(body)) == ("x", "duplicate")


# Covers: scene-workers R3
def test_a_name_may_repeat_in_another_parent() -> None:
    text = schema(
        'enum "e" {\n value "x" 0\n}\nenum "f" {\n value "x" 0\n}\n'
        + message('field "n" "u8"', name="m")
        + 'message "o" id=2 from="a" {\n field "n" "u8"\n}\n'
    )

    assert len(check(parse(text)).messages) == 3


# Covers: scene-workers R3
def test_sizes_count_the_id_byte_the_lists_and_the_descriptors() -> None:
    text = schema(
        'struct "s" {\n field "n" "u16"\n field "t" "string" max=3\n}\n'
        + message(
            'field "l" "list" of="s" max=2',
            'field "f" "fd"',
            'field "p" "memfd" max=9',
            'field "b" "bool"',
        )
    )
    interface = check(parse(text))
    target = interface.messages[1]

    assert largest_size(target, interface.structs) == 1 + (2 + 2 * 7) + 4 + 1
    assert descriptor_count(target) == 2
