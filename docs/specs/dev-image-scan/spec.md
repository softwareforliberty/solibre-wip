# Spec: dev-image-scan

## Summary

The audit's `image vulnerabilities` step scans the development image, the
compilers, linters and tools the build runs in, none of which ships in
`solibre.img`. Its verdict changes without any change to the code: each
time Ubuntu publishes a fix for a pinned package, the same commit that
passed fails, and a vibe can't finish. `python vulnerabilities`
(`pip-audit` over the image's Python tools) has the same problem on a
smaller scale. This task moves both out of the audit into
`scripts/scan-dev-image`, run on request (when a package is imported, or
a check is asked for) rather than per change, whose findings feed the pin
updates. The audit keeps only checks whose verdict depends on the code.

## Scope

**In scope:** `scripts/audit`, new `scripts/scan-dev-image` and
`scripts/apt-pin-versions`, their tests in `tests/scripts/`, the README,
and `docs/README.md`'s Specs list.

**Out of scope:** what the scans find and fixing it (the pin updates, and
the librsvg2-bin finding, which vibe 6 decides); scanning what ships (the
vendored sources).

## Definitions

- **Image scans:** the checks `image vulnerabilities` (`trivy rootfs`
  over the development image, with `trivy.yaml` and `.trivyignore`) and
  `python vulnerabilities` (`pip-audit --strict --skip-editable` over its
  Python tools), as the audit runs them before this task.

## Requirements

- **R1:** `scripts/audit` no longer runs the image scans; every other step
  runs as before.
  - Accept: the audit's `main` names neither check.
- **R2:** `scripts/scan-dev-image` runs the image scans, each as the audit
  ran it, with the same configuration, as checks with the audit's start
  and end lines, and fails when either fails.
  - Accept: with stand-in tools, a failing `trivy` fails the script after
    `pip-audit` has run too, and both passing passes it.
- **R3:** The README says what `scripts/scan-dev-image` checks, that it
  needs the network, that no CVE check runs in the gate or the audit, that
  it runs when a package is imported or a check is asked for, and that its
  findings are fixed by bumping the pins; the
  audit's header comment no longer lists the image scans.
- **R4:** `docs/README.md` lists this spec.
- **R5:** `scripts/apt-pin-versions` prints, for each apt package the
  Dockerfile pins (`<name>=<version>` outside `ENV`, `ARG` and comment
  lines, and not a 64-digit checksum), one line `<name> <pinned>
  <current>`, where `<current>` is the version the base image's archive
  offers now, as `apt-cache policy` gives it, in a container of the base
  image `FROM ubuntu:24.04@…` names, with the network; `-` when this
  architecture's archive has no such package. Lines are sorted by name, a
  package pinned twice is printed once, and the run fails only when the
  container or apt does.
  - Accept: with a stand-in docker, a pin whose archive version moved
    prints both versions, one that didn't prints the same twice, and one
    the archive lacks prints `-`.
- **R6:** The README says how to bump the pins with it: run it, change each
  pin whose versions differ, rebuild, and run the gate.

## Interfaces

- `scripts/scan-dev-image`: no arguments; exit status 0 when both scans
  pass, 1 otherwise.

## Constraints

- Bash, to the guides `scripts/audit` names. `trivy.yaml` and
  `.trivyignore` are unchanged.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-02 | Summary, Scope, R3 | On request (a package imported, or a check asked for), not on a schedule. | The user's decision: in early development, with no one using Solibre, CVE checks wasted time and failed gates and audits. |
| 2026-12-02 | R5, R6, Scope | `scripts/apt-pin-versions` and the README's pin bump. | The scans' findings are fixed by bumping the pins (part D of the vulnerability scans note); the archive's current versions were looked up by hand. |
| 2026-12-05 | R2, R5 | R5's container of the base image is replaced by two-instances R45, and with it R5's `<current>` (now the newer of the arm64 and amd64 archives'), its `-` (now when neither archive has the package) and its failing only when the container or apt does (now also on a release mismatch); R2's scans in the audit's networked containers by R46, Trivy scanning the dev image's saved archive instead of its running file system and pip-audit the pinned requirements instead of the installed environment. | two-instances R43. |
