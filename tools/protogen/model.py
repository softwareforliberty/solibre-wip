"""The checked schema as plain frozen values."""

from dataclasses import dataclass

INTEGER_BITS = {"u8": 8, "u16": 16, "u32": 32, "i32": 32, "u64": 64}


@dataclass(frozen=True)
class IntType:
    """An integer type, one of `INTEGER_BITS`."""

    name: str

    @property
    def bits(self) -> int:
        """The width in bits."""
        return INTEGER_BITS[self.name]

    @property
    def signed(self) -> bool:
        """Whether the type is signed."""
        return self.name.startswith("i")

    @property
    def lowest(self) -> int:
        """The smallest value."""
        return -(1 << (self.bits - 1)) if self.signed else 0

    @property
    def highest(self) -> int:
        """The largest value."""
        return (1 << (self.bits - 1)) - 1 if self.signed else (1 << self.bits) - 1


@dataclass(frozen=True)
class BoolType:
    """One byte, 0 or 1."""


@dataclass(frozen=True)
class EnumType:
    """One byte holding a value of the named enum."""

    enum: str


@dataclass(frozen=True)
class StringType:
    """A `u16` byte count and UTF-8 bytes."""


@dataclass(frozen=True)
class ListType:
    """A `u16` count and that many structs."""

    struct: str


@dataclass(frozen=True)
class StructType:
    """A struct held in place: its fields in order, with no count."""

    struct: str


@dataclass(frozen=True)
class FdType:
    """A descriptor, no bytes."""


@dataclass(frozen=True)
class MemfdType:
    """A descriptor and a `u64` byte count.

    An optional one sends no descriptor when its count is 0.
    """

    optional: bool = False


FieldType = (
    IntType
    | BoolType
    | EnumType
    | StringType
    | ListType
    | StructType
    | FdType
    | MemfdType
)


@dataclass(frozen=True)
class Field:
    """A named, typed field with its inclusive range.

    The range is the value for integers, the byte count for strings and
    memfds and the element count for lists; unused for the rest. The default
    is the member's initial value: an integer, a bool or an enum's label.
    """

    name: str
    type: FieldType
    min: int = 0
    max: int = 0
    default: int | bool | str | None = None


@dataclass(frozen=True)
class Enum:
    """An enum: names with numbers, in declaration order."""

    name: str
    values: tuple[tuple[str, int], ...]


@dataclass(frozen=True)
class Struct:
    """A struct that lists hold."""

    name: str
    fields: tuple[Field, ...]


@dataclass(frozen=True)
class Message:
    """A message; `sender` is a side's name, or `None` for either side."""

    name: str
    id: int
    sender: str | None
    fields: tuple[Field, ...]


@dataclass(frozen=True)
class Interface:
    """One schema file."""

    name: str
    version: int
    max_size: int
    sides: tuple[str, str]
    enums: tuple[Enum, ...]
    structs: tuple[Struct, ...]
    messages: tuple[Message, ...]
    # The name of the namespace under `solibre::` that holds the codec, a
    # hyphen written as an underscore in C++.
    namespace: str = "display"
