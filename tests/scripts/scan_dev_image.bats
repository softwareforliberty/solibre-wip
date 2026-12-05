# Covers: dev-image-scan R2; two-instances R5, R46
#
# scripts/scan-dev-image runs the development image's vulnerability scans,
# which left the audit, as the audit ran them. A fake of Instance's library
# records each call, and fails the one whose words hold FAILING.

# Prints the calls the case logged on one line, without the line
# continuations of the scripts the shared instance runs.
flat_calls() {
  tr -d '\134' <"${calls}" | tr -s ' \n' '  '
}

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
  disk_floor() { :; }
  # shellcheck disable=SC2329
  image_builder() {
    printf 'build-image %s\n' "$*" >>"${calls}"
    printf 'the-dev-image:0123456789ab\n'
  }
  # shellcheck disable=SC2329
  instance::open() {
    printf 'open %s\n' "$*" >>"${calls}"
  }
  # shellcheck disable=SC2329
  instance::step() {
    printf 'step %s\n' "$*" >>"${calls}"
    [[ "$*" != *"${FAILING:-no such words}"* ]]
  }
  # shellcheck disable=SC2329
  instance::shared() {
    printf 'shared %s\n' "$*" >>"${calls}"
    [[ "$*" != *"${FAILING:-no such words}"* ]]
  }
  # shellcheck disable=SC2329
  instance::scan_image() {
    printf 'scan-image %s\n' "$*" >>"${calls}"
    [[ "$*" != *"${FAILING:-no such words}"* ]]
  }
  # A line's date and time, as `date '+%F %T'` prints them.
  stamp='\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\]'
}

# Covers: two-instances R46
@test "it opens the checkout's command, then the shared instance, and runs no container of its own" {
  run main

  [[ "${status}" -eq 0 ]]
  run grep -n '^open' "${calls}"
  [[ "${lines[0]}" == "1:open command" ]]
  [[ "${lines[1]}" == "2:open shared" ]]
  run grep -nE '(^|[^[:alnum:]_./-])docker ' scripts/scan-dev-image
  [[ "${status}" -eq 1 ]]
}

# Covers: two-instances R46
@test "it scans the saved image of the tree's inputs with Trivy, its config and its ignore file" {
  run main

  [[ "${status}" -eq 0 ]]
  grep -q '^build-image --quiet$' "${calls}"
  flat="$(flat_calls)"
  [[ "${flat}" == *"scan-image the-dev-image:0123456789ab trivy.yaml .trivyignore -- sh -c "* ]]
  [[ "${flat}" == *'trivy image --config trivy.yaml --quiet --scanners vuln'* ]]
  # shellcheck disable=SC2016 # The shared instance's shell expands it.
  [[ "${flat}" == *'--input "${SOLIBRE_IMAGE_ARCHIVE}"'* ]]
}

# Covers: two-instances R46
@test "it checks the pinned requirements with pip-audit, without installing them, in the shared instance" {
  run main

  [[ "${status}" -eq 0 ]]
  grep -qx 'shared docker/requirements.txt -- /opt/solibre-python/bin/pip-audit --strict --disable-pip --require-hashes -r docker/requirements.txt' \
    "${calls}"
}

@test "a failed image scan fails the run after the Python scan has run too" {
  FAILING='trivy image' run main

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'==> image vulnerabilities failed ('* ]]
  grep -q 'pip-audit' "${calls}"
}

@test "a failed Python scan fails the run" {
  FAILING='pip-audit' run main

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'==> python vulnerabilities failed ('* ]]
}

# Covers: vendor-sbom R3, two-instances R46
@test "it writes the shipped packages' parts list in a plain step, then scans it with Grype in the shared instance" {
  run main

  [[ "${status}" -eq 0 ]]
  grep -qx 'step plain -- /opt/solibre-python/bin/python -m tools.sbom /os build/sbom.cdx.json' \
    "${calls}"
  flat="$(flat_calls)"
  # shellcheck disable=SC2016 # The shared instance's shell expands it.
  [[ "${flat}" == *'shared --with build/sbom.cdx.json .grype.yaml -- sh -c '*'GRYPE_DB_CACHE_DIR="$1/grype-db" exec grype --config .grype.yaml sbom:build/sbom.cdx.json'*' sh /var/cache/solibre'* ]]
  [[ "$(grep -n 'tools.sbom /os' "${calls}" | cut -d: -f1)" -lt "$(grep -n '^shared --with' "${calls}" | cut -d: -f1)" ]]
}

# Covers: vendor-sbom R3
@test "a finding in the shipped packages fails the run" {
  FAILING='grype' run main

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'==> shipped vulnerabilities failed ('* ]]
}

# Covers: vendor-sbom R3
@test "a parts list that can't be made fails the run and Grype doesn't run" {
  FAILING='tools.sbom /os' run main

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'==> shipped vulnerabilities failed ('* ]]
  run grep -c '^shared --with' "${calls}"
  [[ "${output}" -eq 0 ]]
}

# Covers: vendor-sbom R5, two-instances R46
@test "it checks the pinned kernel is the latest of its series on kernel.org, in the shared instance" {
  FAILING='tools.sbom kernel' run main

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'==> kernel series failed ('* ]]
  flat="$(flat_calls)"
  [[ "${flat}" == *'shared tools -- sh -c '* ]]
  # shellcheck disable=SC2016 # The shared instance's shell expands it.
  [[ "${flat}" == *'curl -fsS https://www.kernel.org/releases.json -o "${releases}"'* ]]
  # The kernel's pinned version, from its get.sh, ends the call.
  [[ "${flat}" =~ \ /opt/solibre-python/bin/python\ [0-9]+\.[0-9]+\.[0-9]+\ $ ]]
}

# Covers: two-instances R1, R34
@test "the kernel series check writes the release list in the call's own folder, which the call removes" {
  FAILING='tools.sbom kernel' run main

  flat="$(flat_calls)"
  # shellcheck disable=SC2016 # The shared instance's shell expands it.
  [[ "${flat}" == *'releases="$(mktemp -p .)"'* ]]
}

# Covers: dev-image-scan R2
@test "it prints one line a check and exits 0 when all four pass" {
  run main

  [[ "${status}" -eq 0 ]]
  for name in 'image vulnerabilities' 'python vulnerabilities' \
    'shipped vulnerabilities' 'kernel series'; do
    [[ "${output}" =~ ${stamp}\ ok:\ ${name}\ \([0-9]+\ s\) ]]
  done
}
