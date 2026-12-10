"""Which of a program's recorded accesses are its inputs.

It imports only modules that describe types and values, so no rule here can
read a file, the environment or a process: the paths come in as events, and
the question of which lie inside the checkout comes in as a predicate.
"""

from __future__ import annotations

from collections.abc import Callable, Iterable
from dataclasses import dataclass
from enum import Enum


class Kind(Enum):
    """What a recorded call did to its path."""

    READ = "read"
    EXEC = "exec"
    LIST = "list"
    STAT = "stat"
    WRITE = "write"


class Access(Enum):
    """How a program used an input, and so what its digest holds of it."""

    CONTENT = "content"
    LISTING = "listing"
    PRESENCE = "presence"
    PRESENCE_LINK = "presence-link"


@dataclass(frozen=True)
class Event:
    """One recorded call.

    Attributes:
        kind: What the call did to the path.
        path: The absolute path the call named, as the program saw it.
        ok: Whether the call succeeded.
        follow: Whether a call that looks a path up followed a link at its
            end; only a stat that didn't has a use for it.
    """

    kind: Kind
    path: str
    ok: bool
    follow: bool = True


@dataclass(frozen=True)
class Input:
    """One input of the program: a path and how it was used."""

    access: Access
    path: str


def _access(event: Event) -> Access:
    if not event.ok:
        return Access.PRESENCE
    if event.kind is Kind.STAT:
        return Access.PRESENCE if event.follow else Access.PRESENCE_LINK
    if event.kind is Kind.LIST:
        return Access.LISTING
    return Access.CONTENT


def inputs(events: Iterable[Event], inside: Callable[[str], bool]) -> list[Input]:
    """Find the inputs the events record.

    A path any successful write touched is no input, whatever else the
    program did to it. Every failed call is the path's presence, as the
    program's behavior may depend on the path being missing.

    Args:
        events: The recorded calls.
        inside: Whether a path lies where an input may.

    Returns:
        The distinct inputs, sorted by path and then by access.
    """
    events = list(events)
    written = {e.path for e in events if e.kind is Kind.WRITE and e.ok}
    found = {
        Input(_access(e), e.path)
        for e in events
        if e.path not in written and inside(e.path)
    }
    return sorted(found, key=lambda i: (i.path, i.access.value))
