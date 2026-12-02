# Covers: filesystem-hierarchy R11

# Prints the line numbers of the commands that start with $1 in the dry run
# of the make target $2.
command_lines() {
  make --dry-run "$2" | grep -n "^$1" | cut -d: -f1
}

@test "every target that runs the container builds the image first" {
  local target first_build first_run
  for target in build vendor shell smoke-test run run-direct; do
    first_build="$(command_lines 'sh scripts/build-image.sh' "${target}" | head -n 1)"
    first_run="$(command_lines '\. scripts/cleanup.sh && cleanup_init .* && docker run' "${target}" | head -n 1)"

    [[ -n "${first_build}" ]]
    [[ -n "${first_run}" ]]
    ((first_build < first_run))
  done
}
