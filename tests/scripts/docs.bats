# Covers: config-server R77, toolkit-demo R76
#
# scripts/docs.sh builds each bundle's API pages with Doxygen, from a scratch
# tree that holds a bundle's Doxyfile and the headers it covers.

setup() {
  repo="${PWD}"
  work="$(mktemp -d)"
  bundle="${work}/src/org.solibre.config"
  mkdir -p "${bundle}/docs" "${bundle}/core"
  cp "${repo}/src/org.solibre.config/docs/Doxyfile" "${bundle}/docs/"
  cp "${repo}/src/org.solibre.config/config.h" "${bundle}/"
  cp "${repo}/src/org.solibre.config/core/types.h" "${bundle}/core/"
}

teardown() {
  rm -rf "${work}"
}

@test "the docs script builds the config bundle's API pages with no warning" {
  cd "${work}"
  run sh "${repo}/scripts/docs.sh"

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ -s build/docs/org.solibre.config/html/index.html ]]
}

@test "the docs script fails on an undocumented public declaration" {
  sed -i '/^#include "core\/types.h"/a namespace solibre::config {\nint Undocumented(int value);\n}' \
    "${bundle}/config.h"
  cd "${work}"
  run sh "${repo}/scripts/docs.sh"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *Undocumented* ]]
}

@test "the docs script builds nothing for a bundle with no Doxyfile" {
  rm "${bundle}/docs/Doxyfile"
  cd "${work}"
  run sh "${repo}/scripts/docs.sh"

  [[ "${status}" -eq 0 ]]
  [[ ! -e build/docs ]]
}

@test "the Makefile has a docs target that runs the script in the build container" {
  run make -n docs

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"scripts/docs.sh"* ]]
}

# The gate's docs step: it builds the pages only when a commit changes a
# bundle's public header or its Doxyfile.
gate_docs() {
  # shellcheck source=/dev/null
  source "${repo}/scripts/check"
  # The stand-in for the build container: it records that it ran.
  dev() { printf '%s\n' "$*" >>"${work}/ran"; }
  docs_pages "$@"
}

@test "the gate builds the pages when a commit changes a public header" {
  gate_docs README.md src/org.solibre.config/config.h

  [[ "$(cat "${work}/ran")" == "sh scripts/docs.sh" ]]
}

@test "the gate builds the pages when a commit changes a Doxyfile" {
  gate_docs src/org.solibre.config/docs/Doxyfile

  [[ -s "${work}/ran" ]]
}

@test "the gate builds nothing when a commit changes neither" {
  gate_docs README.md src/org.solibre.config/server/main.cc

  [[ ! -e "${work}/ran" ]]
}

# The toolkit's headers sit in include/solibre/toolkit/, below the bundle's
# folder, with the implementation's own in a detail/ folder, which is not
# documented.
toolkit_tree() {
  local include="${work}/src/org.solibre.toolkit/include"
  mkdir -p "${work}/src/org.solibre.toolkit/docs" "${include}"
  cp "${repo}/src/org.solibre.toolkit/docs/Doxyfile" \
    "${work}/src/org.solibre.toolkit/docs/"
  cp -R "${repo}/src/org.solibre.toolkit/include/solibre" "${include}/"
}

@test "the docs script builds the toolkit's API pages from its public headers with no warning" {
  toolkit_tree
  cd "${work}"
  run sh "${repo}/scripts/docs.sh"

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ -s build/docs/org.solibre.toolkit/html/index.html ]]
}

@test "the docs script fails on an undocumented declaration of a nested toolkit header" {
  toolkit_tree
  sed -i '/^#include <cstdint>/a namespace solibre::toolkit {\nint Undocumented(int value);\n}' \
    "${work}/src/org.solibre.toolkit/include/solibre/toolkit/error.h"
  cd "${work}"
  run sh "${repo}/scripts/docs.sh"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *Undocumented* ]]
}

@test "the docs script leaves a toolkit detail header undocumented" {
  toolkit_tree
  mkdir -p "${work}/src/org.solibre.toolkit/include/solibre/toolkit/detail"
  printf 'namespace solibre::toolkit::detail {\nint Internal(int value);\n}\n' \
    >"${work}/src/org.solibre.toolkit/include/solibre/toolkit/detail/internal.h"
  cd "${work}"
  run sh "${repo}/scripts/docs.sh"

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

@test "the gate builds the pages when a commit changes a nested toolkit header" {
  gate_docs src/org.solibre.toolkit/include/solibre/toolkit/error.h

  [[ "$(cat "${work}/ran")" == "sh scripts/docs.sh" ]]
}

@test "the gate builds the pages when a commit changes the toolkit's Doxyfile" {
  gate_docs src/org.solibre.toolkit/docs/Doxyfile

  [[ -s "${work}/ran" ]]
}
