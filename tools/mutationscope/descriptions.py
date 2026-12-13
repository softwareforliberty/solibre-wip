"""Read the Makefile's build descriptions (mutation-scope-narrow R1, R3).

The text is lines of five kinds, which the description file prints:

    program <name>
    own <name> <text>
    needs <name> <target>
    made <target> <text>
    wrote <target> <path> <sha256>
"""

from __future__ import annotations

from tools.mutationscope.errors import InputError
from tools.mutationscope.scope import Description

# The words of each kind of line, and for the two that end in free text, the
# least.
_WORDS = {"program": 2, "needs": 3, "wrote": 4}
_TEXT_WORDS = {"own": 3, "made": 3}


def parse(text: str) -> dict[str, Description]:
    """Read each program's build description.

    A program's description is its `own` lines and its `needs` lines, in the
    order they came, then, for each target it needs, that target's `made`
    and `wrote` lines in the order they came.

    Args:
        text: The description file's text.

    Returns:
        Each program's description, in the order the programs came.

    Raises:
        InputError: A line is malformed, or an `own` or `needs` line comes
            before its program's `program` line.
    """
    own: dict[str, list[str]] = {}
    needs: dict[str, list[str]] = {}
    target_lines: dict[str, list[str]] = {}
    for line in text.splitlines():
        if not line.strip():
            continue
        words = line.split()
        if not _well_formed(words):
            raise InputError(f"malformed line in a description: {line}")
        kind = words[0]
        _add(own, needs, target_lines, kind, words, line)
    return {
        name: tuple(own[name])
        + tuple(needs[name])
        + tuple(_target_lines(needs[name], target_lines))
        for name in own
    }


def _well_formed(words: list[str]) -> bool:
    kind = words[0]
    if kind in _WORDS:
        return len(words) == _WORDS[kind]
    return kind in _TEXT_WORDS and len(words) >= _TEXT_WORDS[kind]


def _add(
    own: dict[str, list[str]],
    needs: dict[str, list[str]],
    target_lines: dict[str, list[str]],
    kind: str,
    words: list[str],
    line: str,
) -> None:
    name = words[1]
    if kind == "program":
        own.setdefault(name, [])
        needs.setdefault(name, [])
    elif kind in ("own", "needs"):
        if name not in own:
            raise InputError(f"no program {name} before the line: {line}")
        (own if kind == "own" else needs)[name].append(line)
    else:
        target_lines.setdefault(name, []).append(line)


def _target_lines(needed: list[str], target_lines: dict[str, list[str]]) -> list[str]:
    """Return the lines of each target a `needs` line names, once each."""
    lines: list[str] = []
    seen: set[str] = set()
    for line in needed:
        target = line.split()[2]
        if target not in seen:
            seen.add(target)
            lines += target_lines.get(target, [])
    return lines
