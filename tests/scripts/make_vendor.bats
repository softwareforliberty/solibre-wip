# Covers: shared-store R11, R12, R13
#
# `make _vendor` in a scratch checkout, with the real Makefile, fetch helper,
# vendortree and store: a package fetched from a local file, by two runs at
# once into the one folder of a scratch store, and by a run that stops
# halfway.

setup() {
  repo="${PWD}"
  work="$(mktemp -d)"
  checkout="${work}/checkout"
  package="${checkout}/vendor/libs/org.p"
  folder="org.p@1-0123456789ab"
  store="${work}/store"
  mkdir -p "${package}" "${checkout}/scripts" "${work}/dl"
  cp "${repo}/Makefile" "${checkout}/"
  cp "${repo}/scripts/fetch-release.sh" "${repo}/scripts/cleanup.sh" \
    "${checkout}/scripts/"
  # What the Makefile reads when it parses, and the tools it runs, read-only.
  ln -s "${repo}/src" "${repo}/config" "${repo}/tools" "${checkout}/"
  printf 'one\n' >"${work}/dl/a.txt"
  sha="$(sha256sum "${work}/dl/a.txt" | cut -d' ' -f1)"
  # Logs when it starts and ends, around a pause that lets a second run start,
  # and stops before the end when ${work}/fail is there.
  cat >"${package}/get.sh" <<GET
#!/bin/sh
set -eu
VERSION=1
HERE=\$(cd "\$(dirname "\$0")" && pwd)
echo start >>"${work}/log"
sleep 1
sh "\${HERE}/../../../scripts/fetch-release.sh" --files "\${HERE}" thing \\
  "\${VERSION}" "file://${work}/dl/a.txt" "${sha}"
[ ! -e "${work}/fail" ] || exit 3
echo end >>"${work}/log"
GET
}

teardown() {
  rm -rf "${work}"
}

# Runs `make _vendor` for the scratch package in the background.
fill_in_background() {
  make -C "${checkout}" _vendor "VENDOR_FILL=vendor/libs/org.p=${folder}" \
    "STORE=${store}" >"${work}/out.$1" 2>&1 &
  pids+=("$!")
}

@test "two fills of one folder at once both succeed, run the get.sh once, and leave a pristine folder" {
  pids=()
  fill_in_background 1
  sleep 0.3
  fill_in_background 2
  local pid
  for pid in "${pids[@]}"; do
    wait "${pid}"
  done

  [[ "$(cat "${work}/log")" == $'start\nend' ]]
  [[ "$(cat "${store}/vendor/${folder}/.get-version")" == 1 ]]
  [[ "$(cat "${store}/vendor/${folder}/a.txt")" == one ]]
  [[ ! -e "${package}/src" || -z "$(ls -A "${package}/src")" ]]
  cd "${checkout}" || return
  run python3 -m tools.vendortree check "${store}/vendor/${folder}"
  [[ "${status}" -eq 0 ]]
}

@test "a fill that stops before the end publishes nothing, and the next fills from empty" {
  : >"${work}/fail"

  run make -C "${checkout}" _vendor "VENDOR_FILL=vendor/libs/org.p=${folder}" \
    "STORE=${store}"
  [[ "${status}" -ne 0 ]]
  [[ ! -e "${store}/vendor/${folder}" ]]
  [[ -z "$(ls -A "${store}/stage")" ]]

  rm "${work}/fail"
  run make -C "${checkout}" _vendor "VENDOR_FILL=vendor/libs/org.p=${folder}" \
    "STORE=${store}"
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${store}/vendor/${folder}/.get-version")" == 1 ]]
  [[ "$(find "${store}/vendor/${folder}" -mindepth 1 | wc -l)" -eq 3 ]]
}
