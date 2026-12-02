"""The kernel's check by its stable series (vendor-sbom R5).

NVD lists thousands of CVEs against the kernel by version, mostly for code
the build's config leaves out, so the kernel isn't scanned by CVE. Instead
the pinned release must be the latest of its series, as kernel.org's
releases.json lists the maintained ones: stable and longterm series get
the fixes backported.
"""

from __future__ import annotations

from collections.abc import Mapping

# The kinds of release that are a maintained series' latest.
_MAINTAINED = ("stable", "longterm")


def _series(version: str) -> str:
    return ".".join(version.split(".")[:2])


def series_verdict(pinned: str, releases: Mapping[str, object]) -> str | None:
    """Return why the pinned kernel isn't current, or None when it is.

    Args:
        pinned: The pinned version, such as ``7.3.3``.
        releases: kernel.org's releases.json, parsed.

    Raises:
        ValueError: When it holds no list of releases.
    """
    entries = releases.get("releases")
    if not isinstance(entries, list):
        raise ValueError("kernel.org's releases.json has no list of releases")
    latest = [
        str(entry["version"])
        for entry in entries
        if isinstance(entry, dict) and entry.get("moniker") in _MAINTAINED
    ]
    series = _series(pinned)
    for version in latest:
        if _series(version) == series:
            if version == pinned:
                return None
            return (
                f"kernel {pinned} is not the latest of the {series} series: {version}"
            )
    maintained = ", ".join(latest)
    return (
        f"kernel {pinned}: the {series} series is no longer maintained"
        f" (maintained: {maintained})"
    )
