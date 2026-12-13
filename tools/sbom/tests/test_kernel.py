# Covers: vendor-sbom R5
from __future__ import annotations

import pytest

from tools.sbom.kernel import series_verdict

RELEASES = {
    "releases": [
        {"moniker": "mainline", "version": "7.4-rc3"},
        {"moniker": "stable", "version": "7.3.5"},
        {"moniker": "longterm", "version": "7.1.20"},
        {"moniker": "linux-next", "version": "next-20261201"},
    ],
}


def test_the_latest_release_of_its_series_passes() -> None:
    assert series_verdict("7.1.20", RELEASES) is None


def test_an_older_release_of_a_maintained_series_names_the_latest() -> None:
    assert series_verdict("7.3.3", RELEASES) == (
        "kernel 7.3.3 is not the latest of the 7.3 series: 7.3.5"
    )


def test_a_series_no_longer_maintained_says_so() -> None:
    assert series_verdict("7.2.9", RELEASES) == (
        "kernel 7.2.9: the 7.2 series is no longer maintained"
        " (maintained: 7.3.5, 7.1.20)"
    )


def test_a_releases_file_without_its_list_is_an_error() -> None:
    with pytest.raises(ValueError, match="no list of releases"):
        series_verdict("7.3.3", {"latest_stable": {}})


def test_a_series_release_without_a_point_counts_as_its_first() -> None:
    releases = {"releases": [{"moniker": "stable", "version": "7.3"}]}

    assert series_verdict("7.3", releases) is None
