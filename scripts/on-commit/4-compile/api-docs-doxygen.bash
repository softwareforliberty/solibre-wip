# shellcheck shell=bash
#
# Task: builds the API pages with Doxygen, failing on any warning
#
# The API pages of the public headers, built as make docs builds them,
# with every Doxygen warning a failure.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: api docs

# Builds every bundle's API pages with
# scripts/during-make/docs-build-api-pages-doxygen.sh, which fails on a public
# declaration that has no doc comment (config-service R77), when one of
# the given changed files is a bundle's public header or its Doxyfile.
docs_pages() {
  local file
  for file; do
    case "${file}" in
      src/*/*/tests/*) ;;
      src/*/*/*.h | src/*/*/docs/Doxyfile)
        dev sh scripts/during-make/docs-build-api-pages-doxygen.sh
        return
        ;;
      *) ;;
    esac
  done
}

# Builds the API pages when the change touches a public header or a bundle's
# Doxyfile; docs_pages looks at the files itself.
check_api_docs() {
  check 'api docs' docs_pages "$@"
}
