#!/usr/bin/env bash
#
# Task: scans the dev image's packages for known vulnerabilities (CVEs)
#
# Scan for known vulnerabilities (CVEs), whose verdict changes whenever one
# is published, without any change to the code. While Solibre is in early
# development, no CVE check runs in the gate or the audit: run this when a
# package is imported into the project, or when a check across the project
# is asked for. It needs the network, for the scanners' databases.
#
# When:    by hand, on a new package import or when asked; never in the gate.
# How:     run (bash).
# Started: a person or agent.
#
# - The development image, the compilers, linters and tools the build runs
#   in, none of which ships in solibre.img: its file system with Trivy
#   (trivy.yaml, .trivyignore) and its Python tools with pip-audit, for
#   vulnerabilities that have a fixed version. They're fixed by bumping
#   the image's pins (scripts/image-build/print-apt-pins.sh).
# - What ships: the parts list of the vendored packages, from their pins,
#   with Grype (.grype.yaml), and the kernel, which must be the latest
#   release of its series (vendor-sbom). They're fixed by bumping a get.sh.
#
# Usage: scripts/by-hand/scan-dev-image-for-cves.sh
#
# Guides: languages/BASH

set -euo pipefail

# shellcheck source=/dev/null # The audit's functions, checked with it.
source "$(dirname -- "${BASH_SOURCE[0]}")/../on-audit/audit.bash"

# Where the shared container keeps the scanners' databases, which stay there
# until the container is replaced.
readonly SCAN_CACHE=/var/cache/solibre

# Scans the dev image's file system for vulnerabilities that have a fixed
# version: the host saves the image of the tree's inputs, built first when it
# is missing, and Trivy scans the archive in the shared instance, with
# trivy.yaml and .trivyignore (two-instances R46).
image_vulnerabilities() {
  local tag
  tag="$(image_builder --quiet)" || return 1
  # shellcheck disable=SC2016 # The shared instance's shell expands these.
  instance::scan_image "${tag}" trivy.yaml .trivyignore -- sh -c \
    'mkdir -p "$1" && exec trivy image --config trivy.yaml --quiet \
      --scanners vuln --cache-dir "$1/trivy" \
      --input "${SOLIBRE_IMAGE_ARCHIVE}"' sh "${SCAN_CACHE}"
}

# Scans the pinned requirements the dev image's Python environment is
# installed from, which pip-audit reads without installing them, in the shared
# instance (two-instances R46).
python_vulnerabilities() {
  instance::shared docker/requirements.txt -- "${VENV}/pip-audit" --strict \
    --disable-pip --require-hashes -r docker/requirements.txt
}

# Scans the parts list of what ships, made from the vendor pins in a plain
# step of the checkout's instance, with Grype in the shared instance, which
# matches each package by its CPE against NVD, and fails on every finding that
# .grype.yaml doesn't ignore (vendor-sbom R3). Grype's database stays in the
# shared container between runs.
shipped_vulnerabilities() {
  dev "${VENV}/python" -m tools.sbom /os build/sbom.cdx.json || return 1
  # shellcheck disable=SC2016 # The shared instance's shell expands these.
  instance::shared --with build/sbom.cdx.json .grype.yaml -- sh -c \
    'mkdir -p "$1" && GRYPE_DB_CACHE_DIR="$1/grype-db" exec grype \
      --config .grype.yaml sbom:build/sbom.cdx.json' sh "${SCAN_CACHE}"
}

# Fails unless the pinned kernel is the latest release of its series on
# kernel.org, as the kernel is checked by its series, not its CVEs
# (vendor-sbom R5). It reads kernel.org in the shared instance.
kernel_series() {
  local version
  version="$(sed -n 's/^VERSION=//p' vendor/kernel/org.kernel.linux/get.sh)"
  # shellcheck disable=SC2016 # The shared instance's shell expands these.
  instance::shared tools -- sh -c 'releases="$(mktemp -p .)" \
    && curl -fsS https://www.kernel.org/releases.json -o "${releases}" \
    && "$0" -m tools.sbom kernel "$1" "${releases}"' \
    "${VENV}/python" "${version}"
}

main() {
  cd -- "$(git rev-parse --show-toplevel)"
  # The checkout's command first, then the shared instance (State's order).
  start_run command
  instance::open shared || exit

  check 'image vulnerabilities' image_vulnerabilities
  check 'python vulnerabilities' python_vulnerabilities
  check 'shipped vulnerabilities' shipped_vulnerabilities
  check 'kernel series' kernel_series
  step::print_slowest

  # shellcheck disable=SC2154 # The audit's check appends to it.
  if ((${#failed[@]} > 0)); then
    printf 'Failed: %s\n' "${failed[*]}" >&2
    script_fail "${#failed[@]} checks failed: ${failed[*]}"
  fi
}

# Runs only when executed, so the tests can source the functions.
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start "$@"
  main "$@"
fi
