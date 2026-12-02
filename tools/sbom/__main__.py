"""Command line: python -m tools.sbom ROOT OUT (vendor-sbom R1, R2).

Reads every ``vendor/<group>/<package>/get.sh`` under ROOT and writes the
image's parts list, as CycloneDX JSON, to OUT. Fails, writing nothing,
when a code package's get.sh has neither a ``CPE`` line nor a
``# No CPE: <reason>`` line, so a missing identifier is a choice.
"""

from __future__ import annotations

import json
import sys
from collections.abc import Sequence
from pathlib import Path

from tools.sbom.bom import document, kind_of
from tools.sbom.pins import Pin, PinError, read_pin

_USAGE = "usage: sbom ROOT OUT"
_NO_CPE = "# No CPE:"
# The kinds that are code, which a vulnerability can be found in.
_CODE = ("operating-system", "library", "application")


def _read(root: Path) -> list[Pin]:
    pins = []
    for get in sorted(root.glob("vendor/*/*/get.sh")):
        package = get.parent.relative_to(root).as_posix()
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


def main(argv: Sequence[str]) -> int:
    """Write the SBOM; return 0, 1 for a bad get.sh, 2 for a wrong use."""
    if len(argv) != 2:
        print(_USAGE, file=sys.stderr)
        return 2
    root, out = Path(argv[0]), Path(argv[1])
    try:
        pins = _read(root)
    except PinError as error:
        print(f"sbom: {error}", file=sys.stderr)
        return 1
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(document(pins), indent=2) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
