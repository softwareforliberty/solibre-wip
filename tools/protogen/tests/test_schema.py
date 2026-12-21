from __future__ import annotations

import pytest

from tools.kdlnodes.parse import parse
from tools.protogen.layout import descriptor_count, largest_size
from tools.protogen.model import (
    BoolType,
    EnumType,
    Field,
    IntType,
    ListType,
    MemfdType,
    StringType,
    StructType,
)
from tools.protogen.names import snake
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


# Covers: pinned-folders R18
def test_the_namespace_is_display_unless_the_interface_names_one() -> None:
    assert check(parse(schema(""))).namespace == "display"
    named = 'interface "t" version=1 max-size=64 namespace="pinned-places" {\n'
    named += '  side "a"\n  side "b"\n'

    assert check(parse(schema("", named))).namespace == "pinned-places"


# Covers: pinned-folders R18
@pytest.mark.parametrize("value", ["3", "#true", '"Bad Name"', '"a--b"', '""'])
def test_a_namespace_is_a_name(value: str) -> None:
    head = f'interface "t" version=1 max-size=64 namespace={value} {{\n'
    head += '  side "a"\n  side "b"\n'

    assert problem(schema("", head))[1] in ("malformed node", "invalid name")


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


# Covers: scene-workers R1, R3
def test_an_integer_field_takes_no_of() -> None:
    assert problem(schema(message('field "n" "u8" of="e"'))) == ("n", "malformed node")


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


# Covers: text-editor R9, R10
def test_a_memfd_may_hold_up_to_two_to_the_63_minus_1_bytes() -> None:
    top = 2**63 - 1

    field = first_field(message(f'field "a" "memfd" max={top}'))

    assert (field.min, field.max) == (1, top)
    assert problem(schema(message(f'field "a" "memfd" max={top + 1}'))) == (
        "a",
        "out of range",
    )


# Covers: text-editor R9, R10
def test_an_optional_memfd_may_have_no_bytes() -> None:
    fields = (
        check(
            parse(
                schema(
                    message(
                        'field "a" "memfd" max=9 optional=#true',
                        'field "b" "memfd" min=3 max=9 optional=#true',
                        'field "c" "memfd" max=9 optional=#false',
                    )
                )
            )
        )
        .messages[1]
        .fields
    )

    assert [(f.min, f.max) for f in fields] == [(0, 9), (3, 9), (1, 9)]
    assert [f.type for f in fields] == [
        MemfdType(optional=True),
        MemfdType(optional=True),
        MemfdType(),
    ]


# Covers: text-editor R9, R10
@pytest.mark.parametrize(
    "field",
    [
        'field "f" "u8" optional=#true',
        'field "f" "string" max=4 optional=#true',
        'field "f" "fd" optional=#true',
        'field "f" "memfd" max=4 optional=1',
    ],
)
def test_optional_is_for_a_memfd_and_is_a_bool(field: str) -> None:
    assert problem(schema(message(field))) == ("f", "malformed node")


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
        # `hello` is 5 bytes, and the interface always has it.
        (
            'interface "t" version=1 max-size=4 {\n side "a"\n side "b"\n}\n',
            ("t", "out of range"),
        ),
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


# Covers: scene-workers R2, R3
@pytest.mark.parametrize(
    ("body", "where"),
    [
        # Two names that become one C++ identifier.
        ('enum "a-1b" {\n value "x" 0\n}\nenum "a1b" {\n value "x" 0\n}\n', "a1b"),
        ('enum "e" {\n value "v-2" 0\n value "v2" 1\n}\n', "v2"),
        # A name the generated code declares itself.
        ('enum "memfd" {\n value "x" 0\n}\n', "memfd"),
        ('struct "borrowed-memfd" {\n field "n" "u8"\n}\n', "borrowed-memfd"),
        ('message "message-id" id=1 from="a"\n', "message-id"),
        ('message "wire-reader" id=1 from="a"\n', "wire-reader"),
        ('message "wrap" id=1 from="a"\n', "wrap"),
        ('message "reject" id=1 from="a"\n', "reject"),
        ('message "decode-error" id=1 from="a"\n', "decode-error"),
        ('message "unique-fd" id=1 from="a"\n', "unique-fd"),
        ('message "from-a" id=1 from="a"\n', "from-a"),
        # The `Out` struct of a message with a descriptor.
        (
            'message "m" id=1 from="a" {\n field "f" "fd"\n}\n'
            'message "m-out" id=2 from="a"\n',
            "m-out",
        ),
        (
            'message "m-out" id=2 from="a"\n'
            'message "m" id=1 from="a" {\n field "f" "fd"\n}\n',
            "m-out",
        ),
    ],
)
def test_names_are_unique_as_the_cpp_names_made_from_them(
    body: str, where: str
) -> None:
    assert problem(schema(body)) == (where, "duplicate")


# Covers: scene-workers R2, R3
def test_a_message_without_descriptors_may_have_a_name_ending_in_out() -> None:
    text = schema('message "m" id=1 from="a"\nmessage "m-out" id=2 from="a"\n')

    assert len(check(parse(text)).messages) == 3


# Covers: scene-workers R2, R3
@pytest.mark.parametrize(
    "word",
    [
        "and-eq",
        "or-eq",
        "not-eq",
        "xor-eq",
        "thread-local",
        "co-await",
        "co-return",
        "co-yield",
        "char8-t",
        "char16-t",
        "char32-t",
        "wchar-t",
        "errno",
    ],
)
def test_a_field_named_like_a_cpp_keyword_or_macro_is_written_with_a_suffix(
    word: str,
) -> None:
    assert snake(word) == word.replace("-", "_") + "_"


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

    assert largest_size(target, interface.structs) == 1 + (2 + 2 * 7) + 8 + 1
    assert descriptor_count(target) == 2


STRUCT = 'struct "s" {\n field "n" "u8"\n field "t" "string" max=3\n}\n'


# Covers: toolkit-demo R8
def test_a_message_holds_a_declared_struct_in_place() -> None:
    text = schema(STRUCT + message('field "x" "struct" of="s"'))

    field = check(parse(text)).messages[1].fields[0]

    assert field.type == StructType("s")
    assert (field.min, field.max) == (0, 0)


# Covers: toolkit-demo R8
@pytest.mark.parametrize(
    ("body", "expected"),
    [
        (message('field "x" "struct" of="s"'), ("x", "unknown struct")),
        (message('field "x" "struct"'), ("x", "unknown struct")),
        (
            STRUCT + message('field "x" "struct" of="s" max=3'),
            ("x", "malformed node"),
        ),
        (
            STRUCT + message('field "x" "struct" of="s" default=1'),
            ("x", "malformed node"),
        ),
        # A struct holds no struct, itself or another.
        ('struct "a" {\n field "x" "struct" of="a"\n}\n', ("x", "unknown type")),
        (
            STRUCT + 'struct "b" {\n field "x" "struct" of="s"\n}\n',
            ("x", "unknown type"),
        ),
    ],
)
def test_a_struct_field_names_a_declared_struct_and_no_struct_holds_one(
    body: str, expected: tuple[str, str]
) -> None:
    assert problem(schema(body)) == expected


# Covers: toolkit-demo R8
def test_a_default_is_kept_on_an_integer_a_bool_and_an_enum() -> None:
    text = schema(
        'enum "e" {\n value "x" 0\n value "y-z" 1\n}\n'
        + message(
            'field "a" "i32" default=-1',
            'field "b" "u8" min=2 max=9 default=5',
            'field "c" "bool" default=#true',
            'field "d" "enum" of="e" default="y-z"',
            'field "e" "u16"',
        )
    )

    fields = check(parse(text)).messages[1].fields

    assert [f.default for f in fields] == [-1, 5, True, "y-z", None]
    assert fields[2].type == BoolType()
    assert fields[3].type == EnumType("e")


# Covers: toolkit-demo R8
@pytest.mark.parametrize(
    ("field", "expected"),
    [
        ('field "f" "u8" default=256', ("f", "out of range")),
        ('field "f" "u8" min=2 max=9 default=1', ("f", "out of range")),
        ('field "f" "i32" default=-2147483649', ("f", "out of range")),
        ('field "f" "u8" default="x"', ("f", "malformed node")),
        ('field "f" "u8" default=#true', ("f", "malformed node")),
        ('field "f" "bool" default=1', ("f", "malformed node")),
        ('field "f" "enum" of="e" default=0', ("f", "malformed node")),
        ('field "f" "enum" of="e" default="nope"', ("f", "out of range")),
        ('field "f" "string" max=4 default="x"', ("f", "malformed node")),
        ('field "f" "fd" default=1', ("f", "malformed node")),
    ],
)
def test_a_default_must_suit_its_field(field: str, expected: tuple[str, str]) -> None:
    body = 'enum "e" {\n value "x" 0\n}\n' + message(field)

    assert problem(schema(body)) == expected


# Covers: toolkit-demo R8
def test_a_struct_s_field_takes_a_default_too() -> None:
    text = schema('struct "s" {\n field "n" "u8" default=255\n}\n')

    assert check(parse(text)).structs[0].fields[0].default == 255


# Covers: toolkit-demo R8
def test_a_struct_field_counts_its_fields_in_place() -> None:
    text = schema(STRUCT + message('field "x" "struct" of="s"', 'field "b" "bool"'))
    interface = check(parse(text))

    assert largest_size(interface.messages[1], interface.structs) == 1 + (1 + 2 + 3) + 1
