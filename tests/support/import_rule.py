"""Find the modules a Python file imports, for the packages' import rules."""

from __future__ import annotations

import ast
from pathlib import Path


def imported_names(path: Path, package: str) -> set[str]:
    """Return every module and name the file imports.

    A relative import is named under the given package.
    """
    names: set[str] = set()
    for item in ast.walk(ast.parse(path.read_text(encoding="utf-8"))):
        if isinstance(item, ast.Import):
            names.update(alias.name for alias in item.names)
        elif isinstance(item, ast.ImportFrom):
            base = (f"{package}." if item.level else "") + (item.module or "")
            base = base.rstrip(".")
            names.add(base)
            names.update(f"{base}.{alias.name}" for alias in item.names)
    return names


def is_import_of(names: set[str], forbidden: set[str]) -> list[str]:
    """Return the sorted names that are, or lie under, a forbidden module."""
    return sorted(
        name
        for name in names
        if any(name == bad or name.startswith(f"{bad}.") for bad in forbidden)
    )


def core_forbidden(package: str) -> set[str]:
    """Return what a package's core modules may not import: its edge, the KDL
    parser and the modules that read or write files or the process."""
    return {
        "tools.kdlnodes.parse",
        f"{package}.__main__",
        "ckdl",
        "os",
        "sys",
        "io",
        "pathlib",
    }
