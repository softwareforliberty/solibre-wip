# Spec: vendor-sbom

## Summary

What ships in `solibre.img` is built from the upstream sources each
`vendor/<group>/<package>/get.sh` pins: the kernel, musl, Bash, toybox,
FreeType, HarfBuzz, libinput and the rest. They are not installed
packages, so no scan of a file system sees them, and nothing compares
their versions with known vulnerabilities. This task generates a parts
list (SBOM) of the image from the pins, so it can't drift from them, with
the identifiers a scanner matches by, and scans it with the development
image's scans (dev-image-scan), on request: when a package is imported, or
when a check across the project is asked for. While Solibre is in early
development no CVE check runs in the gate or the audit. The kernel gets a
rule of its own, as its CNA publishes a CVE for most fixes.

## Scope

**In scope:** a generator of the SBOM from the `get.sh` pins, each
package's identifier beside its `VERSION` in its `get.sh`, the scan, their
tests, the README, `docs/README.md`'s Specs list, and the research notes
in `research/`.

**Out of scope:** the development image's own packages (dev-image-scan);
fixing what the scan finds, which is a pin bump of its own; the licence
review, though it may read the same list later.

## Definitions

- **Pin:** a `get.sh`'s `VERSION`, `SHA256` and `URL`, with `${VERSION}`
  and its parameter expansions in the URL expanded.
- **Component:** one entry of the SBOM, one per `get.sh`.
- **Identifier:** what a scanner matches a component by: a CPE 2.3 name
  or a purl.

## Requirements

- **R1:** A generator writes the SBOM, as CycloneDX JSON, from the pins:
  a component per `get.sh` with its name, version, source URL and
  SHA-256, its kind (the kernel an operating system, fonts data, the rest
  libraries or applications), and its identifier when its `get.sh` has
  one.
  - Accept: every `get.sh` is a component, with the version and hash it
    pins; a URL with `${VERSION%%.*}` is expanded as the shell would.
- **R2:** Each code package's `get.sh` holds its identifier beside its
  `VERSION`; a package with none says why on a comment line, so a missing
  one is a choice, not an omission. A test checks every code package has
  one or the other.
- **R3:** The scan of the SBOM runs with `scripts/scan-dev-image`'s, on
  request, with Grype, and fails on every finding not listed in
  `.grype.yaml`'s ignore rules, each with its reason and the date to look
  again. Matched by CPE against NVD, a finding carries no fixed version,
  so "fixed versions only" would never fail.
- **R4:** Withdrawn (see the change log): no CVE check runs in the audit.
- **R5:** The kernel is left out of the CVE scan (its `get.sh` says why,
  under R2) and reported instead by its stable series: the scan fails when
  the pinned release isn't the latest of its series on kernel.org, naming
  the latest.
- **R6:** The README says how to read the scan's findings and fix one by
  a pin bump; `docs/README.md` lists this spec.

## Interfaces

- The generator writes `build/sbom.cdx.json`, and is run by the build.
- `get.sh`: a new identifier line, such as
  `CPE=cpe:2.3:a:freetype:freetype:${VERSION}:*:*:*:*:*:*:*`.

## Constraints

- Vendor sources stay unmodified; `get.sh` is ours.
- The generator is a Python tool under `tools/`, with a pure core and its
  tests, as the other tools are.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-02 | Q1, R1, R2, R3 | Answered: Grype scans the CycloneDX SBOM, matching each component by the CPE 2.3 its `cpe` field declares (NVD's part, vendor and product, the pinned version, the rest `*`). A code package with no NVD CPE (libunibreak, SheenBidi, mtdev, libevdev, xkeyboard-config) says so in its `get.sh`; libc++ takes `llvm:llvm`. | `research/scanners.md`: Trivy skips `pkg:generic` components; OSV-Scanner needs an OSV ecosystem; cve-bin-tool's last release is from 2024. |
| 2026-12-02 | R3, R4 | Fail on every finding not in `.grype.yaml`'s dated ignore rules; the audit scans only the changed packages. | A Grype run on 2026-12-02 matched musl 1.2.6 (CVE-2026-40200, CVE-2026-6042) and libinput 1.32.0 (CVE-2026-35094) by CPE, each with no fix state: NVD gives none. |
| 2026-12-02 | R3, R4 | R4 withdrawn; the scan runs on request, when a package is imported or a check is asked for, not on a schedule. | The user's decision: in early development, with no one using Solibre, CVE checks wasted time and failed gates and audits. |
| 2026-12-02 | R5 | The kernel by its stable series only, no longer pending research. | The user's choice: NVD lists 19,952 CVEs against the kernel by version and no scanner filters them by config. |
