# Covers: filesystem-hierarchy R11

# Prints the line numbers of the commands that start with $1 in the dry run
# of the make target $2.
command_lines() {
  make --dry-run "$2" | grep -n "^$1" | cut -d: -f1
}

@test "every target that runs the container builds the image first" {
  local target first_build first_run
  for target in build shell smoke-test run run-direct; do
    first_build="$(command_lines 'sh scripts/build-image.sh' "${target}" | head -n 1)"
    first_run="$(command_lines '\. scripts/cleanup.sh && cleanup_init .* && docker run' "${target}" | head -n 1)"

    [[ -n "${first_build}" ]]
    [[ -n "${first_run}" ]]
    ((first_build < first_run))
  done
}

# Covers: shared-store R11
@test "the vendor target builds the image before the script that fills the volumes" {
  local first_build first_fill
  first_build="$(command_lines 'sh scripts/build-image.sh' vendor | head -n 1)"
  first_fill="$(command_lines 'sh scripts/fill-vendor.sh' vendor | head -n 1)"

  [[ -n "${first_build}" ]]
  [[ -n "${first_fill}" ]]
  ((first_build < first_fill))
}

# Covers: two-instances R17
@test "the image pins bubblewrap and util-linux, which holds setpriv" {
  run grep -E '^[[:space:]]+(bubblewrap=0\.9\.0-1ubuntu0\.3|util-linux=[0-9][^ ]*)( \\)?$' Dockerfile
  [[ "${#lines[@]}" -eq 2 ]]
}

# Covers: two-instances R17
@test "the image holds the step sandbox, and the instance's profile and capabilities" {
  grep -qE '^COPY .*docker/step-sandbox/step-sandbox /usr/local/libexec/solibre/step-sandbox$' Dockerfile
  grep -qE '^COPY docker/instance/ /usr/local/share/solibre/instance/$' Dockerfile
  grep -qE '^COPY .*docker/step-sandbox/sandbox-tests /usr/local/libexec/solibre/sandbox-tests$' Dockerfile
  grep -qE '^COPY docker/step-sandbox/tests/ /usr/local/libexec/solibre/sandbox-tests.d/$' Dockerfile
  [[ -x docker/step-sandbox/sandbox-tests ]]
  [[ -f docker/step-sandbox/tests/sandbox.bats ]]
  [[ -f docker/step-sandbox/tests/shared.bats ]]
  [[ -x docker/step-sandbox/step-sandbox ]]
  [[ -f docker/instance/seccomp.json ]]
  [[ "$(cat docker/instance/capabilities)" == $'SYS_ADMIN\nNET_ADMIN' ]]
}

# Covers: two-instances R17
@test "the docker context lets the sandbox and the instance's files in" {
  grep -qxF '!docker/step-sandbox/' .dockerignore
  grep -qxF '!docker/instance/' .dockerignore
}

# Covers: two-instances R42
@test "the image's title is the dev image's name" {
  # The name is spelled in two parts, as only the Dockerfile's label may spell it.
  local name=software'forliberty-solibre-os-dev'
  grep -qF "org.opencontainers.image.title=\"${name}\"" Dockerfile
}

# Covers: two-instances R17
@test "the seccomp profile is Docker's default with pivot_root in the CAP_SYS_ADMIN group" {
  # The hash is of Docker 29.9.3's default.json (moby/profiles/seccomp v0.2.4),
  # read as JSON with its keys sorted.
  local want=20ef2b6bfd980e7dd56a971d9ec0d71bc0f2d1184415f2d968a19bbcff9ee2b2
  run /opt/solibre-python/bin/python -I -c '
import hashlib, json, sys
profile = json.load(open(sys.argv[1]))
groups = [g for g in profile["syscalls"]
          if g.get("includes", {}).get("caps") == ["CAP_SYS_ADMIN"]
          and "pivot_root" in g["names"]]
assert len(groups) == 1, "pivot_root is not in exactly one CAP_SYS_ADMIN group"
groups[0]["names"].remove("pivot_root")
text = json.dumps(profile, sort_keys=True, separators=(",", ":"))
print(hashlib.sha256(text.encode()).hexdigest())
' docker/instance/seccomp.json
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "${want}" ]]
}
