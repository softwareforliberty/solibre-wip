# Summarise time lines (step-log spec, Interfaces): reads the lines of any
# files, ignores every line that is not a time line, and prints the sections
# of scripts/by-hand/show-step-log.sh. With -v run=<id> only the timed items of that run
# count. Pure: it reads its input and prints, nothing else.
# POSIX awk only, so macOS's runs it. Run it with LC_ALL=C, so names order
# by byte.

# Splits a line into its time line parts. Sets kind (start, ok or failed,
# empty for another line), stamp (its bracketed time), name, id and run_id
# (the item id and run id of a step-log name, otherwise empty) and seconds
# (for an end line).
function parse(line,    rest, fields) {
  kind = ""
  id = ""
  run_id = ""
  sub(/^ */, "", line)
  if (line !~ /^\[[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9] [0-9][0-9]:[0-9][0-9]:[0-9][0-9]\] /) {
    return
  }
  stamp = substr(line, 1, 21)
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
  split(name, fields, " ")
  if (kind != "" && fields[1] ~ /^(step|wait|build)$/ \
      && fields[2] ~ /^[0-9]+\.[0-9]+$/ && fields[3] ~ /^[0-9]+-[0-9]+$/) {
    id = fields[3]
    run_id = fields[2]
  }
}

# Records a start line: by its item id when it has one, otherwise in the queue
# of its name.
function open_item() {
  starts++
  start_stamp[starts] = stamp
  start_name[starts] = name
  if (id != "") {
    by_id[id] = starts
  } else {
    queue_tail[name]++
    queue[name, queue_tail[name]] = starts
  }
}

# Marks as ended the start line an end line pairs with: the one with its item
# id, or the earliest of its name not yet paired. An end line with no start
# line pairs with nothing.
function close_item(    head) {
  if (id != "") {
    if (id in by_id) {
      ended[by_id[id]] = 1
    }
    return
  }
  head = queue_head[name] + 1
  if (head <= queue_tail[name]) {
    ended[queue[name, head]] = 1
    queue_head[name] = head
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

# Adds an ended item to a group: its count, total seconds and longest.
function add_to(group_count, group_total, group_max, key, s) {
  group_count[key]++
  group_total[key] += s
  if (!(key in group_max) || s > group_max[key]) {
    group_max[key] = s
  }
}

# Counts an ended logged step under its kind and command, or an ended hold
# wait under what it waited for.
function count_ended(    detail) {
  if (id == "") {
    return
  }
  detail = name
  sub(/^[^ ]+ [^ ]+ [^ ]+ /, "", detail)
  if (name ~ /^step /) {
    add_to(step_count, step_total, step_max, detail, seconds)
  } else if (name ~ /^wait /) {
    sub(/ held by .* pid [0-9]+$/, "", detail)
    if (!(detail in wait_count)) {
      wait_kinds++
    }
    add_to(wait_count, wait_total, wait_max, detail, seconds)
  }
}

# Fills order[1..n] with the keys of total, the most total seconds first and
# by name among equals, at most limit of them. Returns n.
function rank(total, order, limit,    key, best, n, taken) {
  for (n = 0; n < limit; ) {
    best = ""
    for (key in total) {
      if (!(key in taken) && (best == "" \
          || before(total[key], key, total[best], best))) {
        best = key
      }
    }
    if (best == "") {
      break
    }
    taken[best] = 1
    order[++n] = best
  }
  return n
}

BEGIN {
  TOP = 10
}

{
  parse($0)
  if (run != "" && (id == "" || run_id != run)) {
    kind = ""
  }
  if (kind == "start") {
    open_item()
  } else if (kind != "") {
    close_item()
    keep_slow(seconds, name)
    count_ended()
  }
}

END {
  for (i = 1; i <= starts; i++) {
    if (!(i in ended)) {
      printf "no end: %s %s\n", start_stamp[i], start_name[i]
    }
  }
  for (i = 1; i <= slow_count; i++) {
    printf "took: %d s %s\n", slow_seconds[i], slow_name[i]
  }
  n = rank(step_total, order, TOP)
  for (i = 1; i <= n; i++) {
    key = order[i]
    printf "command: %d x, %d s, at most %d s: %s\n", step_count[key], \
      step_total[key], step_max[key], key
  }
  n = rank(wait_total, waits, wait_kinds)
  for (i = 1; i <= n; i++) {
    key = waits[i]
    printf "waited: %d x, %d s: %s\n", wait_count[key], wait_total[key], key
  }
}
