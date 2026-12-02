"""Read a vendor package's pin from its get.sh (vendor-sbom R1).

A get.sh pins its release in plain shell assignments at the start of a
line: ``VERSION``, a hash and a URL. Most use ``SHA256`` and ``URL``; one
that fetches several files from a folder uses ``FONT_SHA256``, its main
file's hash, and ``BASE``. The values may name ``${VERSION}`` and remove a
suffix from it, as ``${VERSION%%.*}``; anything else is refused rather than
read wrong.
"""

from __future__ import annotations

import re
from dataclasses import dataclass
from fnmatch import fnmatchcase

_ASSIGNMENT = re.compile(r"^([A-Z][A-Z0-9_]*)=(.*)$")
_EXPANSION = re.compile(r"\$\{([A-Z][A-Z0-9_]*)((?:%%|%)[^}]*)?\}")


class PinError(Exception):
    """A get.sh whose pin can't be read."""


@dataclass(frozen=True)
class Pin:
    """A vendor package's pinned release.

    Attributes:
        package: The package's folder, such as ``vendor/libraries/org.freetype``.
        version: The pinned version.
        sha256: The SHA-256 of the release, or of its main file.
        url: The release's URL, or the folder its files come from.
        cpe: The CPE 2.3 name a scanner matches it by, from its ``CPE``
            line, or ``None`` when it has none (vendor-sbom R2).
    """

    package: str
    version: str
    sha256: str
    url: str
    cpe: str | None = None


def _unquote(value: str) -> str:
    if len(value) >= 2 and value[0] == value[-1] and value[0] in "'\"":
        return value[1:-1]
    return value


def _remove_suffix(value: str, operator: str, pattern: str) -> str:
    ends = range(len(value) + 1)
    # %% removes the longest suffix that matches, % the shortest.
    starts = ends if operator == "%%" else reversed(ends)
    for start in starts:
        if fnmatchcase(value[start:], pattern):
            return value[:start]
    return value


def _expand(value: str, known: dict[str, str], package: str) -> str:
    def replace(match: re.Match[str]) -> str:
        name, removal = match.group(1), match.group(2)
        if name not in known:
            raise PinError(f"{package}: cannot expand ${{{name}}}")
        if removal is None:
            return known[name]
        operator = "%%" if removal.startswith("%%") else "%"
        return _remove_suffix(known[name], operator, removal[len(operator) :])

    expanded = _EXPANSION.sub(replace, value)
    if "${" in expanded:
        raise PinError(f"{package}: cannot expand {value}")
    return expanded


def _assignments(text: str, package: str) -> dict[str, str]:
    known: dict[str, str] = {}
    for line in text.splitlines():
        match = _ASSIGNMENT.match(line)
        if match is None or "$(" in match.group(2):
            continue
        known[match.group(1)] = _expand(_unquote(match.group(2)), known, package)
    return known


def read_pin(package: str, text: str) -> Pin:
    """Read the pin of the package given from its get.sh's text.

    Raises:
        PinError: When the version, the hash or the URL is missing, or a
            value names an expansion this reader doesn't do.
    """
    known = _assignments(text, package)
    if "VERSION" not in known:
        raise PinError(f"{package}: no VERSION")
    url = known.get("URL", known.get("BASE"))
    if url is None:
        raise PinError(f"{package}: no URL or BASE")
    sha256 = known.get("SHA256", known.get("FONT_SHA256"))
    if sha256 is None:
        raise PinError(f"{package}: no SHA256 or FONT_SHA256")
    return Pin(
        package=package,
        version=known["VERSION"],
        sha256=sha256,
        url=url,
        cpe=known.get("CPE"),
    )
