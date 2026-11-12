# Covers: gui-toolchain R33
#
# Each font bundle's fragment names the files the bundle holds and the one
# font gui-check's cases read from it.

# Prints the variable's words, one per line, once the fragment is read.
words() {
  make -s -f - <<MAKEFILE
include src/$1/build.mk
all:
	@printf '%s\n' \$($2)
MAKEFILE
}

# Prints the name in the bundle of each word of the bundle's list.
names() {
  words "$1" "$2" | awk -F: '{ print $3 }'
}

# Calls the function with the id and the variable prefix of each font bundle.
for_each_font_bundle() {
  local entry
  for entry in me.rsms.inter:INTER io.github.notofonts.noto-sans:NOTOSANS \
    com.google.noto-color-emoji:EMOJI com.jetbrains.mono:MONO; do
    "$1" "${entry%%:*}" "${entry##*:}"
  done
}

holds_its_case_font() {
  local case_font
  [[ "$(words "$1" "$2_FONT_BUNDLE")" == "$1" ]]
  case_font="$(words "$1" "$2_CASE_FONT")"
  [[ -n "${case_font}" ]]
  names "$1" "$2_FONT_FILES" | grep -qxF -- "${case_font}"
}

names_vendored_packages() {
  local word
  [[ -n "$(words "$1" "$2_FONT_FILES")" ]]
  while read -r word; do
    [[ -f "vendor/fonts/${word%%:*}/get.sh" ]]
  done < <(words "$1" "$2_FONT_FILES")
}

holds_a_licence() {
  names "$1" "$2_FONT_FILES" | grep -qE 'LICENSE|OFL'
}

@test "each font bundle's case font is a file it holds" {
  for_each_font_bundle holds_its_case_font
}

@test "each listed font file names a vendored package of the fonts" {
  for_each_font_bundle names_vendored_packages
}

@test "each font list holds a licence file" {
  for_each_font_bundle holds_a_licence
}

# Covers: gui-toolchain R33
@test "a font bundle's stamp waits for its manifest, so the prune never meets the manifest's temporary file" {
  local stamps
  # -k lists all four where a vendor source is missing; sort -u folds the
  # listing make prints twice when it remakes a stale build/obj/paths.mk and
  # starts again, as the audit's shell coverage run finds it after the disk
  # manifest check.
  stamps="$(make -pnk _fonts 2>/dev/null | grep -E '^build/obj/stamps/font-[^ ]*:' | sort -u)"

  [[ "$(wc -l <<<"${stamps}")" -eq 4 ]]
  while read -r line; do
    [[ "${line}" =~ \|.*/manifest\.kdl ]]
  done <<<"${stamps}"
}
