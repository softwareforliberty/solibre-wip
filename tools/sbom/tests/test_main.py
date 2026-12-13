# Covers: vendor-sbom R1, R2
from __future__ import annotations

import json
from pathlib import Path

import pytest

from tools.sbom.__main__ import main

ROOT = Path(__file__).resolve().parents[3]


def write_get(root: Path, package: str, lines: str) -> None:
    folder = root / package
    folder.mkdir(parents=True)
    (folder / "get.sh").write_text(
        f"VERSION=1.0\nSHA256=ab\nURL=https://x.invalid/{package}\n{lines}",
        encoding="utf-8",
    )


def test_the_sbom_lists_every_shipped_package_of_the_tree(tmp_path: Path) -> None:
    write_get(tmp_path, "vendor/libraries/org.a", "CPE=cpe:2.3:a:a:a:${VERSION}\n")
    write_get(tmp_path, "vendor/fonts/me.b", "")
    write_get(tmp_path, "vendor/test-data/dev.c", "")
    out = tmp_path / "build" / "sbom.cdx.json"

    assert main([str(tmp_path), str(out)]) == 0

    bom = json.loads(out.read_text(encoding="utf-8"))
    assert [c["name"] for c in bom["components"]] == ["me.b", "org.a"]
    assert bom["components"][1]["cpe"] == "cpe:2.3:a:a:a:1.0"


def test_a_code_package_with_no_cpe_and_no_reason_fails_and_names_it(
    tmp_path: Path,
    capsys: pytest.CaptureFixture[str],
) -> None:
    write_get(tmp_path, "vendor/libraries/org.a", "")
    write_get(tmp_path, "vendor/commands/org.b", "# No CPE: NVD has none.\n")
    out = tmp_path / "sbom.json"

    assert main([str(tmp_path), str(out)]) == 1

    assert capsys.readouterr().err == (
        "sbom: vendor/libraries/org.a: no CPE line and no '# No CPE:' reason\n"
    )
    assert not out.exists()


def test_packages_named_after_the_output_are_the_only_ones_listed(
    tmp_path: Path,
) -> None:
    write_get(tmp_path, "vendor/libraries/org.a", "CPE=cpe:2.3:a:a:a:${VERSION}\n")
    write_get(tmp_path, "vendor/libraries/org.b", "CPE=cpe:2.3:a:b:b:${VERSION}\n")
    out = tmp_path / "sbom.json"

    assert main([str(tmp_path), str(out), "vendor/libraries/org.b"]) == 0

    bom = json.loads(out.read_text(encoding="utf-8"))
    assert [c["name"] for c in bom["components"]] == ["org.b"]


def test_the_kernel_check_passes_the_latest_of_its_series_and_fails_otherwise(
    tmp_path: Path,
    capsys: pytest.CaptureFixture[str],
) -> None:
    releases = tmp_path / "releases.json"
    releases.write_text(
        json.dumps({"releases": [{"moniker": "stable", "version": "7.3.5"}]}),
        encoding="utf-8",
    )

    assert main(["kernel", "7.3.5", str(releases)]) == 0
    assert main(["kernel", "7.3.3", str(releases)]) == 1
    assert capsys.readouterr().err == (
        "sbom: kernel 7.3.3 is not the latest of the 7.3 series: 7.3.5\n"
    )


def test_a_wrong_use_prints_the_usage(capsys: pytest.CaptureFixture[str]) -> None:
    assert main([]) == 2
    assert capsys.readouterr().err == (
        "usage: sbom ROOT OUT [PACKAGE...] | sbom kernel VERSION RELEASES\n"
    )


def test_every_code_package_of_the_project_has_a_cpe_or_a_reason(
    tmp_path: Path,
) -> None:
    assert main([str(ROOT), str(tmp_path / "sbom.json")]) == 0
