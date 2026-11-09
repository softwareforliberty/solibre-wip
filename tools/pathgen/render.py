"""Renders path entries as a C header and a make fragment. Pure logic."""

from __future__ import annotations

from collections.abc import Sequence

from .tree import PathEntry

_COMMENT = "Generated from config/paths.kdl. Do not edit."


def render_header(entries: Sequence[PathEntry]) -> str:
    """Returns the C header: a macro per path, in document order."""
    lines = [
        f"/* {_COMMENT} */",
        "#ifndef SOLIBRE_PATHS_H",
        "#define SOLIBRE_PATHS_H",
        "",
        '#define SOLIBRE_PATH_ROOT "/"',
    ]
    lines.extend(
        f'#define {_macro(entry)} "{entry.c_format or entry.path}"' for entry in entries
    )
    lines.extend(["", "#endif /* SOLIBRE_PATHS_H */"])
    return "\n".join(lines) + "\n"


def render_make(entries: Sequence[PathEntry]) -> str:
    """Returns the make fragment: a variable per macro, with its path."""
    lines = [f"# {_COMMENT}", "", "SOLIBRE_PATH_ROOT := /"]
    lines.extend(f"{_macro(entry)} := {entry.path}" for entry in entries)
    return "\n".join(lines) + "\n"


def _macro(entry: PathEntry) -> str:
    name = "SOLIBRE_PATH_" + entry.name.upper().replace("-", "_")
    return name if entry.c_format is None else name + "_FMT"
