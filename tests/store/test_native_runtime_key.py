"""The native C++ runtime is in every C++ test program's pass key."""

# Covers: lint-test-caches R10, R11
from __future__ import annotations

import re
from pathlib import Path

MAKEFILE = Path(__file__).resolve().parents[2] / "Makefile"


def _definition(name: str) -> str:
    """Return the text of one Makefile variable's definition, continuations joined."""
    text = MAKEFILE.read_text(encoding="utf-8").replace("\\\n", " ")
    match = re.search(rf"^\s*{name}\s*[?:]?=\s*(.*)$", text, re.MULTILINE)
    assert match is not None, f"no {name} in the Makefile"
    return match.group(1)


def test_a_test_programs_c_plus_plus_link_names_the_native_libc_plus_plus() -> None:
    """The link names libc++ by -L and -l, so the program key holds its bytes.

    -stdlib=libc++ alone leaves the library, and the -L folder, in the compiler's
    config file, which no program key reads.
    """
    link = _definition("TEST_CXX_LINK")

    assert "-L$(LIBCXX_NATIVE_PREFIX)/lib" in link
    assert re.search(r"(^|\s)-lc\+\+(\s|$)", link)
