# Summarise time lines (step-log spec, Interfaces): reads the lines of any
# files, ignores every line that is not a time line, and prints the sections
# of scripts/step-log. Pure: it reads its input and prints, nothing else.
# POSIX awk only, so macOS's runs it. Run it with LC_ALL=C, so names order
# by byte.

# Splits a line into its time line parts. Sets kind (start, ok or failed,
# empty for another line), name and seconds (for an end line).
function parse(line,    rest, at) {
  kind = ""
  sub(/^ */, "", line)
  if (line !~ /^\[[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9] [0-9][0-9]:[0-9][0-9]:[0-9][0-9]\] /) {
    return
  }
  rest = substr(line, 23)
  if (rest ~ /^start: /) {
    kind = "start"
    name = substr(rest, 8)
  } else if (rest ~ /^ok: / && match(rest, / \([0-9]+ s\)$/)) {
    kind = "ok"
    name = substr(rest, 5, RSTART - 5)
    seconds = substr(rest, RSTART + 2) + 0
  } else if (rest ~ /^==> / && match(rest, / failed \([0-9]+ s\):?$/)) {
    kind = "failed"
    name = substr(rest, 5, RSTART - 5)
    seconds = substr(rest, RSTART + 9) + 0
  }
}

# Whether the item (seconds s, name n) goes before the item (t, m): more
# seconds first, then by name.
function before(s, n, t, m) {
  return s > t || (s == t && n < m)
}

# Keeps the item among the slowest: slow_seconds and slow_name, slowest first,
# at most TOP of them.
function keep_slow(s, n,    i, j) {
  for (i = 1; i <= slow_count; i++) {
    if (before(s, n, slow_seconds[i], slow_name[i])) {
      break
    }
  }
  if (i > TOP) {
    return
  }
  if (slow_count < TOP) {
    slow_count++
  }
  for (j = slow_count; j > i; j--) {
    slow_seconds[j] = slow_seconds[j - 1]
    slow_name[j] = slow_name[j - 1]
  }
  slow_seconds[i] = s
  slow_name[i] = n
}

BEGIN {
  TOP = 10
}

{
  parse($0)
  if (kind == "ok" || kind == "failed") {
    keep_slow(seconds, name)
  }
}

END {
  for (i = 1; i <= slow_count; i++) {
    printf "took: %d s %s\n", slow_seconds[i], slow_name[i]
  }
}
