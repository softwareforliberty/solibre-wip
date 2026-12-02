# Covers: dev-image-scan R2
#
# scripts/scan-dev-image runs the development image's vulnerability scans,
# which left the audit, as the audit ran them. A stand-in `dev` records each
# command, and fails the one whose words hold FAILING.

setup() {
  # The scan sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/scan-dev-image
  # Back to bats' own options, which the scan's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  calls="${BATS_TEST_TMPDIR}/calls"
  export calls
  # shellcheck disable=SC2329 # main calls these.
  set_names() { :; }
  # shellcheck disable=SC2329
  dev() {
    printf 'dev %s\n' "$*" >>"${calls}"
    [[ "$*" != *"${FAILING:-no such words}"* ]]
  }
  # A line's date and time, as `date '+%F %T'` prints them.
  stamp='\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\]'
}

@test "it scans the image's file system and its Python tools, as the audit did" {
  run main

  [[ "${status}" -eq 0 ]]
  grep -q '^dev trivy rootfs --quiet --scanners vuln --skip-dirs /os --skip-dirs /proc --skip-dirs /sys /$' \
    "${calls}"
  grep -q '^dev /opt/solibre-python/bin/pip-audit --strict --skip-editable$' \
    "${calls}"
  [[ "${output}" =~ ${stamp}\ ok:\ image\ vulnerabilities\ \([0-9]+\ s\) ]]
  [[ "${output}" =~ ${stamp}\ ok:\ python\ vulnerabilities\ \([0-9]+\ s\) ]]
}

@test "a failed image scan fails the run after the Python scan has run too" {
  FAILING='trivy rootfs' run main

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'==> image vulnerabilities failed ('* ]]
  grep -q 'pip-audit' "${calls}"
}

@test "a failed Python scan fails the run" {
  FAILING='pip-audit' run main

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'==> python vulnerabilities failed ('* ]]
}
