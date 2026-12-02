"""Command line: python -m tools.sbom (vendor-sbom R1, R2, R4, R5).

``sbom ROOT OUT [PACKAGE...]`` reads every ``vendor/<group>/<package>/
get.sh`` under ROOT, or only the packages named, and writes the image's
parts list, as CycloneDX JSON, to OUT. It fails, writing nothing, when a
code package's get.sh has neither a ``CPE`` line nor a
``# No CPE: <reason>`` line, so a missing identifier is a choice.

``sbom kernel VERSION RELEASES`` fails, saying why, unless the kernel
VERSION is the latest of its series in RELEASES, kernel.org's
releases.json.
"""

from __future__ import annotations

import json
import sys
from collections.abc import Sequence
from pathlib import Path

from tools.sbom.bom import document, kind_of
from tools.sbom.kernel import series_verdict
from tools.sbom.pins import Pin, PinError, read_pin

_USAGE = "usage: sbom ROOT OUT [PACKAGE...] | sbom kernel VERSION RELEASES"
_NO_CPE = "# No CPE:"
# The kinds that are code, which a vulnerability can be found in.
_CODE = ("operating-system", "library", "application")


def _read(root: Path, wanted: Sequence[str]) -> list[Pin]:
    pins = []
    for get in sorted(root.glob("vendor/*/*/get.sh")):
        package = get.parent.relative_to(root).as_posix()
        if wanted and package not in wanted:
            continue
        text = get.read_text(encoding="utf-8")
        pin = read_pin(package, text)
        if (
            kind_of(package) in _CODE
            and pin.cpe is None
            and not any(line.startswith(_NO_CPE) for line in text.splitlines())
        ):
            raise PinError(f"{package}: no CPE line and no '{_NO_CPE}' reason")
        pins.append(pin)
    return pins


def _kernel(version: str, releases: Path) -> int:
    verdict = series_verdict(version, json.loads(releases.read_text("utf-8")))
    if verdict is None:
        return 0
    print(f"sbom: {verdict}", file=sys.stderr)
    return 1


def main(argv: Sequence[str]) -> int:
    """Run a command; return 0, 1 when it finds a fault, 2 for a wrong use."""
    if len(argv) == 3 and argv[0] == "kernel":
        return _kernel(argv[1], Path(argv[2]))
    if len(argv) < 2:
        print(_USAGE, file=sys.stderr)
        return 2
    root, out = Path(argv[0]), Path(argv[1])
    try:
        pins = _read(root, argv[2:])
    except PinError as error:
        print(f"sbom: {error}", file=sys.stderr)
        return 1
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(document(pins), indent=2) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
