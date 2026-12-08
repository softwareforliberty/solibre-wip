# Covers: config-server R77, toolkit-demo R76, text-editor R35, R36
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

# Makes a scratch repository with three committed headers and a source, and
# goes into it.
header_repo() {
  git init -q "${work}/repo"
  cd "${work}/repo" || return
  mkdir -p src/org.solibre.config/core notes
  printf 'int a;\n' >src/org.solibre.config/config.h
  printf 'int b;\n' >src/org.solibre.config/core/types.h
  printf 'int c;\n' >src/org.solibre.config/core/more.h
  printf 'int d;\n' >src/org.solibre.config/core/main.cc
  git add -A
  git -c user.name=t -c user.email=t@t.invalid -c commit.gpgsign=false \
    commit -qm start
}

# Runs the gate's api docs check on what changed in the scratch repository.
gate_docs_of_changes() {
  # Sourced once a test: the gate's constants are read-only.
  if ! declare -F api_docs_files >/dev/null; then
    # The gate sets its own options and exit trap, which would hide a failure.
    local exit_trap
    exit_trap="$(trap -p EXIT)"
    # shellcheck source=/dev/null
    source "${repo}/scripts/check"
    # Back to bats' own options, which the gate's would replace.
    set +u +o pipefail
    set -e
    eval "${exit_trap}"
  fi
  # The stand-in for the build container: it records that it ran.
  # shellcheck disable=SC2329 # docs_pages calls it.
  dev() { printf '%s\n' "$*" >>"${work}/ran"; }
  local -a docs_files
  mapfile -t docs_files < <(api_docs_files)
  docs_pages "${docs_files[@]}"
}

# Covers: gate-speed-2 R6
@test "the gate builds the pages when a header is deleted, staged or not" {
  header_repo
  rm src/org.solibre.config/config.h
  gate_docs_of_changes
  [[ -s "${work}/ran" ]]
  rm "${work}/ran"
  git rm -q src/org.solibre.config/core/types.h
  git restore --source=HEAD src/org.solibre.config/config.h
  gate_docs_of_changes
  [[ -s "${work}/ran" ]]
}

# Covers: gate-speed-2 R6
@test "the gate builds the pages when a header moves out from under src/" {
  header_repo
  git mv src/org.solibre.config/core/more.h notes/more.txt
  gate_docs_of_changes
  [[ -s "${work}/ran" ]]
}

# Covers: gate-speed-2 R6
@test "the gate builds the pages when a header changes unstaged" {
  header_repo
  echo 'int z;' >>src/org.solibre.config/core/types.h
  gate_docs_of_changes
  [[ -s "${work}/ran" ]]
}

# Covers: gate-speed-2 R6
@test "deleting a source that isn't a header builds no pages" {
  header_repo
  git rm -q src/org.solibre.config/core/main.cc
  gate_docs_of_changes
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

@test "the toolkit's API pages hold AreaText and TextArea" {
  toolkit_tree
  cd "${work}"
  run sh "${repo}/scripts/docs.sh"

  [[ "${status}" -eq 0 ]]
  [[ -s build/docs/org.solibre.toolkit/html/classsolibre_1_1toolkit_1_1AreaText.html ]]
  [[ -s build/docs/org.solibre.toolkit/html/classsolibre_1_1toolkit_1_1TextArea.html ]]
}

@test "the toolkit's reference page names every class of its public headers" {
  local page="${repo}/src/org.solibre.toolkit/docs/reference.md"
  local class missing=''
  while read -r class; do
    grep -q "\`${class}\`" "${page}" || missing+=" ${class}"
  done < <(grep -h -o 'class SOLIBRE_TOOLKIT_EXPORT [A-Za-z]*' \
    "${repo}"/src/org.solibre.toolkit/include/solibre/toolkit/*.h | cut -d' ' -f3)

  [[ -z "${missing}" ]] || {
    echo "missing:${missing}"
    false
  }
}

@test "toolkit.h includes every public header of the toolkit but its export macros" {
  local header name missing=''
  for header in "${repo}"/src/org.solibre.toolkit/include/solibre/toolkit/*.h; do
    name="${header##*/}"
    [[ "${name}" == toolkit.h || "${name}" == export.h ]] && continue
    grep -q "<solibre/toolkit/${name}>" \
      "${repo}/src/org.solibre.toolkit/include/solibre/toolkit/toolkit.h" \
      || missing+=" ${name}"
  done

  [[ -z "${missing}" ]] || {
    echo "missing:${missing}"
    false
  }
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

# Covers: desktop R64
@test "the desktop's and Files' folders each hold the five pages, and each README links the other four" {
  local bundle page
  for bundle in desktop files; do
    for page in README tutorial how-to reference explanation; do
      [[ -s "${repo}/src/org.solibre.${bundle}/docs/${page}.md" ]]
    done
    for page in tutorial how-to reference explanation; do
      grep -qF "(${page}.md)" "${repo}/src/org.solibre.${bundle}/docs/README.md"
    done
    grep -qF '(../../../docs/specs/desktop/spec.md)' "${repo}/src/org.solibre.${bundle}/docs/README.md"
    grep -qF '(../../../docs/specs/desktop/design.md)' "${repo}/src/org.solibre.${bundle}/docs/README.md"
    grep -qF '(../../../docs/README.md)' "${repo}/src/org.solibre.${bundle}/docs/README.md"
  done
}

# Covers: desktop R64
@test "docs/README.md links every page of the desktop and of Files, this spec's folder and the decision records" {
  local bundle page record
  for bundle in desktop files; do
    for page in README tutorial how-to reference explanation; do
      grep -qF "(../src/org.solibre.${bundle}/docs/${page}.md)" "${repo}/docs/README.md"
    done
  done
  grep -qF '(specs/desktop/)' "${repo}/docs/README.md"
  for record in "${repo}"/docs/adr/*.md; do
    grep -qF "(adr/$(basename "${record}"))" "${repo}/docs/README.md"
  done
}

# Covers: desktop R64
@test "every link between the new pages and to the specs points at a file that exists" {
  local page target
  for page in "${repo}"/src/org.solibre.desktop/docs/*.md "${repo}"/src/org.solibre.files/docs/*.md \
    "${repo}"/docs/README.md; do
    while IFS= read -r target; do
      [[ -e "$(dirname "${page}")/${target%%#*}" ]]
    done < <(grep -oE '\]\([^)#]+(#[^)]*)?\)' "${page}" | sed -E 's/^\]\(//; s/\)$//' | grep -vE '^(https?:|mailto:)')
  done
}

# Covers: desktop R64
# shellcheck disable=SC2016 # The patterns hold backticks, which the pages do.
@test "the display, demo and toolkit pages no longer say the demo is titled Demo or started by the startup file" {
  run grep -rnE 'titled `Demo`|titled `Demo \(|startup file starts (only )?the demo|`app "org.solibre.demo"`.*(demo|Demo)' \
    "${repo}/src/org.solibre.demo/docs" "${repo}/src/org.solibre.toolkit/docs" \
    "${repo}/src/org.solibre.display/docs"

  [[ "${status}" -eq 1 ]]
  grep -qF 'Toolkit Demo' "${repo}/src/org.solibre.demo/docs/reference.md"
}

# Covers: desktop R64
@test "Files' docs say it has no window limit of its own, the display's 256 windows and the 64 MiB pixel budget" {
  grep -qiE 'no limit of its own|none of its own' "${repo}/src/org.solibre.files/docs/how-to.md"
  grep -qF '256' "${repo}/src/org.solibre.files/docs/how-to.md"
  grep -qF '64 MiB' "${repo}/src/org.solibre.files/docs/how-to.md"
  grep -qF '256' "${repo}/src/org.solibre.files/docs/reference.md"
  grep -qF '64 MiB' "${repo}/src/org.solibre.files/docs/reference.md"
}

# Covers: text-editor R35, R38
# shellcheck disable=SC2016 # The pattern holds backticks, which the page does.
@test "Files' docs say a document opens in Text Editor, and its explanation covers browse/" {
  local page
  for page in README how-to reference; do
    grep -qF 'Text Editor' "${repo}/src/org.solibre.files/docs/${page}.md"
  done
  run grep -rnE 'Opening a document does nothing|opens folders, not documents|only looks' \
    "${repo}/src/org.solibre.files/docs"
  [[ "${status}" -eq 1 ]]
  grep -qF '`browse/`' "${repo}/src/org.solibre.files/docs/explanation.md"
  grep -qF 'FolderView' "${repo}/src/org.solibre.files/docs/explanation.md"
  grep -qF 'Save and Open windows' "${repo}/src/org.solibre.files/docs/explanation.md"
}

# Covers: text-editor R35
@test "Text Editor's folder holds the five pages, its README links the other four, the spec and the design, and docs/README.md links them and the spec's folder" {
  local page
  for page in README tutorial how-to reference explanation; do
    [[ -s "${repo}/src/org.solibre.text-editor/docs/${page}.md" ]]
    grep -qF "(../src/org.solibre.text-editor/docs/${page}.md)" "${repo}/docs/README.md"
  done
  for page in tutorial how-to reference explanation; do
    grep -qF "(${page}.md)" "${repo}/src/org.solibre.text-editor/docs/README.md"
  done
  grep -qF '(../../../docs/specs/text-editor/spec.md)' "${repo}/src/org.solibre.text-editor/docs/README.md"
  grep -qF '(../../../docs/specs/text-editor/design.md)' "${repo}/src/org.solibre.text-editor/docs/README.md"
  grep -qF '(../../../docs/README.md)' "${repo}/src/org.solibre.text-editor/docs/README.md"
  grep -qF '(specs/text-editor/)' "${repo}/docs/README.md"
}

# Covers: text-editor R38
@test "desktop's Edition layout carries its Now: text-editor line and a change log row" {
  local spec="${repo}/docs/specs/desktop/spec.md"
  grep -qF 'Now: text-editor R31' "${spec}"
  grep -qE '^\| 2026-12-08 \| Edition layout \|' "${spec}"
}

# Covers: text-editor R35
@test "every link of Text Editor's pages points at a file that exists" {
  local page target
  for page in "${repo}"/src/org.solibre.text-editor/docs/*.md; do
    while IFS= read -r target; do
      [[ -e "$(dirname "${page}")/${target%%#*}" ]]
    done < <(grep -oE '\]\([^)#]+(#[^)]*)?\)' "${page}" | sed -E 's/^\]\(//; s/\)$//' | grep -vE '^(https?:|mailto:)')
  done
}

# Covers: text-editor R38
@test "desktop's R55 and Files window carry their Now: text-editor lines and a change log row" {
  local spec="${repo}/docs/specs/desktop/spec.md"
  run grep -c 'Now: text-editor R17' "${spec}"
  [[ "${output}" -ge 2 ]]
  grep -qE '^\| 2026-12-07 \| R55, Files window \|' "${spec}"
  run grep -nF 'Opening a document does nothing' "${spec}"
  [[ "${status}" -eq 1 ]]
}
