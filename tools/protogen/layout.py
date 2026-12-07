"""Sizes of the wire encoding."""

from collections.abc import Iterable

from tools.protogen.model import (
    BoolType,
    EnumType,
    FdType,
    Field,
    IntType,
    ListType,
    MemfdType,
    Message,
    StringType,
    Struct,
    StructType,
)


def largest_size(message: Message, structs: Iterable[Struct]) -> int:
    """The most bytes the message's packet can take, its id byte included."""
    by_name = {struct.name: struct for struct in structs}
    return 1 + _fields_size(message.fields, by_name)


def descriptor_count(message: Message) -> int:
    """The `fd` and `memfd` fields of the message."""
    return sum(isinstance(f.type, (FdType, MemfdType)) for f in message.fields)


def _fields_size(fields: Iterable[Field], structs: dict[str, Struct]) -> int:
    return sum(_field_size(field, structs) for field in fields)


def _field_size(field: Field, structs: dict[str, Struct]) -> int:
    kind = field.type
    if isinstance(kind, IntType):
        return kind.bits // 8
    if isinstance(kind, (BoolType, EnumType)):
        return 1
    if isinstance(kind, StringType):
        return 2 + field.max
    if isinstance(kind, ListType):
        element = _fields_size(structs[kind.struct].fields, structs)
        return 2 + field.max * element
    if isinstance(kind, StructType):
        return _fields_size(structs[kind.struct].fields, structs)
    if isinstance(kind, MemfdType):
        return 8
    return 0
