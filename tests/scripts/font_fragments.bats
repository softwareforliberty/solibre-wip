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

@test "each font bundle's case font is a file it holds" {
  local bundle prefix
  for entry in me.rsms.inter:INTER io.github.notofonts.noto-sans:NOTOSANS \
    com.google.noto-color-emoji:EMOJI com.jetbrains.mono:MONO; do
    bundle="${entry%%:*}"
    prefix="${entry##*:}"
    [[ "$(words "${bundle}" "${prefix}_FONT_BUNDLE")" == "${bundle}" ]]
    case_font="$(words "${bundle}" "${prefix}_CASE_FONT")"
    [[ -n "${case_font}" ]]
    names "${bundle}" "${prefix}_FONT_FILES" | grep -qxF -- "${case_font}"
  done
}

@test "each listed font file names a vendored package of the fonts" {
  local bundle prefix word
  for entry in me.rsms.inter:INTER io.github.notofonts.noto-sans:NOTOSANS \
    com.google.noto-color-emoji:EMOJI com.jetbrains.mono:MONO; do
    bundle="${entry%%:*}"
    prefix="${entry##*:}"
    [[ -n "$(words "${bundle}" "${prefix}_FONT_FILES")" ]]
    while read -r word; do
      [[ -f "vendor/fonts/${word%%:*}/get.sh" ]]
    done < <(words "${bundle}" "${prefix}_FONT_FILES")
  done
}

@test "each font list holds a licence file" {
  local bundle prefix
  for entry in me.rsms.inter:INTER io.github.notofonts.noto-sans:NOTOSANS \
    com.google.noto-color-emoji:EMOJI com.jetbrains.mono:MONO; do
    bundle="${entry%%:*}"
    prefix="${entry##*:}"
    names "${bundle}" "${prefix}_FONT_FILES" | grep -qE 'LICENSE|OFL'
  done
}
