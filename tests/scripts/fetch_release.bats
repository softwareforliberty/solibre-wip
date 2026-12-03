# Covers: console-shell R2, R3, R4, R5; gui-toolchain R8; shared-store R11
#
# The fetch helper against local archives, with a fake curl that copies the
# archive named by the URL from a folder and logs every call, and a fake
# tar or touch where a test needs one. Run in the build container.
#
# Bats runs each test in a process of its own, so a variable a test sets can't
# reach another, and the helpers are called with or without extra arguments.
# shellcheck disable=SC2030,SC2031,SC2119,SC2120

setup() {
  work="$(mktemp -d)"
  helper="${PWD}/scripts/fetch-release.sh"
  mkdir -p "${work}/bin" "${work}/dl" "${work}/pkg/src" "${work}/tree/sub" \
    "${work}/tmp"
  printf 'one\n' >"${work}/tree/a.txt"
  printf 'two\n' >"${work}/tree/sub/b.txt"
  tar -czf "${work}/dl/rel-1.tar.gz" -C "${work}" \
    --transform 's|^tree|rel-1|' tree
  sha="$(sha256sum "${work}/dl/rel-1.tar.gz" | cut -d' ' -f1)"
  url="https://example.org/dl/rel-1.tar.gz"
  missing="https://example.org/dl/missing.tar.gz"
  sigurl="${url}.sig"
  # A home the helper must not use.
  export GNUPGHOME="${work}/not-a-home"
  src="${work}/pkg/src"
  fake curl <<'EOF'
#!/bin/sh
echo "$*" >>"${FAKE_LOG}"
while [ $# -gt 1 ]; do [ "$1" = -o ] && out=$2; shift; done
cp "${FAKE_DL}/${1##*/}" "${out}" 2>/dev/null || exit 22
EOF
  export FAKE_LOG="${work}/curl.log" FAKE_DL="${work}/dl" TMPDIR="${work}/tmp"
  : >"${FAKE_LOG}"
  PATH="${work}/bin:${PATH}"
}

teardown() {
  rm -rf "${work}"
}

# Writes a fake program, read from stdin, ahead of the real ones.
fake() {
  cat >"${work}/bin/$1"
  chmod +x "${work}/bin/$1"
}

# Runs the helper with the given URL, SHA-256 and optional signature URL and
# fingerprint.
fetch_with() {
  sh "${helper}" "${work}/pkg" thing 1 "$@"
}

# Runs the helper for the archive, with the given signature arguments.
fetch() {
  fetch_with "${url}" "${sha}" "$@"
}

# Makes a key for the given name in a home of its own, printing its
# fingerprint, and leaves its public part in the given file (appended).
make_key() {
  local home="${work}/gnupg-$1"
  mkdir -m 0700 "${home}"
  GNUPGHOME="${home}" gpg --batch --quiet --passphrase '' \
    --quick-generate-key "$1 <$1@example.org>" default default never \
    2>/dev/null
  GNUPGHOME="${home}" gpg --batch --armor --export >>"$2"
  GNUPGHOME="${home}" gpg --batch --with-colons --list-keys \
    | awk -F: '$1 == "fpr" { print $10; exit }'
}

# Signs the archive with the named key, writing the signature beside it.
sign_with() {
  GNUPGHOME="${work}/gnupg-$1" gpg --batch --yes --detach-sign \
    --output "${work}/dl/rel-1.tar.gz.sig" "${work}/dl/rel-1.tar.gz"
}

# Fills src with a tree that has a stamp and a record.
present() {
  fetch >/dev/null
  : >"${FAKE_LOG}"
}

# Writes a snapshot of src, with the entries' contents, to the given file.
snapshot() {
  (cd "${src}" && find . -exec ls -ld {} + -type f -exec cat {} +) >"$1" 2>&1
}

@test "fetches, extracts, records and stamps (R2)" {
  run fetch

  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "fetching thing 1" ]]
  [[ "${lines[1]}" == "thing 1 extracted to ${src}" ]]
  [[ "${#lines[@]}" -eq 2 ]]
  [[ "$(cat "${src}/.get-version")" == 1 ]]
  [[ "$(cat "${src}/sub/b.txt")" == two ]]
  [[ "$(cut -d' ' -f1,4 "${src}/.get-release")" == $'f a.txt\nd sub\nf sub/b.txt' ]]
}

@test "with VENDOR_SRC set it writes there and nothing in the package dir's src (shared-store R11)" {
  mkdir "${work}/stage"
  export VENDOR_SRC="${work}/stage"

  run fetch

  [[ "${status}" -eq 0 ]]
  [[ "${lines[1]}" == "thing 1 extracted to ${work}/stage" ]]
  [[ "$(cat "${work}/stage/.get-version")" == 1 ]]
  [[ "$(cat "${work}/stage/sub/b.txt")" == two ]]
  [[ -z "$(ls -A "${src}")" ]]
}

@test "the helper creates src when it is missing (R2)" {
  rmdir "${src}"

  run fetch

  [[ "${status}" -eq 0 ]]
  [[ -f "${src}/.get-version" ]]
}

@test "extraction replaces what src held and keeps src itself (R2)" {
  printf 'old\n' >"${src}/old.txt"
  mkdir "${src}/olddir"
  before="$(stat -c %i "${src}")"

  run fetch

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${src}/old.txt" && ! -e "${src}/olddir" ]]
  [[ "$(stat -c %i "${src}")" == "${before}" ]]
}

@test "the download goes to a temporary folder that is removed (R2)" {
  run fetch

  [[ "${status}" -eq 0 ]]
  [[ -z "$(ls -A "${work}/tmp")" ]]
  [[ "$(cat "${FAKE_LOG}")" == "-fsL --retry 3 -o ${work}/tmp/"*"/rel-1.tar.gz ${url}" ]]
}

@test "a second run says so and uses no network (R3)" {
  present

  run fetch

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "thing 1 already present" ]]
  [[ ! -s "${FAKE_LOG}" ]]
}

@test "a stamp with another version fetches again (R2)" {
  present
  printf '0\n' >"${src}/.get-version"

  run fetch

  [[ "${lines[0]}" == "fetching thing 1" ]]
  [[ "$(cat "${src}/.get-version")" == 1 ]]
}

@test "a stamp without a record fetches again (R2)" {
  present
  rm "${src}/.get-release"

  run fetch

  [[ "${lines[0]}" == "fetching thing 1" ]]
  [[ -f "${src}/.get-release" ]]
}

@test "a stamp with a malformed record fetches again (R3)" {
  present
  printf 'garbage\n' >"${src}/.get-release"

  run fetch

  [[ "${lines[0]}" == "fetching thing 1" ]]
  [[ "$(cut -d' ' -f4 "${src}/.get-release" | head -1)" == a.txt ]]
}

@test "no stamp fetches again even with a record (R2)" {
  present
  rm "${src}/.get-version"

  run fetch

  [[ "${lines[0]}" == "fetching thing 1" ]]
}

@test "a SHA-256 mismatch exits 1 and leaves src as it was (R4)" {
  present
  printf 'keep\n' >"${src}/keep.txt"
  printf '0\n' >"${src}/.get-version"
  snapshot "${work}/before"

  run fetch_with "${url}" 0000

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"error: thing 1: rel-1.tar.gz does not match the pinned SHA-256" ]]
  snapshot "${work}/after"
  cmp "${work}/before" "${work}/after"
  [[ -z "$(ls -A "${work}/tmp")" ]]
}

@test "a failed download exits 1 and leaves src as it was (R4)" {
  present
  printf '0\n' >"${src}/.get-version"
  snapshot "${work}/before"

  run fetch_with "${missing}" "${sha}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"error: thing 1: cannot download ${missing}" ]]
  snapshot "${work}/after"
  cmp "${work}/before" "${work}/after"
}

@test "errors go to stderr (R4)" {

  status=0
  fetch_with "${missing}" "${sha}" >"${work}/out" 2>"${work}/err" || status=$?

  [[ "${status}" -eq 1 ]]
  [[ "$(cat "${work}/out")" == "fetching thing 1" ]]
  [[ "$(cat "${work}/err")" == "error: thing 1: cannot download ${missing}" ]]
}

# Covers: shared-store R13
@test "an interrupted extraction leaves no stamp and the next run fetches (R4)" {
  fake tar <<'EOF'
#!/bin/sh
/usr/bin/tar "$@"
rm -rf "${TAR_DEST}/sub"
exit 2
EOF

  TAR_DEST="${src}" run fetch

  [[ "${status}" -ne 0 ]]
  [[ ! -e "${src}/.get-version" ]]
  [[ -f "${src}/a.txt" ]]
  rm "${work}/bin/tar"

  run fetch

  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "fetching thing 1" ]]
  [[ "$(cat "${src}/.get-version")" == 1 ]]
}

@test "a case-insensitive filesystem stops the run before the download (R2)" {
  fake touch <<'EOF'
#!/bin/sh
/usr/bin/touch "$@"
for f; do /usr/bin/touch "$(dirname "${f}")/.CASE-PROBE"; done
EOF

  run fetch

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "error: ${src} is on a case-insensitive filesystem; run this via 'make vendor'" ]]
  [[ ! -s "${FAKE_LOG}" ]]
}

@test "the case probe runs before the already present check (R2)" {
  present
  fake touch <<'EOF'
#!/bin/sh
/usr/bin/touch "$@"
for f; do /usr/bin/touch "$(dirname "${f}")/.CASE-PROBE"; done
EOF

  run fetch

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"case-insensitive"* ]]
}

@test "the wrong number of arguments is a usage error" {
  run sh "${helper}" "${work}/pkg" thing 1 "${url}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "error: usage: fetch-release.sh "* ]]
}

# Sets up a signed release: the key file in the package, its fingerprint and
# the signature, all by the key named "pinned".
signed() {
  fingerprint="$(make_key pinned "${work}/pkg/signing-key.asc")"
  sign_with pinned
}

@test "a good signature is accepted and the archive extracted (R4)" {
  signed

  run fetch "${sigurl}" "${fingerprint}"

  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "fetching thing 1" ]]
  [[ "${lines[1]}" == "thing 1 extracted to ${src}" ]]
  [[ "${#lines[@]}" -eq 2 ]]
  [[ "$(cat "${src}/sub/b.txt")" == two ]]
}

@test "the signature is downloaded after the archive, into the temporary folder (R4)" {
  signed

  run fetch "${sigurl}" "${fingerprint}"

  [[ "${status}" -eq 0 ]]
  [[ "$(sed -n 2p "${FAKE_LOG}")" == "-fsL --retry 3 -o ${work}/tmp/"*"/signature ${sigurl}" ]]
  [[ -z "$(ls -A "${work}/tmp")" ]]
}

@test "a signature by another key is a bad signature and src stays (R4)" {
  signed
  make_key other "${work}/other.asc" >/dev/null
  sign_with other
  printf 'keep\n' >"${src}/keep.txt"
  snapshot "${work}/before"

  run fetch "${sigurl}" "${fingerprint}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"error: thing 1: bad signature on rel-1.tar.gz" ]]
  snapshot "${work}/after"
  cmp "${work}/before" "${work}/after"
}

@test "a signature over other bytes is a bad signature and src stays (R4)" {
  signed
  printf 'keep\n' >"${src}/keep.txt"
  snapshot "${work}/before"
  printf 'not a signature' >"${work}/dl/rel-1.tar.gz.sig"

  run fetch "${sigurl}" "${fingerprint}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"error: thing 1: bad signature on rel-1.tar.gz" ]]
  snapshot "${work}/after"
  cmp "${work}/before" "${work}/after"
}

@test "an empty pinned fingerprint is a bad signature and src stays (R4)" {
  signed
  printf 'keep\n' >"${src}/keep.txt"
  snapshot "${work}/before"

  run fetch "${sigurl}" ""

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"error: thing 1: bad signature on rel-1.tar.gz" ]]
  snapshot "${work}/after"
  cmp "${work}/before" "${work}/after"
}

@test "a key file with another fingerprint than the pinned one is refused (R4)" {
  signed
  printf 'keep\n' >"${src}/keep.txt"
  snapshot "${work}/before"

  run fetch "${sigurl}" 0000000000000000000000000000000000000000

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"error: thing 1: bad signature on rel-1.tar.gz" ]]
  snapshot "${work}/after"
  cmp "${work}/before" "${work}/after"
}

@test "a key file holding a second key is refused although the pinned one signed (R4)" {
  signed
  make_key second "${work}/pkg/signing-key.asc" >/dev/null
  printf 'keep\n' >"${src}/keep.txt"
  snapshot "${work}/before"

  run fetch "${sigurl}" "${fingerprint}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"error: thing 1: bad signature on rel-1.tar.gz" ]]
  snapshot "${work}/after"
  cmp "${work}/before" "${work}/after"
}

@test "a key file holding the pinned key after another is refused (R4)" {
  make_key second "${work}/pkg/signing-key.asc" >/dev/null
  fingerprint="$(make_key pinned "${work}/pkg/signing-key.asc")"
  sign_with pinned
  printf 'keep\n' >"${src}/keep.txt"
  snapshot "${work}/before"

  run fetch "${sigurl}" "${fingerprint}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"error: thing 1: bad signature on rel-1.tar.gz" ]]
  snapshot "${work}/after"
  cmp "${work}/before" "${work}/after"
}

@test "a key file with no key is refused (R4)" {
  signed
  printf 'not a key\n' >"${work}/pkg/signing-key.asc"

  run fetch "${sigurl}" "${fingerprint}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"error: thing 1: bad signature on rel-1.tar.gz" ]]
}

@test "a missing signature is a failed download of it (R4)" {
  signed
  rm "${work}/dl/rel-1.tar.gz.sig"

  run fetch "${sigurl}" "${fingerprint}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"error: thing 1: cannot download ${sigurl}" ]]
}

@test "the signature is checked before the SHA-256 (R4)" {
  signed
  printf 'not a signature' >"${work}/dl/rel-1.tar.gz.sig"

  run fetch_with "${url}" 0000 "${sigurl}" "${fingerprint}"

  [[ "${output}" == *"bad signature"* ]]
}

@test "a good signature does not excuse a wrong SHA-256 (R4)" {
  signed

  run fetch_with "${url}" 0000 "${sigurl}" "${fingerprint}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"does not match the pinned SHA-256" ]]
}

# Makes a zip archive of the given folder's contents, with the entries named
# <prefix><path>, and sets zip_url and zip_sha for the helper's callers.
make_zip() {
  python3 -I - "$1" "$2" "$3" <<'PY'
import os
import sys
import zipfile

dest, root, prefix = sys.argv[1:4]
with zipfile.ZipFile(dest, "w") as archive:
    for folder, _, names in sorted(os.walk(root)):
        for name in sorted(names):
            path = os.path.join(folder, name)
            archive.write(path, prefix + os.path.relpath(path, root))
PY
  zip_url="https://example.org/dl/${1##*/}"
  zip_sha="$(sha256sum "$1" | cut -d' ' -f1)"
}

# Runs the helper for a zip archive made by make_zip.
fetch_zip() {
  fetch_with "${zip_url}" "${zip_sha}" "$@"
}

@test "a zip with one top folder is extracted without it (R8)" {
  make_zip "${work}/dl/rel-1.zip" "${work}/tree" rel-1/

  run fetch_zip

  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "fetching thing 1" ]]
  [[ "${lines[1]}" == "thing 1 extracted to ${src}" ]]
  [[ "$(cat "${src}/a.txt")" == one ]]
  [[ "$(cat "${src}/sub/b.txt")" == two ]]
  [[ ! -e "${src}/rel-1" ]]
  [[ "$(cat "${src}/.get-version")" == 1 ]]
  [[ "$(cut -d' ' -f1,4 "${src}/.get-release")" == $'f a.txt\nd sub\nf sub/b.txt' ]]
}

@test "a zip with no top folder is extracted whole (R8)" {
  make_zip "${work}/dl/rel-1.zip" "${work}/tree" ""

  run fetch_zip

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${src}/a.txt")" == one ]]
  [[ "$(cat "${src}/sub/b.txt")" == two ]]
}

@test "a zip with a folder and a file at its top is extracted whole (R8)" {
  mkdir -p "${work}/mixed/dir"
  printf 'x\n' >"${work}/mixed/top.txt"
  printf 'y\n' >"${work}/mixed/dir/in.txt"
  make_zip "${work}/dl/rel-1.zip" "${work}/mixed" ""

  run fetch_zip

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${src}/top.txt")" == x ]]
  [[ "$(cat "${src}/dir/in.txt")" == y ]]
}

@test "a tar with no top folder is extracted whole (R8)" {
  tar -czf "${work}/dl/flat-1.tar.gz" -C "${work}/tree" a.txt sub
  sha="$(sha256sum "${work}/dl/flat-1.tar.gz" | cut -d' ' -f1)"

  run fetch_with "https://example.org/dl/flat-1.tar.gz" "${sha}"

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${src}/a.txt")" == one ]]
  [[ "$(cat "${src}/sub/b.txt")" == two ]]
}

@test "a tar whose entries begin with ./ and share one folder is extracted without it (R8)" {
  mkdir -p "${work}/dotted"
  cp -R "${work}/tree" "${work}/dotted/rel-1"
  tar -czf "${work}/dl/dot-1.tar.gz" -C "${work}/dotted" .
  sha="$(sha256sum "${work}/dl/dot-1.tar.gz" | cut -d' ' -f1)"

  run fetch_with "https://example.org/dl/dot-1.tar.gz" "${sha}"

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${src}/a.txt")" == one ]]
  [[ "$(cat "${src}/sub/b.txt")" == two ]]
  [[ ! -e "${src}/rel-1" ]]
}

@test "a src that cannot be made stops the run before the download (R2)" {
  fake mkdir <<'EOF'
#!/bin/sh
[ "$1" != -p ] || exit 1
exec /bin/mkdir "$@"
EOF

  run fetch

  [[ "${status}" -ne 0 ]]
  [[ ! -s "${FAKE_LOG}" ]]
}

@test "a tar with two top folders is extracted whole (R8)" {
  mkdir -p "${work}/two/one" "${work}/two/other"
  printf 'x\n' >"${work}/two/one/a.txt"
  printf 'y\n' >"${work}/two/other/b.txt"
  tar -czf "${work}/dl/two-1.tar.gz" -C "${work}/two" one other
  sha="$(sha256sum "${work}/dl/two-1.tar.gz" | cut -d' ' -f1)"

  run fetch_with "https://example.org/dl/two-1.tar.gz" "${sha}"

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${src}/one/a.txt")" == x ]]
  [[ "$(cat "${src}/other/b.txt")" == y ]]
}

@test "a zip replaces what src held and a second run uses no network (R2, R3)" {
  make_zip "${work}/dl/rel-1.zip" "${work}/tree" rel-1/
  printf 'old\n' >"${src}/old.txt"

  run fetch_zip

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${src}/old.txt" ]]
  : >"${FAKE_LOG}"

  run fetch_zip

  [[ "${output}" == "thing 1 already present" ]]
  [[ ! -s "${FAKE_LOG}" ]]
}

@test "a zip with a SHA-256 mismatch exits 1 and leaves src as it was (R4)" {
  make_zip "${work}/dl/rel-1.zip" "${work}/tree" rel-1/
  printf 'keep\n' >"${src}/keep.txt"
  snapshot "${work}/before"

  run fetch_with "${zip_url}" 0000

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"error: thing 1: rel-1.zip does not match the pinned SHA-256" ]]
  snapshot "${work}/after"
  cmp "${work}/before" "${work}/after"
  [[ -z "$(ls -A "${work}/tmp")" ]]
}

@test "a zip with a good signature is extracted and one with a bad one is not (R4)" {
  make_zip "${work}/dl/rel-1.zip" "${work}/tree" rel-1/
  fingerprint="$(make_key pinned "${work}/pkg/signing-key.asc")"
  GNUPGHOME="${work}/gnupg-pinned" gpg --batch --yes --detach-sign \
    --output "${work}/dl/rel-1.zip.sig" "${work}/dl/rel-1.zip"

  run fetch_zip "${zip_url}.sig" "${fingerprint}"

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${src}/sub/b.txt")" == two ]]

  printf 'not a signature' >"${work}/dl/rel-1.zip.sig"
  printf '0\n' >"${src}/.get-version"

  run fetch_zip "${zip_url}.sig" "${fingerprint}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"error: thing 1: bad signature on rel-1.zip" ]]
}

@test "an interrupted zip extraction leaves no stamp and the next run fetches (R4)" {
  make_zip "${work}/dl/rel-1.zip" "${work}/tree" rel-1/
  fake unzip <<'EOF'
#!/bin/sh
case $1 in -Z1) exec /usr/bin/unzip "$@" ;; esac
exit 2
EOF

  run fetch_zip

  [[ "${status}" -ne 0 ]]
  [[ ! -e "${src}/.get-version" ]]
  rm "${work}/bin/unzip"

  run fetch_zip

  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "fetching thing 1" ]]
  [[ "$(cat "${src}/.get-version")" == 1 ]]
}

# Makes two single files to download and sets file_urls and file_shas.
make_files() {
  printf 'font bytes\n' >"${work}/dl/Font.ttf"
  printf 'licence\n' >"${work}/dl/LICENSE"
  file_a="https://example.org/dl/2D/fonts/Font.ttf"
  file_b="https://example.org/dl/2D/fonts/LICENSE"
  sha_a="$(sha256sum "${work}/dl/Font.ttf" | cut -d' ' -f1)"
  sha_b="$(sha256sum "${work}/dl/LICENSE" | cut -d' ' -f1)"
}

# Runs the helper in its single-file mode.
fetch_files() {
  sh "${helper}" --files "${work}/pkg" thing 1 "$@"
}

@test "single files are stored as they are under their file names (R8)" {
  make_files

  run fetch_files "${file_a}" "${sha_a}" "${file_b}" "${sha_b}"

  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "fetching thing 1" ]]
  [[ "${lines[1]}" == "thing 1 extracted to ${src}" ]]
  [[ "$(cat "${src}/Font.ttf")" == "font bytes" ]]
  [[ "$(cat "${src}/LICENSE")" == licence ]]
  [[ "$(cat "${src}/.get-version")" == 1 ]]
  [[ "$(cut -d' ' -f1,4 "${src}/.get-release")" == $'f Font.ttf\nf LICENSE' ]]
  [[ -z "$(ls -A "${work}/tmp")" ]]
}

@test "single files replace what src held and a second run uses no network (R2, R3)" {
  make_files
  printf 'old\n' >"${src}/old.txt"

  run fetch_files "${file_a}" "${sha_a}" "${file_b}" "${sha_b}"

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${src}/old.txt" ]]
  : >"${FAKE_LOG}"

  run fetch_files "${file_a}" "${sha_a}" "${file_b}" "${sha_b}"

  [[ "${output}" == "thing 1 already present" ]]
  [[ ! -s "${FAKE_LOG}" ]]
}

@test "a bad hash for one file stores none and leaves src as it was (R4)" {
  make_files
  printf 'keep\n' >"${src}/keep.txt"
  printf '0\n' >"${src}/.get-version"
  snapshot "${work}/before"

  run fetch_files "${file_a}" "${sha_a}" "${file_b}" 0000

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"error: thing 1: LICENSE does not match the pinned SHA-256" ]]
  snapshot "${work}/after"
  cmp "${work}/before" "${work}/after"
  [[ -z "$(ls -A "${work}/tmp")" ]]
}

@test "a file that cannot be downloaded stores none and leaves src (R4)" {
  make_files
  printf 'keep\n' >"${src}/keep.txt"
  snapshot "${work}/before"

  run fetch_files "${file_a}" "${sha_a}" "${missing}" "${sha_b}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"error: thing 1: cannot download ${missing}" ]]
  snapshot "${work}/after"
  cmp "${work}/before" "${work}/after"
}

@test "single files need a name, a version and whole url and hash pairs" {
  make_files

  run fetch_files "${file_a}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "error: usage: fetch-release.sh --files "* ]]

  run fetch_files "${file_a}" "${sha_a}" "${file_b}"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "error: usage: fetch-release.sh --files "* ]]
}
