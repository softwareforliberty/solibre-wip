"""The image's parts list as a CycloneDX document (vendor-sbom R1).

One component a vendor package that ships in the image: its pinned
version, the release's SHA-256 and URL, its kind, and the CPE 2.3 name a
scanner such as Grype matches it by against NVD, when it has one.
"""

from __future__ import annotations

from collections.abc import Iterable

from tools.sbom.pins import Pin

# CycloneDX's component type of each vendor group; test-data ships in
# nothing, so it has none.
_KINDS = {
    "kernel": "operating-system",
    "libraries": "library",
    "commands": "application",
    "fonts": "data",
}

Component = dict[str, object]


def kind_of(package: str) -> str | None:
    """Return a package folder's component type, or None if it ships in nothing.

    The type follows the folder's group: ``vendor/<group>/<package>``.
    """
    parts = package.split("/")
    return _KINDS.get(parts[1]) if len(parts) == 3 else None


def component(pin: Pin) -> Component:
    """Return the CycloneDX component of a shipped package's pin."""
    entry: Component = {
        "type": kind_of(pin.package),
        "bom-ref": pin.package,
        "name": pin.package.rsplit("/", 1)[-1],
        "version": pin.version,
        "hashes": [{"alg": "SHA-256", "content": pin.sha256}],
        "externalReferences": [{"type": "distribution", "url": pin.url}],
    }
    if pin.cpe is not None:
        entry["cpe"] = pin.cpe
    return entry


def document(pins: Iterable[Pin]) -> dict[str, object]:
    """Return the CycloneDX 1.5 document of the pins that ship, by name."""
    shipped = sorted(
        (pin for pin in pins if kind_of(pin.package) is not None),
        key=lambda pin: pin.package.rsplit("/", 1)[-1],
    )
    return {
        "bomFormat": "CycloneDX",
        "specVersion": "1.5",
        "version": 1,
        "components": [component(pin) for pin in shipped],
    }
