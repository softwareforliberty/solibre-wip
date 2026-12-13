"""Fixtures of the fuzz runner's tests."""

from __future__ import annotations

import subprocess
from pathlib import Path

import pytest

# A harness with a branch for each of the first bytes, so a run finds new
# coverage at once, that traps on an input starting `BUG`.
_HARNESS = """
#include <cstddef>
#include <cstdint>
#include <cstdlib>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
#ifndef SAFE
  if (size >= 3 && data[0] == 'B' && data[1] == 'U' && data[2] == 'G') {
    std::abort();
  }
#endif
  int found = 0;
  for (size_t i = 0; i < size && i < 4; ++i) {
    if (data[i] > 'm') ++found;
    if (data[i] % 7 == 0) found += 2;
  }
  return found < 0;
}
"""


def _compile(folder: Path, name: str, *flags: str) -> Path:
    source = folder / "harness.cc"
    source.write_text(_HARNESS, encoding="utf-8")
    built = folder / name
    subprocess.run(  # noqa: S603 - a fixed compiler command
        ["clang++-18", "-fsanitize=fuzzer,address", *flags, "-o", built, source],  # noqa: S607
        check=True,
    )
    return built


@pytest.fixture(scope="module")
def program(tmp_path_factory: pytest.TempPathFactory) -> Path:
    """Compile the tiny harness once, with libFuzzer and AddressSanitizer."""
    return _compile(tmp_path_factory.mktemp("crashing"), "harness")


@pytest.fixture(scope="module")
def safe_program(tmp_path_factory: pytest.TempPathFactory) -> Path:
    """Compile the same harness without its crash, which a search would find."""
    return _compile(tmp_path_factory.mktemp("safe"), "harness", "-DSAFE")
