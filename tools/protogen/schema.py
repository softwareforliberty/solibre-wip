"""Check a schema's nodes against the rules and build the `Interface`."""

import re
from collections.abc import Callable, Sequence
from dataclasses import dataclass, field
from typing import cast

from tools.kdlnodes.nodes import RawNode
from tools.protogen import layout
from tools.protogen.model import (
    INTEGER_BITS,
    BoolType,
    Enum,
    EnumType,
    FdType,
    Field,
    FieldType,
    Interface,
    IntType,
    ListType,
    MemfdType,
    Message,
    StringType,
    Struct,
    StructType,
)
from tools.protogen.names import RESERVED, camel

_NAME = re.compile(r"[a-z][a-z0-9]*(-[a-z0-9]+)*")
_MAX_DESCRIPTORS = 4
_SCALARS = ("bool", "string", "list", "struct", "fd", "memfd", "enum")
_U16_MAX = 0xFFFF
_I64_MAX = (1 << 63) - 1
_HELLO = Message(
    "hello",
    0,
    None,
    (
        Field("min-version", IntType("u16"), 0, _U16_MAX),
        Field("max-version", IntType("u16"), 0, _U16_MAX),
    ),
)


class SchemaError(Exception):
    """A node of the schema breaks a rule."""

    def __init__(self, where: str, problem: str) -> None:
        """Record the offending name (or `node <n>`) and the problem."""
        super().__init__(f"{where}: {problem}")
        self.where = where
        self.problem = problem


@dataclass
class _Parts:
    """What the interface's children have given so far."""

    max_size: int
    sides: list[str] = field(default_factory=list)
    enums: dict[str, Enum] = field(default_factory=dict)
    structs: dict[str, Struct] = field(default_factory=dict)
    messages: dict[str, Message] = field(default_factory=lambda: {"hello": _HELLO})
    # Enums, structs and messages become C++ types in one namespace.
    taken: dict[str, str] = field(default_factory=lambda: {"Hello": "message"})


def check(nodes: Sequence[RawNode]) -> Interface:
    """Check the nodes in order and return the interface, `hello` added.

    Raises:
        SchemaError: At the first node that breaks a rule.
    """
    top, name, version, max_size = _head(nodes)
    namespace = _namespace(top, name)
    parts = _Parts(max_size)
    for index, node in enumerate(top.children, 1):
        _add(parts, node, f"node {index}")
    if len(parts.sides) != 2:
        raise SchemaError(name, "malformed node")
    return Interface(
        name,
        version,
        max_size,
        (parts.sides[0], parts.sides[1]),
        tuple(parts.enums.values()),
        tuple(parts.structs.values()),
        tuple(parts.messages.values()),
        namespace,
    )


def _head(nodes: Sequence[RawNode]) -> tuple[RawNode, str, int, int]:
    """Return the `interface` node, its name, version and largest message."""
    if len(nodes) != 1 or nodes[0].name != "interface":
        raise SchemaError("node 1" if nodes else "node 0", "malformed node")
    top = nodes[0]
    name = _name_arg(top, "node 1")
    _only_props(top, ("version", "max-size", "namespace"), name)
    version = _int_prop(top, "version", name)
    max_size = _int_prop(top, "max-size", name)
    if not 1 <= version <= _U16_MAX or max_size < layout.largest_size(_HELLO, ()):
        raise SchemaError(name, "out of range")
    return top, name, version, max_size


def _namespace(top: RawNode, where: str) -> str:
    """The namespace the codec goes in, `display` unless the interface names one."""
    if "namespace" not in top.props:
        return "display"
    return _valid_name(top.props["namespace"], where)


def _add(parts: _Parts, node: RawNode, where: str) -> None:
    """Add one child of the interface: both sides first, then the rest."""
    if node.name == "side":
        if len(parts.sides) == 2 or len(parts.taken) > 1:
            raise SchemaError(where, "malformed node")
        parts.sides.append(_side(node, where, parts.sides))
    elif len(parts.sides) != 2:
        raise SchemaError(where, "malformed node")
    elif node.name == "enum":
        item = _enum(node, where, parts.taken, parts.sides)
        parts.enums[item.name] = item
    elif node.name == "struct":
        struct = _struct(node, where, parts.taken, parts.enums, parts.sides)
        parts.structs[struct.name] = struct
    elif node.name == "message":
        message = _message(
            node, where, parts.taken, parts.enums, parts.structs, parts.sides
        )
        _check_message(message, parts.messages, parts.structs, parts.max_size)
        if layout.descriptor_count(message):
            _claim(parts.taken, f"{message.name}-out", parts.sides)
        parts.messages[message.name] = message
    else:
        raise SchemaError(where, "malformed node")


def _check_message(
    message: Message,
    messages: dict[str, Message],
    structs: dict[str, Struct],
    max_size: int,
) -> None:
    if layout.descriptor_count(message) > _MAX_DESCRIPTORS:
        raise SchemaError(message.name, "too many descriptors")
    if layout.largest_size(message, structs.values()) > max_size:
        raise SchemaError(message.name, "too large")
    if any(other.id == message.id for other in messages.values()):
        raise SchemaError(message.name, "duplicate")


def _name_arg(node: RawNode, where: str) -> str:
    if len(node.args) != 1 or node.annotated:
        raise SchemaError(where, "malformed node")
    return _valid_name(node.args[0], where)


def _valid_name(value: object, where: str) -> str:
    if not isinstance(value, str):
        raise SchemaError(where, "malformed node")
    if not _NAME.fullmatch(value):
        raise SchemaError(value, "invalid name")
    return value


def _only_props(node: RawNode, allowed: Sequence[str], where: str) -> None:
    if any(key not in allowed for key in node.props):
        raise SchemaError(where, "malformed node")


def _int_prop(node: RawNode, key: str, where: str) -> int:
    value = node.props.get(key)
    if isinstance(value, bool) or not isinstance(value, int):
        raise SchemaError(where, "malformed node")
    return value


def _claim(
    taken: dict[str, str], name: str, sides: Sequence[str], kind: str = "type"
) -> None:
    # Enums, structs and messages become C++ types in one namespace, under
    # the spelling `camel` gives them, beside the names the generated code
    # declares itself.
    spelled = camel(name)
    if spelled in taken or spelled in RESERVED or spelled in _from_sides(sides):
        raise SchemaError(name, "duplicate")
    taken[spelled] = kind


def _from_sides(sides: Sequence[str]) -> set[str]:
    """The `From<Side>` variants the generated code declares."""
    return {f"From{camel(side)}" for side in sides}


def _side(node: RawNode, where: str, sides: list[str]) -> str:
    name = _name_arg(node, where)
    if node.props or node.children:
        raise SchemaError(where, "malformed node")
    if name in sides:
        raise SchemaError(name, "duplicate")
    return name


def _enum(
    node: RawNode, where: str, taken: dict[str, str], sides: Sequence[str]
) -> Enum:
    name = _name_arg(node, where)
    _only_props(node, (), name)
    _claim(taken, name, sides, "enum")
    values: list[tuple[str, int]] = []
    for child in node.children:
        label, number = _enum_value(child, name)
        if any(camel(label) == camel(seen) or number == n for seen, n in values):
            raise SchemaError(label, "duplicate")
        if not 0 <= number <= 255:
            raise SchemaError(label, "out of range")
        values.append((label, number))
    if not 1 <= len(values) <= 256:
        raise SchemaError(name, "out of range")
    return Enum(name, tuple(values))


def _enum_value(child: RawNode, name: str) -> tuple[str, int]:
    if child.name != "value" or len(child.args) != 2 or child.annotated:
        raise SchemaError(name, "malformed node")
    label = _valid_name(child.args[0], name)
    number = child.args[1]
    if isinstance(number, bool) or not isinstance(number, int):
        raise SchemaError(name, "malformed node")
    if child.props or child.children:
        raise SchemaError(name, "malformed node")
    return label, number


def _struct(
    node: RawNode,
    where: str,
    taken: dict[str, str],
    enums: dict[str, Enum],
    sides: Sequence[str],
) -> Struct:
    name = _name_arg(node, where)
    _only_props(node, (), name)
    _claim(taken, name, sides, "struct")
    return Struct(name, _fields(node, enums, {}, in_struct=True))


def _message(
    node: RawNode,
    where: str,
    taken: dict[str, str],
    enums: dict[str, Enum],
    structs: dict[str, Struct],
    sides: list[str],
) -> Message:
    name = _name_arg(node, where)
    _only_props(node, ("id", "from"), name)
    _claim(taken, name, sides, "message")
    number = _int_prop(node, "id", name)
    sender = node.props.get("from")
    if not isinstance(sender, str):
        raise SchemaError(name, "malformed node")
    if sender not in sides:
        raise SchemaError(name, "unknown side")
    if not 1 <= number <= 255:
        raise SchemaError(name, "out of range")
    return Message(name, number, sender, _fields(node, enums, structs, False))


def _fields(
    node: RawNode,
    enums: dict[str, Enum],
    structs: dict[str, Struct],
    in_struct: bool,
) -> tuple[Field, ...]:
    where = node.args[0] if node.args and isinstance(node.args[0], str) else ""
    fields: list[Field] = []
    for child in node.children:
        if child.name != "field" or child.children or len(child.args) != 2:
            raise SchemaError(str(where), "malformed node")
        field = _field(child, enums, structs, in_struct)
        if any(field.name == other.name for other in fields):
            raise SchemaError(field.name, "duplicate")
        fields.append(field)
    return tuple(fields)


def _check_optional(node: RawNode, kind: str, name: str) -> None:
    """Refuse an `optional` property on any field but a memfd, or a non-bool."""
    if "optional" in node.props and (
        kind != "memfd" or not isinstance(node.props["optional"], bool)
    ):
        raise SchemaError(name, "malformed node")


def _field(
    node: RawNode,
    enums: dict[str, Enum],
    structs: dict[str, Struct],
    in_struct: bool,
) -> Field:
    name = _valid_name(node.args[0], "field")
    kind = _kind(node, name, in_struct)
    _only_props(node, ("min", "max", "of", "default", "optional"), name)
    _check_optional(node, kind, name)
    low = _opt_int(node, "min", name)
    high = _opt_int(node, "max", name)
    if kind in INTEGER_BITS:
        if "of" in node.props:
            raise SchemaError(name, "malformed node")
        return _with_default(_integer(name, kind, low, high), node, enums)
    if kind in ("bool", "fd"):
        if low is not None or high is not None or "of" in node.props:
            raise SchemaError(name, "malformed node")
        plain = Field(name, BoolType() if kind == "bool" else FdType())
        return _with_default(plain, node, enums)
    return _with_default(
        _sized(node, name, kind, low, high, enums, structs), node, enums
    )


def _int_default(
    field: Field, kind: IntType, value: object, enums: dict[str, Enum]
) -> None:
    if isinstance(value, bool) or not isinstance(value, int):
        raise SchemaError(field.name, "malformed node")
    if not field.min <= value <= field.max:
        raise SchemaError(field.name, "out of range")


def _bool_default(
    field: Field, kind: BoolType, value: object, enums: dict[str, Enum]
) -> None:
    if not isinstance(value, bool):
        raise SchemaError(field.name, "malformed node")


def _enum_default(
    field: Field, kind: EnumType, value: object, enums: dict[str, Enum]
) -> None:
    if not isinstance(value, str):
        raise SchemaError(field.name, "malformed node")
    if value not in (label for label, _ in enums[kind.enum].values):
        raise SchemaError(field.name, "out of range")


_DEFAULT_CHECKS: dict[type, Callable[..., None]] = {
    IntType: _int_default,
    BoolType: _bool_default,
    EnumType: _enum_default,
}


def _with_default(field: Field, node: RawNode, enums: dict[str, Enum]) -> Field:
    """The field with its `default=`, which suits its type and range."""
    if "default" not in node.props:
        return field
    check = _DEFAULT_CHECKS.get(type(field.type))
    if check is None:
        raise SchemaError(field.name, "malformed node")
    value = node.props["default"]
    check(field, field.type, value, enums)
    return Field(
        field.name, field.type, field.min, field.max, cast(int | bool | str, value)
    )


def _kind(node: RawNode, name: str, in_struct: bool) -> str:
    """The field's type name; a struct's fields hold no fd, memfd, list or struct."""
    kind = node.args[1]
    if not isinstance(kind, str) or node.annotated:
        raise SchemaError(name, "malformed node")
    if kind not in (*INTEGER_BITS, *_SCALARS):
        raise SchemaError(name, "unknown type")
    if in_struct and kind in ("fd", "memfd", "list", "struct"):
        raise SchemaError(name, "unknown type")
    return kind


def _opt_int(node: RawNode, key: str, name: str) -> int | None:
    if key not in node.props:
        return None
    return _int_prop(node, key, name)


def _integer(name: str, kind: str, low: int | None, high: int | None) -> Field:
    kind_type = IntType(kind)
    low = kind_type.lowest if low is None else low
    high = kind_type.highest if high is None else high
    if not kind_type.lowest <= low <= high <= kind_type.highest:
        raise SchemaError(name, "out of range")
    return Field(name, kind_type, low, high)


def _sized(
    node: RawNode,
    name: str,
    kind: str,
    low: int | None,
    high: int | None,
    enums: dict[str, Enum],
    structs: dict[str, Struct],
) -> Field:
    reference = node.props.get("of")
    if kind == "enum":
        return _enum_field(name, low, high, reference, enums)
    if kind == "struct":
        return _struct_field(node, name, low, high, structs)
    field_type = _sized_type(name, kind, reference, structs)
    optional = node.props.get("optional") is True
    if optional:
        field_type = MemfdType(optional=True)
    if high is None:
        raise SchemaError(name, "missing max")
    default_low = 1 if kind == "memfd" and not optional else 0
    low = default_low if low is None else low
    limit = _I64_MAX if kind == "memfd" else _U16_MAX
    if not default_low <= low <= high <= limit:
        raise SchemaError(name, "out of range")
    return Field(name, field_type, low, high)


def _enum_field(
    name: str,
    low: int | None,
    high: int | None,
    reference: object,
    enums: dict[str, Enum],
) -> Field:
    if low is not None or high is not None:
        raise SchemaError(name, "malformed node")
    if not isinstance(reference, str) or reference not in enums:
        raise SchemaError(name, "unknown enum")
    return Field(name, EnumType(reference))


def _struct_field(
    node: RawNode,
    name: str,
    low: int | None,
    high: int | None,
    structs: dict[str, Struct],
) -> Field:
    reference = node.props.get("of")
    if not isinstance(reference, str) or reference not in structs:
        raise SchemaError(name, "unknown struct")
    if low is not None or high is not None or "default" in node.props:
        raise SchemaError(name, "malformed node")
    return Field(name, StructType(reference))


def _sized_type(
    name: str, kind: str, reference: object, structs: dict[str, Struct]
) -> FieldType:
    if kind == "list":
        if not isinstance(reference, str) or reference not in structs:
            raise SchemaError(name, "unknown struct")
        return ListType(reference)
    if reference is not None:
        raise SchemaError(name, "malformed node")
    return StringType() if kind == "string" else MemfdType()
