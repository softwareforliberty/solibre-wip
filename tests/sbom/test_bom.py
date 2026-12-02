# Covers: vendor-sbom R1
from __future__ import annotations

from tools.sbom.bom import component, document, kind_of
from tools.sbom.pins import Pin, read_pin

FREETYPE = Pin(
    package="vendor/libraries/org.freetype",
    version="2.15.0",
    sha256="93cd47eb719c325107f2d3cf087d06299e944c3b48a40b55537302304dea1dd5",
    url="https://download.savannah.gnu.org/releases/freetype/freetype-2.15.0.tar.xz",
    cpe="cpe:2.3:a:freetype:freetype:2.15.0:*:*:*:*:*:*:*",
)


def test_each_group_has_its_kind_and_test_data_ships_in_none() -> None:
    assert kind_of("vendor/kernel/org.kernel.linux") == "operating-system"
    assert kind_of("vendor/libraries/org.freetype") == "library"
    assert kind_of("vendor/commands/org.gnu.bash") == "application"
    assert kind_of("vendor/fonts/me.rsms.inter") == "data"
    assert kind_of("vendor/test-data/dev.kdl.spec") is None


def test_a_component_holds_the_pin_and_its_cpe() -> None:
    assert component(FREETYPE) == {
        "type": "library",
        "bom-ref": "vendor/libraries/org.freetype",
        "name": "org.freetype",
        "version": "2.15.0",
        "hashes": [
            {
                "alg": "SHA-256",
                "content": (
                    "93cd47eb719c325107f2d3cf087d06299e944c3b48a40b55537302304dea1dd5"
                ),
            },
        ],
        "externalReferences": [
            {
                "type": "distribution",
                "url": (
                    "https://download.savannah.gnu.org/releases/freetype/"
                    "freetype-2.15.0.tar.xz"
                ),
            },
        ],
        "cpe": "cpe:2.3:a:freetype:freetype:2.15.0:*:*:*:*:*:*:*",
    }


def test_a_component_without_a_cpe_has_no_cpe_field() -> None:
    pin = Pin("vendor/libraries/org.bitmath.mtdev", "1.1.7", "ab", "https://x")

    assert "cpe" not in component(pin)


def test_the_document_is_cyclonedx_with_the_shipped_components_by_name() -> None:
    data = Pin("vendor/test-data/dev.kdl.spec", "2.0.0", "ab", "https://x")
    bash = Pin("vendor/commands/org.gnu.bash", "5.3", "cd", "https://y")

    bom = document([FREETYPE, data, bash])

    components = bom["components"]
    assert bom["bomFormat"] == "CycloneDX"
    assert bom["specVersion"] == "1.5"
    assert isinstance(components, list)
    assert [c["name"] for c in components] == ["org.freetype", "org.gnu.bash"]


def test_a_get_sh_cpe_line_takes_the_version() -> None:
    text = (
        "VERSION=2.15.0\nSHA256=ab\nURL=https://x\n"
        'CPE="cpe:2.3:a:freetype:freetype:${VERSION}:*:*:*:*:*:*:*"\n'
    )

    assert read_pin("p", text).cpe == "cpe:2.3:a:freetype:freetype:2.15.0:*:*:*:*:*:*:*"
