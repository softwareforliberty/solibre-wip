# Covers: console-shell R21
#
# The Bash bundle's profile, and its termcap file against the terminal
# database of the build image's ncurses. Run in the build container.

readonly TERMCAP=src/org.gnu.bash/termcap
readonly PROFILE=src/org.gnu.bash/profile
# The capabilities the termcap entries hold when ncurses has them.
readonly WANTED='am co li bl cr le nd up ce cl ku kd kl kr kh @7 kD'

# Reads termcap text and prints one line for each wanted capability of its
# entry: the name alone for a boolean, name#number or name=string otherwise,
# with the padding that precedes a string removed, sorted.
capabilities() {
  awk -v wanted="${WANTED}" '
    BEGIN { n = split(wanted, list, " "); for (i = 1; i <= n; i++) want[list[i]] = 1 }
    /^#/ { next }
    { sub(/\\$/, ""); text = text $0 }
    END {
      count = split(text, fields, ":")
      for (i = 2; i <= count; i++) {
        field = fields[i]
        gsub(/^[ \t]+/, "", field)
        name = substr(field, 1, 2)
        if (!(name in want)) continue
        if (substr(field, 3, 1) == "=") sub(/=[0-9]+\*?/, "=", field)
        print field
      }
    }' | LC_ALL=C sort
}

# Prints the capabilities of an entry of the termcap file.
from_file() {
  awk -v name="$1" '
    /^[^ \t#]/ { on = ($0 ~ "^" name "[|:]") }
    on' "${TERMCAP}" | capabilities
}

# Prints the capabilities of an entry in the image's terminal database.
from_ncurses() {
  infocmp -C -r -T "$1" | capabilities
}

@test "the profile's only effect is unset MAILCHECK (R21)" {
  run grep -v '^#' "${PROFILE}"

  [[ "${output}" == "unset MAILCHECK" ]]
}

@test "the linux entry holds the wanted capabilities of ncurses' linux (R21)" {
  run from_file linux

  [[ -n "${output}" ]]
  [[ "${output}" == "$(from_ncurses linux)" ]]
}

@test "the vt100 entry holds the wanted capabilities of ncurses' vt100 (R21)" {
  run from_file vt100

  [[ -n "${output}" ]]
  [[ "${output}" == "$(from_ncurses vt100)" ]]
}

@test "linux has no size and vt100 no home, end or delete key (R21)" {
  run from_file linux
  [[ "${output}" != *$'\nco#'* && "${output}" != *$'\nli#'* ]]

  run from_file vt100
  [[ "${output}" != *$'\nkh='* && "${output}" != *$'\n@7='* && "${output}" != *$'\nkD='* ]]
}

@test "both entries clear the screen with ESC [ H ESC [ J (R21)" {
  [[ "$(from_file linux)" == *'cl=\E[H\E[J'* ]]
  [[ "$(from_file vt100)" == *'cl=\E[H\E[J'* ]]
}

@test "the file holds exactly the linux and vt100 entries (R21)" {
  run grep -E '^[^ 	#]' "${TERMCAP}"

  [[ "${lines[0]}" == linux\|* && "${lines[1]}" == vt100\|* ]]
  [[ "${#lines[@]}" -eq 2 ]]
}
