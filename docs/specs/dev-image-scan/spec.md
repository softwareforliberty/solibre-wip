# Spec: dev-image-scan

## Summary

The audit's `image vulnerabilities` step scans the development image, the
compilers, linters and tools the build runs in, none of which ships in
`solibre.img`. Its verdict changes without any change to the code: each
time Ubuntu publishes a fix for a pinned package, the same commit that
passed fails, and a vibe can't finish. `python vulnerabilities`
(`pip-audit` over the image's Python tools) has the same problem on a
smaller scale. This task moves both out of the audit into
`scripts/scan-dev-image`, run on a schedule rather than per change, whose
findings feed the pin updates. The audit keeps only checks whose verdict
depends on the code.

## Scope

**In scope:** `scripts/audit`, a new `scripts/scan-dev-image`, their tests
in `tests/scripts/`, the README, and `docs/README.md`'s Specs list.

**Out of scope:** what the scans find and fixing it (the pin updates, and
the librsvg2-bin finding, which vibe 6 decides); scanning what ships (the
vendored sources); setting up the schedule itself, a CI job or a local
one, which the README describes.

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
  needs the network, that it runs on a schedule (weekly) rather than per
  change, and that its findings are fixed by bumping the pins; the
  audit's header comment no longer lists the image scans.
- **R4:** `docs/README.md` lists this spec.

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
