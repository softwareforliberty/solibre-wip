# Covers: two-instances R25
#
# The sandbox tests of the image, run in each instance's container by one
# `docker exec`, from the host's bats-core. It checks what no test inside a
# container can: that running them creates and removes no container, and
# leaves the project's containers and volumes as they were. It runs only
# docker, and writes only under BATS_TEST_TMPDIR. The check names the two
# containers in SOLIBRE_INSTANCE_CONTAINER (a checkout instance's, a child
# worktree's parent's) and SOLIBRE_SHARED_CONTAINER, and without them this
# fails: it never skips.

readonly SANDBOX_TESTS=/usr/local/libexec/solibre/sandbox-tests
readonly PROJECT_NAME="${SOLIBRE_SHARED_CONTAINER%-shared}"

setup() {
  if [[ -z "${SOLIBRE_INSTANCE_CONTAINER:-}" || -z "${SOLIBRE_SHARED_CONTAINER:-}" ]]; then
    printf 'SOLIBRE_INSTANCE_CONTAINER and SOLIBRE_SHARED_CONTAINER must name the two containers\n' >&2
    return 1
  fi
}

# Prints the names of the project's containers and volumes, as docker lists
# them.
project_names() {
  docker ps --all --filter "name=${PROJECT_NAME}" --format 'container {{.Names}}'
  docker volume ls --filter "name=${PROJECT_NAME}" --format 'volume {{.Name}}'
}

# Runs the sandbox tests in a container, and checks that docker made and
# removed no container while they ran, and that the project's names are the
# same after.
tests_in() {
  local container="$1" before after started finished
  before="$(project_names)"
  printf -v started '%(%s)T' -1
  run docker exec "${container}" "${SANDBOX_TESTS}"
  if [[ "${status}" -ne 0 ]]; then
    printf '%s\n' "${output}"
    return 1
  fi
  printf -v finished '%(%s)T' -1
  # Docker ORs the type filters: a container or a volume made or removed.
  run docker events --since "${started}" --until "${finished}" \
    --filter type=container --filter type=volume \
    --filter event=create --filter event=destroy \
    --format '{{.Type}} {{.Action}} {{.Actor.Attributes.name}}'
  [[ "${status}" -eq 0 ]]
  if [[ -n "${output}" ]]; then
    printf 'creation events while the sandbox tests ran:\n%s\n' "${output}" >&2
    return 1
  fi
  after="$(project_names)"
  if [[ "${after}" != "${before}" ]]; then
    printf 'the project names changed:\nbefore:\n%s\nafter:\n%s\n' \
      "${before}" "${after}" >&2
    return 1
  fi
}

@test "the sandbox tests pass in the checkout instance's container, which no step makes or removes" {
  tests_in "${SOLIBRE_INSTANCE_CONTAINER}"
}

@test "the sandbox tests pass in the shared container, which no step makes or removes" {
  tests_in "${SOLIBRE_SHARED_CONTAINER}"
}
