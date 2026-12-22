# Lists the Makefile lines that name another bundle's folder or variable
#
# Reads the Makefile and each bundle's build.mk and prints, for each logical
# line that sets a variable or a rule whose owner is a bundle, each name it
# gives of another bundle's, as `<file>:<line>: <name> names <reference>`
# (file-libraries R20, R21). The owner of a line is the bundle of the variable
# or target it sets: `<P>_...` by `<P>_BUNDLE`, a test kind's `CXX_*_<kind>`
# by `CXX_BUNDLE_<kind>`, a rule by the `$(<P>_...)` or `stamped,<name>` in
# its target. Exit status: 1 when it prints a line, else 0.
#
# Variables, with -v: mode is `app` (a reference `$(<P>_...)` of another
# application's bundle) or `library` (a `$(<P>_SRC_DIR)` of a library other
# than its `/include` folder, outside the library's own and the toolkit's
# lines); appids and libids are the ids of the applications and the two
# libraries, and excuse the names of the lines let through. A line whose name
# ends in `desktop-render` is let through in `app` mode, which is R20's one
# lasting exception.
#
function emit(text, no, file,   t) {
  t = text
  sub(/^[ \t]+/, "", t)
  sub(/[ \t]+$/, "", t)
  if (t == "") return
  if (t ~ /^(ifeq|ifneq|ifdef|ifndef|else|endif|include|-include|sinclude|export|override|\.[A-Z])/) return
  count++
  ltext[count] = t
  lno[count] = no
  lfile[count] = file
}
function feed(raw, no, file,   piece, continued) {
  if (!inlogical) {
    startno = no
    if (raw ~ /^\t/) skipping = 1
    else skipping = 0
    if (indef > 0 || raw ~ /^[ \t]*define[ \t]/) {
      if (raw ~ /^[ \t]*define[ \t]/) indef++
      if (raw ~ /^[ \t]*endef/) indef--
      return
    }
    if (raw ~ /^[ \t]*#/) return
  }
  piece = raw
  if (inlogical) sub(/^[ \t]+/, "", piece)
  continued = (piece ~ /\\$/)
  if (continued) sub(/\\$/, "", piece)
  buf = (inlogical ? buf " " : "") piece
  if (continued) {
    inlogical = 1
    return
  }
  inlogical = 0
  if (!skipping) emit(buf, startno, file)
  buf = ""
}
function prefix_of(name,   p, best) {
  best = ""
  for (p in pfx2id)
    if (index(name, p "_") == 1 && length(p) > length(best)) best = p
  return best
}
function owner_of_assign(name,   k, p) {
  k = name
  sub(/\/.*/, "", k)
  if (match(k, /_[a-z][a-z0-9-]*$/)) {
    k = substr(k, RSTART + 1)
    if (k in kindowner) return kindowner[k]
  }
  return prefix_of(name)
}
function owner_of_rule(lhs,   rest, tn, p, x) {
  rest = lhs
  while (match(rest, /\$\([A-Z][A-Z0-9_]*\)/)) {
    tn = substr(rest, RSTART + 2, RLENGTH - 3)
    rest = substr(rest, RSTART + RLENGTH)
    p = prefix_of(tn)
    if (p != "") return p
  }
  if (match(lhs, /stamped,[a-z0-9-]+/)) {
    x = toupper(substr(lhs, RSTART + 8, RLENGTH - 8))
    gsub(/-/, "_", x)
    if (x in pfx2id) return x
  }
  return ""
}
function split_rule(text,   i, c, depth) {
  depth = 0
  for (i = 1; i <= length(text); i++) {
    c = substr(text, i, 1)
    if (c == "(" || c == "{") depth++
    else if (c == ")" || c == "}") depth--
    else if (c == ":" && depth == 0) return i
  }
  return 0
}
function report(i, name, token, target) {
  if ((name in excused)) return
  printf "%s:%d: %s names %s\n", lfile[i], lno[i], name, token
  found = 1
}
function scan(i, name, owner, text,   rest, tn, p, after) {
  rest = text
  while (match(rest, /\$\([A-Z][A-Z0-9_]*\)/)) {
    tn = substr(rest, RSTART + 2, RLENGTH - 3)
    after = substr(rest, RSTART + RLENGTH)
    rest = after
    p = prefix_of(tn)
    if (p == "" || p == owner) continue
    if (mode == "app") {
      if (!(pfx2id[p] in apps)) continue
      if (name ~ /desktop-render$/) continue
      report(i, name, "$(" tn ")")
    } else {
      if (!(pfx2id[p] in libs)) continue
      if (pfx2id[owner] == "org.solibre.toolkit") continue
      # The library's source files by another variable name them too.
      if (tn == p "_SOURCES" || tn == p "_NATIVE_INPUTS") {
        report(i, name, "$(" tn ")")
        continue
      }
      if (tn != p "_SRC_DIR") continue
      if (after ~ /^\/include([^A-Za-z0-9_.-]|\/|$)/) continue
      report(i, name, "$(" tn ")" substr(after, 1, 12))
    }
  }
}
BEGIN {
  n = split(appids, a, " ")
  for (j = 1; j <= n; j++) apps[a[j]] = 1
  n = split(libids, a, " ")
  for (j = 1; j <= n; j++) libs[a[j]] = 1
  n = split(excuse, a, " ")
  for (j = 1; j <= n; j++) excused[a[j]] = 1
}
FNR == 1 { inlogical = 0; indef = 0; buf = "" }
{ feed($0, FNR, FILENAME) }
END {
  for (i = 1; i <= count; i++) {
    t = ltext[i]
    if (match(t, /^[A-Z0-9_]+_BUNDLE[ \t]*:=[ \t]*[a-z0-9.-]+[ \t]*$/)) {
      name = t
      sub(/[ \t]*:=.*/, "", name)
      id = t
      sub(/^[^=]*=[ \t]*/, "", id)
      p = name
      sub(/_BUNDLE$/, "", p)
      pfx2id[p] = id
    }
  }
  for (i = 1; i <= count; i++) {
    t = ltext[i]
    if (match(t, /^CXX_BUNDLE_[a-z0-9-]+[ \t]*:=[ \t]*\$\([A-Z0-9_]+_BUNDLE\)/)) {
      name = t
      sub(/[ \t]*:=.*/, "", name)
      sub(/^CXX_BUNDLE_/, "", name)
      rhs = t
      sub(/^[^=]*=[ \t]*\$\(/, "", rhs)
      sub(/_BUNDLE\).*/, "", rhs)
      kindowner[name] = rhs
    }
  }
  for (i = 1; i <= count; i++) {
    t = ltext[i]
    if (match(t, /^[A-Za-z0-9_.\/-]+[ \t]*(:=|::=|\?=|\+=|=)/)) {
      name = t
      sub(/[ \t]*(:=|::=|\?=|\+=|=).*/, "", name)
      rhs = t
      sub(/^[^=]*=[ \t]*/, "", rhs)
      owner = owner_of_assign(name)
      if (owner != "") scan(i, name, owner, rhs)
    } else {
      c = split_rule(t)
      if (c == 0) continue
      lhs = substr(t, 1, c - 1)
      owner = owner_of_rule(lhs)
      if (owner != "") scan(i, lhs, owner, t)
    }
  }
  exit found ? 1 : 0
}
