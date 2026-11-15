"""Check a schema's nodes against the rules and build the `Interface`."""

import re
from collections.abc import Sequence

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
)

_NAME = re.compile(r"[a-z][a-z0-9]*(-[a-z0-9]+)*")
_MAX_DESCRIPTORS = 4
_SCALARS = ("bool", "string", "list", "fd", "memfd", "enum")
_U16_MAX = 0xFFFF
_U32_MAX = 0xFFFFFFFF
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


def check(nodes: Sequence[RawNode]) -> Interface:
    """Check the nodes in order and return the interface, `hello` added.

    Raises:
        SchemaError: At the first node that breaks a rule.
    """
    if len(nodes) != 1 or nodes[0].name != "interface":
        raise SchemaError("node 1" if nodes else "node 0", "malformed node")
    top = nodes[0]
    name = _name_arg(top, "node 1")
    _only_props(top, ("version", "max-size"), name)
    version = _int_prop(top, "version", name)
    max_size = _int_prop(top, "max-size", name)
    if not 1 <= version <= _U16_MAX or max_size < 1:
        raise SchemaError(name, "out of range")
    sides: list[str] = []
    enums: dict[str, Enum] = {}
    structs: dict[str, Struct] = {}
    messages: dict[str, Message] = {"hello": _HELLO}
    taken: dict[str, str] = {"hello": "message"}
    for index, node in enumerate(top.children, 1):
        where = f"node {index}"
        if node.name == "side":
            if len(sides) == 2 or len(taken) > 1:
                raise SchemaError(where, "malformed node")
            sides.append(_side(node, where, sides))
        elif len(sides) != 2:
            raise SchemaError(where, "malformed node")
        elif node.name == "enum":
            item = _enum(node, where, taken)
            enums[item.name] = item
        elif node.name == "struct":
            struct = _struct(node, where, taken, enums)
            structs[struct.name] = struct
        elif node.name == "message":
            message = _message(node, where, taken, enums, structs, sides)
            _check_message(message, messages, structs, max_size)
            messages[message.name] = message
        else:
            raise SchemaError(where, "malformed node")
    if len(sides) != 2:
        raise SchemaError(name, "malformed node")
    return Interface(
        name,
        version,
        max_size,
        (sides[0], sides[1]),
        tuple(enums.values()),
        tuple(structs.values()),
        tuple(messages.values()),
    )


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


def _claim(taken: dict[str, str], name: str, kind: str) -> None:
    # Enums, structs and messages become C++ types in one namespace.
    if name in taken:
        raise SchemaError(name, "duplicate")
    taken[name] = kind


def _side(node: RawNode, where: str, sides: list[str]) -> str:
    name = _name_arg(node, where)
    if node.props or node.children:
        raise SchemaError(where, "malformed node")
    if name in sides:
        raise SchemaError(name, "duplicate")
    return name


def _enum(node: RawNode, where: str, taken: dict[str, str]) -> Enum:
    name = _name_arg(node, where)
    _only_props(node, (), name)
    _claim(taken, name, "enum")
    values: list[tuple[str, int]] = []
    for child in node.children:
        if child.name != "value" or len(child.args) != 2 or child.annotated:
            raise SchemaError(name, "malformed node")
        label = _valid_name(child.args[0], name)
        number = child.args[1]
        if isinstance(number, bool) or not isinstance(number, int):
            raise SchemaError(name, "malformed node")
        if child.props or child.children:
            raise SchemaError(name, "malformed node")
        if any(label == seen or number == n for seen, n in values):
            raise SchemaError(label, "duplicate")
        if not 0 <= number <= 255:
            raise SchemaError(label, "out of range")
        values.append((label, number))
    if not 1 <= len(values) <= 256:
        raise SchemaError(name, "out of range")
    return Enum(name, tuple(values))


def _struct(
    node: RawNode, where: str, taken: dict[str, str], enums: dict[str, Enum]
) -> Struct:
    name = _name_arg(node, where)
    _only_props(node, (), name)
    _claim(taken, name, "struct")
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
    _claim(taken, name, "message")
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


def _field(
    node: RawNode,
    enums: dict[str, Enum],
    structs: dict[str, Struct],
    in_struct: bool,
) -> Field:
    name = _valid_name(node.args[0], "field")
    kind = node.args[1]
    if not isinstance(kind, str) or node.annotated:
        raise SchemaError(name, "malformed node")
    if kind not in (*INTEGER_BITS, *_SCALARS):
        raise SchemaError(name, "unknown type")
    if in_struct and kind in ("fd", "memfd", "list"):
        raise SchemaError(name, "unknown type")
    _only_props(node, ("min", "max", "of"), name)
    low = _opt_int(node, "min", name)
    high = _opt_int(node, "max", name)
    if kind in INTEGER_BITS:
        return _integer(name, kind, low, high)
    if kind in ("bool", "fd"):
        if low is not None or high is not None or "of" in node.props:
            raise SchemaError(name, "malformed node")
        return Field(name, BoolType() if kind == "bool" else FdType())
    return _sized(node, name, kind, low, high, enums, structs)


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
    field_type: FieldType
    if kind == "enum":
        if low is not None or high is not None:
            raise SchemaError(name, "malformed node")
        if not isinstance(reference, str) or reference not in enums:
            raise SchemaError(name, "unknown enum")
        return Field(name, EnumType(reference))
    if kind == "list":
        if not isinstance(reference, str) or reference not in structs:
            raise SchemaError(name, "unknown struct")
        field_type = ListType(reference)
    else:
        if reference is not None:
            raise SchemaError(name, "malformed node")
        field_type = StringType() if kind == "string" else MemfdType()
    if high is None:
        raise SchemaError(name, "missing max")
    default_low = 1 if kind == "memfd" else 0
    low = default_low if low is None else low
    limit = _U32_MAX if kind == "memfd" else _U16_MAX
    if not default_low <= low <= high <= limit:
        raise SchemaError(name, "out of range")
    return Field(name, field_type, low, high)
