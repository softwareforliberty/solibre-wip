# Covers: vendor-sbom R1
from __future__ import annotations

import pytest

from tools.sbom.pins import Pin, PinError, read_pin

KERNEL = """#!/bin/sh
# Fetch the pinned kernel.
set -eu

VERSION=7.3.3
SHA256=79c66dde66cd96877fcde8f7d36aec946b1f423d2b97b5a7b1751b75c764f3d1
URL="https://cdn.kernel.org/pub/linux/kernel/v${VERSION%%.*}.x/linux-${VERSION}.tar.xz"

HERE=$(cd "$(dirname "$0")" && pwd)
"""

EMOJI = """#!/bin/sh
VERSION=2026-09-24-unicode18_0
FONT_SHA256=b8e25ea68db82f9e4d0aee921f4420be2be39887bd5c893a2ad98710531f9d0c
LICENSE_SHA256=6a73f9541c2de74158c0e7cf6b0a58ef774f5a780bf191f2d7ec9cc53efe2bf2
BASE="https://raw.githubusercontent.com/googlefonts/noto-emoji/v${VERSION}/2D/fonts"
"""


def test_a_pin_is_its_version_hash_and_url_with_the_version_expanded() -> None:
    assert read_pin("vendor/kernel/org.kernel.linux", KERNEL) == Pin(
        package="vendor/kernel/org.kernel.linux",
        version="7.3.3",
        sha256="79c66dde66cd96877fcde8f7d36aec946b1f423d2b97b5a7b1751b75c764f3d1",
        url="https://cdn.kernel.org/pub/linux/kernel/v7.x/linux-7.3.3.tar.xz",
    )


def test_a_pin_of_files_from_a_folder_takes_the_folder_and_the_main_file_hash() -> None:
    pin = read_pin("vendor/fonts/com.google.noto-color-emoji", EMOJI)

    assert pin.url == (
        "https://raw.githubusercontent.com/googlefonts/noto-emoji/"
        "v2026-09-24-unicode18_0/2D/fonts"
    )
    assert pin.sha256 == (
        "b8e25ea68db82f9e4d0aee921f4420be2be39887bd5c893a2ad98710531f9d0c"
    )


def test_single_quotes_and_no_quotes_read_the_same() -> None:
    text = "VERSION='1.2'\nSHA256=ab\nURL=https://x.invalid/a-${VERSION}.tgz\n"

    assert read_pin("p", text).url == "https://x.invalid/a-1.2.tgz"


def test_a_suffix_removal_takes_the_shortest_or_longest_match() -> None:
    text = (
        "VERSION=1.2.3\nSHA256=ab\n"
        'URL="https://x.invalid/${VERSION%.*}/${VERSION%%.*}"\n'
    )

    assert read_pin("p", text).url == "https://x.invalid/1.2/1"


def test_a_get_sh_without_a_version_or_url_names_itself() -> None:
    with pytest.raises(PinError, match="vendor/x/y: no VERSION"):
        read_pin("vendor/x/y", "SHA256=ab\nURL=https://x.invalid\n")
    with pytest.raises(PinError, match="vendor/x/y: no URL or BASE"):
        read_pin("vendor/x/y", "VERSION=1\nSHA256=ab\n")


def test_an_expansion_it_cannot_do_is_an_error_not_a_wrong_url() -> None:
    text = 'VERSION=1\nSHA256=ab\nURL="https://x.invalid/${VERSION/1/2}"\n'

    with pytest.raises(PinError, match="cannot expand"):
        read_pin("p", text)
