# shellcheck shell=bash
#
# The Makefile reader (source-layout design, Makefile reader): the Makefile's
# facts for the host checks, read from its text and every bundle's build.mk,
# without make. Only scripts/on-commit/1-rules/lib/check-bundles.sh sources this file, and it uses
# only make_reader::load, ::value, ::edition, ::rules and ::links.
#
# Source it from Bash 4.4 or later, from the repository's root. A line form,
# word, owner or reference it can't resolve ends the program with status 2 and
# `<program>: <file>:<line>: cannot read <what>`, so a new form fails the gate
# and never passes unread.
#
# Guides: languages/BASH

# The Makefile's own text is full of `$(`, which the reader means literally.
# shellcheck disable=SC2016,SC1003

[[ -z "${_MAKE_READER_LOADED:-}" ]] || return 0
_MAKE_READER_LOADED=1

# shellcheck source=scripts/lib/kind-map.bash
source "${BASH_SOURCE[0]%/*}/kind-map.bash"

readonly _MR_PROGRAM="${0##*/}"
readonly _MR_MAX_DEPTH=150

# What the load reads: each variable's text (the last assignment wins) and the
# file it was assigned in, the rules as raw target and prerequisite text with
# the place each was read, and the top-level function references to expand once
# every file is read.
declare -A _MR_RAW=() _MR_FROM=() _MR_MEMO=() _MR_LOCAL=()
declare -a _MR_TARGETS=() _MR_PREREQS=() _MR_WHERE=() _MR_PENDING=()
declare -a _MR_ARGS=() _MR_WORDS=()
_MR_FILE=Makefile
_MR_LINE=0
_MR_DEPTH=0
_MR_FRAMES=0
_MR_POS=0
_MR_AT=0
_MR_OP=''
_MR_LOADED_ONCE=''
_MR_REACH_RE=''
REPLY=''

# The functions that the reader expands; any other stays as its text.
readonly _MR_FUNCTIONS=' call foreach eval addprefix addsuffix patsubst subst
  filter filter-out findstring if or and firstword lastword word words notdir
  dir sort strip wildcard shell '

# Ends the program: a line or word the reader can't resolve.
_mr_fail() {
  printf '%s: %s:%s: cannot read %s\n' "${_MR_PROGRAM}" "${_MR_FILE}" \
    "${_MR_LINE}" "$1" >&2
  exit 2
}

# Sets _MR_POS to the index of the bracket that closes the one before index
# $2 of the text, counting only brackets of its own kind. Fails when none does.
_mr_close() {
  local text="$1" i="$2" open="$3" close="$4" depth=1 c
  local n=${#text}
  while ((i < n)); do
    c="${text:i:1}"
    if [[ "${c}" == "${open}" ]]; then
      depth=$((depth + 1))
    elif [[ "${c}" == "${close}" ]]; then
      depth=$((depth - 1))
      if ((depth == 0)); then
        _MR_POS=${i}
        return 0
      fi
    fi
    i=$((i + 1))
  done
  return 1
}

# Splits the text at its commas outside brackets into _MR_ARGS, in at most $2
# parts (the last keeps its commas); with 0, in as many as there are.
_mr_split() {
  local text="$1" most="$2" i=0 depth=0 start=0 c
  local n=${#1}
  _MR_ARGS=()
  while ((i < n)); do
    c="${text:i:1}"
    case "${c}" in
      '(' | '{') depth=$((depth + 1)) ;;
      ')' | '}') depth=$((depth - 1)) ;;
      ',')
        if ((depth == 0 && (most == 0 || ${#_MR_ARGS[@]} < most - 1))); then
          _MR_ARGS+=("${text:start:i-start}")
          start=$((i + 1))
        fi
        ;;
      *) ;;
    esac
    i=$((i + 1))
  done
  _MR_ARGS+=("${text:start}")
}

# Puts the words of the text, one to an element, in _MR_WORDS.
_mr_words() {
  _MR_WORDS=()
  read -d '' -ra _MR_WORDS <<<"$1" || true
}

# Strips the whitespace at both ends of the text into REPLY.
_mr_strip() {
  local text="$1"
  text="${text#"${text%%[![:space:]]*}"}"
  REPLY="${text%"${text##*[![:space:]]}"}"
}

# Strips the whitespace at the start of the text into REPLY.
_mr_strip_left() {
  local text="$1"
  REPLY="${text#"${text%%[![:space:]]*}"}"
}

# Sets REPLY to the expansion of the text: variables, the functions of
# _MR_FUNCTIONS, and `$$` as `$`. Any other reference stays as its text.
_mr_expand() {
  local text="$1" out='' c close body
  _MR_DEPTH=$((_MR_DEPTH + 1))
  ((_MR_DEPTH < _MR_MAX_DEPTH)) || _mr_fail "a reference that never ends"
  while [[ "${text}" == *'$'* ]]; do
    out+="${text%%\$*}"
    text="${text#*\$}"
    c="${text:0:1}"
    case "${c}" in
      '$')
        out+='$'
        text="${text:1}"
        ;;
      '(' | '{')
        close=')'
        [[ "${c}" == '(' ]] || close='}'
        _mr_close "${text}" 1 "${c}" "${close}" \
          || _mr_fail "an unclosed \$${c}"
        body="${text:1:_MR_POS-1}"
        text="${text:_MR_POS+1}"
        _mr_reference "${body}" "\$${c}${body}${close}"
        out+="${REPLY}"
        ;;
      '') out+='$' ;;
      *)
        if [[ "${c}" =~ [A-Za-z0-9_] ]]; then
          _mr_variable "${c}"
          out+="${REPLY}"
        else
          out+="\$${c}"
        fi
        text="${text:1}"
        ;;
    esac
  done
  REPLY="${out}${text}"
  _MR_DEPTH=$((_MR_DEPTH - 1))
}

# Sets REPLY to the expansion of one reference: its body, between the
# brackets, and its text, to keep when it is neither a variable nor a
# function of _MR_FUNCTIONS.
_mr_reference() {
  local body="$1" raw="$2" name
  name="${body%%[[:space:]]*}"
  if [[ "${name}" != "${body}" ]]; then
    if [[ "${_MR_FUNCTIONS}" == *[[:space:]]"${name}"[[:space:]]* ]]; then
      _mr_function "${name}" "${body#"${name}"}"
    else
      REPLY="${raw}"
    fi
    return
  fi
  _mr_expand "${body}"
  name="${REPLY}"
  if [[ "${name}" == ?*:*=* ]]; then
    _mr_substitution_reference "${name}"
  else
    _mr_variable "${name}"
  fi
}

# Sets REPLY to a variable's value for $(name:from=to): each word's suffix
# `from` changed to `to`.
_mr_substitution_reference() {
  local ref="$1" name pattern from to word out=''
  name="${ref%%:*}"
  pattern="${ref#*:}"
  from="${pattern%%=*}"
  to="${pattern#*=}"
  _mr_variable "${name}"
  _mr_words "${REPLY}"
  for word in "${_MR_WORDS[@]}"; do
    [[ "${word}" != *"${from}" ]] || word="${word%"${from}"}${to}"
    out+="${out:+ }${word}"
  done
  REPLY="${out}"
}

# Sets REPLY to the expansion of a variable by name: a call's or a foreach's
# own value first, then the Makefile's; an unset one is empty, and a name
# that isn't one stays as its text.
_mr_variable() {
  local name="$1"
  if [[ ! "${name}" =~ ^[A-Za-z0-9_./-]+$ ]]; then
    REPLY="\$(${name})"
    return 0
  fi
  if [[ -v "_MR_LOCAL[${name}]" ]]; then
    REPLY="${_MR_LOCAL[${name}]}"
    return 0
  fi
  if [[ ! -v "_MR_RAW[${name}]" ]]; then
    REPLY=''
    return 0
  fi
  if ((_MR_FRAMES == 0)) && [[ -v "_MR_MEMO[${name}]" ]]; then
    REPLY="${_MR_MEMO[${name}]}"
    return 0
  fi
  _mr_expand "${_MR_RAW[${name}]}"
  if ((_MR_FRAMES == 0)); then
    _MR_MEMO["${name}"]="${REPLY}"
  fi
}

# Sets REPLY to a function's result: its name and the text of its arguments.
_mr_function() {
  local name="$1" args="$2" word out='' i
  local -a a=()
  _mr_strip_left "${args}"
  args="${REPLY}"
  case "${name}" in
    call) _mr_call "${args}" ;;
    foreach) _mr_foreach "${args}" ;;
    eval)
      _mr_expand "${args}"
      _mr_eval "${REPLY}"
      REPLY=''
      ;;
    if)
      _mr_split "${args}" 3
      a=("${_MR_ARGS[@]}")
      _mr_expand "${a[0]}"
      _mr_strip "${REPLY}"
      if [[ -n "${REPLY}" ]]; then
        _mr_expand "${a[1]}"
      elif ((${#a[@]} > 2)); then
        _mr_expand "${a[2]}"
      else
        REPLY=''
      fi
      ;;
    or | and)
      _mr_split "${args}" 0
      a=("${_MR_ARGS[@]}")
      for word in "${a[@]}"; do
        _mr_expand "${word}"
        _mr_strip "${REPLY}"
        out="${REPLY}"
        if [[ "${name}" == or && -n "${out}" ]]; then
          return 0
        elif [[ "${name}" == and && -z "${out}" ]]; then
          return 0
        fi
      done
      REPLY="${out}"
      ;;
    shell) _mr_shell "${args}" ;;
    *)
      _mr_split "${args}" "$(_mr_arity "${name}")"
      a=("${_MR_ARGS[@]}")
      for i in "${!a[@]}"; do
        _mr_expand "${a[i]}"
        a[i]="${REPLY}"
      done
      _mr_plain "${name}" "${a[@]}"
      ;;
  esac
}

# Prints how many arguments a function takes (0 for any number).
_mr_arity() {
  case "$1" in
    subst | patsubst) printf 3 ;;
    findstring | filter | filter-out | word | addprefix | addsuffix)
      printf 2
      ;;
    *) printf 1 ;;
  esac
}

# Sets REPLY to the result of a function of its expanded arguments.
_mr_plain() {
  local name="$1" word out='' pattern hit
  shift
  local -a list=()
  case "${name}" in
    subst) REPLY="${3//"$1"/"$2"}" ;;
    patsubst) _mr_patsubst "$1" "$2" "$3" ;;
    strip)
      _mr_words "$1"
      REPLY="${_MR_WORDS[*]}"
      ;;
    findstring)
      if [[ "$2" == *"$1"* ]]; then REPLY="$1"; else REPLY=''; fi
      ;;
    filter | filter-out)
      _mr_words "$1"
      list=("${_MR_WORDS[@]}")
      _mr_words "$2"
      for word in "${_MR_WORDS[@]}"; do
        hit=0
        for pattern in "${list[@]}"; do
          pattern="${pattern//%/*}"
          # shellcheck disable=SC2053 # The pattern is a glob on purpose.
          if [[ "${word}" == ${pattern} ]]; then hit=1; fi
        done
        if [[ "${name}" == filter && ${hit} == 1 ]] \
          || [[ "${name}" == filter-out && ${hit} == 0 ]]; then
          out+="${out:+ }${word}"
        fi
      done
      REPLY="${out}"
      ;;
    sort)
      _mr_words "$1"
      REPLY=''
      if ((${#_MR_WORDS[@]} > 0)); then
        REPLY="$(printf '%s\n' "${_MR_WORDS[@]}" | LC_ALL=C sort -u \
          | tr '\n' ' ')"
        _mr_strip "${REPLY}"
      fi
      ;;
    word)
      _mr_words "$2"
      _mr_strip "$1"
      if ((REPLY > 0)); then
        REPLY="${_MR_WORDS[REPLY - 1]:-}"
      else
        REPLY=''
      fi
      ;;
    words)
      _mr_words "$1"
      REPLY="${#_MR_WORDS[@]}"
      ;;
    firstword)
      _mr_words "$1"
      REPLY="${_MR_WORDS[0]:-}"
      ;;
    lastword)
      _mr_words "$1"
      REPLY=''
      if ((${#_MR_WORDS[@]} > 0)); then REPLY="${_MR_WORDS[-1]}"; fi
      ;;
    notdir | dir | addprefix | addsuffix)
      _mr_words "${@: -1}"
      for word in "${_MR_WORDS[@]}"; do
        case "${name}" in
          notdir) word="${word##*/}" ;;
          dir)
            if [[ "${word}" == */* ]]; then word="${word%/*}/"; else word=./; fi
            ;;
          addprefix) word="$1${word}" ;;
          *) word="${word}$1" ;;
        esac
        out+="${out:+ }${word}"
      done
      REPLY="${out}"
      ;;
    wildcard)
      shopt -s nullglob
      # shellcheck disable=SC2206 # The words are globs, split on purpose.
      list=($1)
      shopt -u nullglob
      REPLY="${list[*]}"
      ;;
    *) _mr_fail "the function ${name}" ;;
  esac
}

# Sets REPLY to $(patsubst <pattern>,<replacement>,<text>).
_mr_patsubst() {
  local pattern="$1" replacement="$2" word stem out='' head tail
  head="${pattern%%\%*}"
  tail="${pattern#*%}"
  _mr_words "$3"
  for word in "${_MR_WORDS[@]}"; do
    if [[ "${pattern}" == *%* ]]; then
      if [[ "${word}" == "${head}"*"${tail}" ]] \
        && ((${#word} >= ${#head} + ${#tail})); then
        stem="${word:${#head}:${#word}-${#head}-${#tail}}"
        word="${replacement//%/"${stem}"}"
      fi
    elif [[ "${word}" == "${pattern}" ]]; then
      word="${replacement}"
    fi
    out+="${out:+ }${word}"
  done
  REPLY="${out}"
}

# Sets REPLY to $(call <name>,<arguments>...): the variable's text with $(1),
# $(2)... the arguments, which are expanded first.
_mr_call() {
  local args="$1" name i result
  local -a a=() old=()
  _mr_split "${args}" 0
  a=("${_MR_ARGS[@]}")
  for i in "${!a[@]}"; do
    _mr_expand "${a[i]}"
    a[i]="${REPLY}"
  done
  _mr_strip "${a[0]}"
  name="${REPLY}"
  # Slots 1 to 9 and every argument's: the old values come back after.
  for i in 1 2 3 4 5 6 7 8 9 "${!a[@]}"; do
    old[i]="${_MR_LOCAL[${i}]-@unset@}"
  done
  for i in 1 2 3 4 5 6 7 8 9; do _MR_LOCAL[${i}]=''; done
  for i in "${!a[@]}"; do _MR_LOCAL[${i}]="${a[i]}"; done
  _MR_FRAMES=$((_MR_FRAMES + 1))
  if [[ -v "_MR_RAW[${name}]" ]]; then
    _mr_expand "${_MR_RAW[${name}]}"
  else
    REPLY=''
  fi
  _MR_FRAMES=$((_MR_FRAMES - 1))
  result="${REPLY}"
  for i in "${!old[@]}"; do
    if [[ "${old[i]}" == '@unset@' ]]; then
      unset "_MR_LOCAL[${i}]"
    else
      _MR_LOCAL[${i}]="${old[i]}"
    fi
  done
  REPLY="${result}"
}

# Sets REPLY to $(foreach <var>,<list>,<text>): the text expanded for each
# word of the list, with the variable the word.
_mr_foreach() {
  local args="$1" var word out='' before='@unset@'
  local -a a=() each=()
  _mr_split "${args}" 3
  a=("${_MR_ARGS[@]}")
  _mr_expand "${a[0]}"
  _mr_strip "${REPLY}"
  var="${REPLY}"
  _mr_expand "${a[1]}"
  _mr_words "${REPLY}"
  each=("${_MR_WORDS[@]}")
  [[ ! -v "_MR_LOCAL[${var}]" ]] || before="${_MR_LOCAL[${var}]}"
  _MR_FRAMES=$((_MR_FRAMES + 1))
  for word in "${each[@]}"; do
    _MR_LOCAL["${var}"]="${word}"
    _mr_expand "${a[2]:-}"
    out+="${out:+ }${REPLY}"
  done
  _MR_FRAMES=$((_MR_FRAMES - 1))
  if [[ "${before}" == '@unset@' ]]; then
    unset "_MR_LOCAL[${var}]"
  else
    _MR_LOCAL["${var}"]="${before}"
  fi
  REPLY="${out}"
}

# Sets REPLY to $(shell ...) for the two forms the Makefile uses: the kind map
# read through kind_map::entries, and a word in lower case. Any other stays as
# its text.
_mr_shell() {
  local args="$1" line kind id out=''
  if [[ "${args}" == 'cat $(KIND_MAP_FILE)' ]]; then
    while read -r kind id; do
      out+="${out:+ }${kind}/${id}"
    done < <(kind_map::entries)
    REPLY="${out}"
    return 0
  fi
  _mr_expand "${args}"
  line="${REPLY}"
  if [[ "${line}" =~ ^printf\ \'%s\'\ ([^[:space:]\$]+)\ \|\ tr\ A-Z\ a-z$ ]]; then
    REPLY="${BASH_REMATCH[1],,}"
  else
    REPLY="\$(shell ${line})"
  fi
}

# Reads the text of an $(eval) as Makefile lines.
_mr_eval() {
  local -a lines=()
  mapfile -t lines <<<"$1"
  _mr_read_lines "${_MR_FILE}" "${_MR_LINE}" "${lines[@]}"
}

# Finds the first `:` or `=` outside any $(...) or ${...} of the text: sets
# _MR_OP to it and _MR_AT to its index, or _MR_OP empty when there is none.
_mr_find_operator() {
  local text="$1" i=0 depth=0 c prev=''
  local n=${#1}
  _MR_OP=''
  while ((i < n)); do
    c="${text:i:1}"
    case "${c}" in
      '(' | '{')
        if ((depth > 0)) || [[ "${prev}" == '$' ]]; then
          depth=$((depth + 1))
        fi
        ;;
      ')' | '}')
        if ((depth > 0)); then depth=$((depth - 1)); fi
        ;;
      ':' | '=')
        if ((depth == 0)); then
          _MR_OP="${c}"
          _MR_AT=${i}
          return 0
        fi
        ;;
      *) ;;
    esac
    prev="${c}"
    i=$((i + 1))
  done
}

# Reads the lines of a file, or of an eval's text, as Makefile lines: $1 is
# the label of the place they are from, $2 the number of the first.
_mr_read_lines() {
  local label="$1" first="$2" line next start name op body depth
  shift 2
  local -a lines=("$@")
  local i=0 n=$#
  local define_re='^[[:space:]]*define[[:space:]]+([^[:space:]]+)'
  define_re+='[[:space:]]*(:=|::=|=|\?=|\+=)?[[:space:]]*$'
  while ((i < n)); do
    line="${lines[i]}"
    start=$((first + i))
    i=$((i + 1))
    _MR_FILE="${label}"
    _MR_LINE=${start}
    if [[ "${line}" =~ ${define_re} ]]; then
      name="${BASH_REMATCH[1]}"
      op="${BASH_REMATCH[2]:-=}"
      body=''
      depth=1
      while ((i < n)); do
        next="${lines[i]}"
        i=$((i + 1))
        if [[ "${next}" =~ ^[[:space:]]*define[[:space:]] ]]; then
          depth=$((depth + 1))
        elif [[ "${next}" =~ ^[[:space:]]*endef([[:space:]]|$) ]]; then
          depth=$((depth - 1))
          ((depth > 0)) || break
        fi
        body+="${body:+$'\n'}${next}"
      done
      ((depth == 0)) || _mr_fail "a define with no endef"
      _mr_assign "${name}" "${op}" "${body}"
      continue
    fi
    while [[ "${line}" == *'\' ]] && ((i < n)); do
      next="${lines[i]}"
      i=$((i + 1))
      line="${line%\\}"
      _mr_strip_left "${next}"
      line+=" ${REPLY}"
    done
    _MR_FILE="${label}"
    _MR_LINE=${start}
    _mr_line "${line}"
  done
}

# Reads one logical line: an assignment, a rule, an include, a top-level
# function reference, or one of the lines that need no reading.
_mr_line() {
  local line="$1" text name op prefixed=0
  _mr_strip_left "${line}"
  text="${REPLY}"
  if [[ -z "${text}" || "${text}" == '#'* || "${line}" == $'\t'* ]]; then
    return 0
  fi
  if [[ "${text}" =~ ^(ifeq|ifneq|ifdef|ifndef)([[:space:]]|\() ]] \
    || [[ "${text}" =~ ^(else|endif)([[:space:]]|$) ]] \
    || [[ "${text}" =~ ^(-include|sinclude)[[:space:]] ]]; then
    return 0
  fi
  if [[ "${text}" =~ ^include[[:space:]]+(.*)$ ]]; then
    _mr_include "${BASH_REMATCH[1]}"
    return 0
  fi
  while [[ "${text}" =~ ^(export|override|unexport)[[:space:]]+(.*)$ ]]; do
    text="${BASH_REMATCH[2]}"
    prefixed=1
  done
  _mr_find_operator "${text}"
  if [[ -z "${_MR_OP}" ]]; then
    # `export NAME` of names alone needs no reading.
    if ((prefixed == 1)) && [[ "${text}" =~ ^[A-Za-z0-9_\ ]+$ ]]; then
      return 0
    fi
    _mr_bare "${text}"
    return 0
  fi
  if [[ "${_MR_OP}" == '=' ]]; then
    name="${text:0:_MR_AT}"
    op='='
    case "${name}" in
      *'?') op='?=' name="${name%?}" ;;
      *'+') op='+=' name="${name%?}" ;;
      *) ;;
    esac
    _mr_strip "${name}"
    name="${REPLY}"
    _mr_strip_left "${text:_MR_AT+1}"
    _mr_assign "${name}" "${op}" "${REPLY}"
  elif [[ "${text:_MR_AT:2}" == ':=' || "${text:_MR_AT:3}" == '::=' ]]; then
    _mr_strip "${text:0:_MR_AT}"
    name="${REPLY}"
    _mr_strip_left "${text#*=}"
    _mr_assign "${name}" ':=' "${REPLY}"
  else
    _mr_add_rule "${text:0:_MR_AT}" "${text:_MR_AT+1}"
  fi
}

# Reads a line that holds no operator: a call or an eval of a template, to
# expand once every file is read, or an $(error), $(info) or $(warning). Any
# other is a form the reader doesn't accept.
_mr_bare() {
  local text="$1"
  if [[ "${text}" =~ ^\$[\(\{](call|foreach|eval|if)[[:space:]] ]]; then
    _MR_PENDING+=("${_MR_FILE}:${_MR_LINE}:${text}")
  elif [[ "${text}" =~ ^\$[\(\{](error|info|warning)[[:space:]] ]]; then
    return 0
  else
    _mr_fail "${text}"
  fi
}

# Reads an included file: a checked-in one, in place, or a generated one,
# which is left out.
_mr_include() {
  local file saved_file="${_MR_FILE}" saved_line="${_MR_LINE}"
  local -a files=()
  _mr_expand "$1"
  _mr_words "${REPLY}"
  files=("${_MR_WORDS[@]}")
  for file in "${files[@]}"; do
    case "${file}" in
      *'$('*) _mr_fail "include ${file}" ;;
      build/*) continue ;;
      *.mk) [[ -f "${file}" ]] || _mr_fail "include ${file}" ;;
      *) _mr_fail "include ${file}" ;;
    esac
    _mr_read_file "${file}"
  done
  _MR_FILE="${saved_file}"
  _MR_LINE=${saved_line}
}

# Reads one file's lines.
_mr_read_file() {
  local -a lines=()
  mapfile -t lines <"$1"
  _mr_read_lines "$1" 1 "${lines[@]}"
}

# Assigns a variable: the name is expanded; `?=` keeps an earlier value and
# `+=` adds to it; a `:=` that names itself takes the earlier text in its place.
_mr_assign() {
  local name="$1" op="$2" value="$3" old
  if [[ "${name}" == *'$'* ]]; then
    _mr_expand "${name}"
    name="${REPLY}"
  fi
  [[ "${name}" =~ ^[A-Za-z0-9_./-]+$ ]] || _mr_fail "the variable ${name}"
  case "${op}" in
    '?=') [[ ! -v "_MR_RAW[${name}]" ]] || return 0 ;;
    '+=')
      if [[ -v "_MR_RAW[${name}]" ]]; then
        value="${_MR_RAW[${name}]} ${value}"
      fi
      ;;
    ':=')
      old="${_MR_RAW[${name}]-}"
      value="${value//"\$(${name})"/${old}}"
      ;;
    *) ;;
  esac
  _MR_RAW["${name}"]="${value}"
  _MR_FROM["${name}"]="${_MR_FILE}"
  _MR_MEMO=()
}

# Adds a rule: its targets and prerequisites as text, to expand when asked.
_mr_add_rule() {
  local targets="$1" rest="$2" prereqs
  _mr_strip "${targets}"
  targets="${REPLY}"
  if [[ "${targets}" == .* && "${targets}" != ./* ]]; then
    return 0
  fi
  _mr_find_operator "${rest}"
  if [[ "${_MR_OP}" == ':' ]]; then
    rest="${rest:_MR_AT+1}"
  fi
  prereqs="${rest%%;*}"
  _MR_TARGETS+=("${targets}")
  _MR_PREREQS+=("${prereqs//|/ }")
  _MR_WHERE+=("${_MR_FILE}:${_MR_LINE}")
}

#######################################
# Read the Makefile and every file it includes, once.
# Outputs:
#   On standard error, with exit status 2, a line or word it can't resolve.
#######################################
make_reader::load() {
  [[ -z "${_MR_LOADED_ONCE}" ]] || return 0
  _MR_LOADED_ONCE=1
  local state=''
  if [[ -n "${MAKE_READER_CACHE:-}" ]]; then
    state="${MAKE_READER_CACHE}/$(_mr_key).state"
  fi
  if [[ -n "${state}" ]] && _mr_wait_for "${state}"; then
    _mr_restore "${state}"
    _MR_RAW[CURDIR]="${PWD}"
    return 0
  fi
  _mr_read_all
  [[ -z "${state}" ]] || _mr_save "${state}"
}

# Prints the key of what a load reads: the reader's code, the Makefile,
# every .mk file and the kind map, and the names of the files and folders
# under the checkout's own trees, as the state keeps what its globs matched.
# Each bundle rule read the Makefile again, 11 to 17 s of a quick run's
# checks, for a Makefile that seldom changes (2026-12-28).
_mr_key() {
  {
    cat -- "${BASH_SOURCE[0]}" "${BASH_SOURCE[0]%/*}/kind-map.bash" Makefile
    kind_map::entries
    find src tests tools config scripts -name '*.mk' -type f \
      | LC_ALL=C sort | xargs cat --
    find src tests tools config \( -type f -o -type d \) -print \
      | LC_ALL=C sort
  } 2>/dev/null | git hash-object --stdin
}

# Succeeds when the state given is there to restore, waiting while another
# check reads the Makefile for it, as the gate starts the bundle rules side
# by side. Fails when this one is to read it, then holding the state's lock:
# a folder beside it naming the reader's pid. A lock whose reader is gone is
# taken over; after a minute, this one reads the Makefile anyway.
# Arguments:
#   The state's file.
_mr_wait_for() {
  local state="$1" lock="$1.lock" holder tries=0
  mkdir -p -- "${state%/*}" || return 1
  while [[ ! -s "${state}" ]]; do
    if mkdir -- "${lock}" 2>/dev/null; then
      printf '%s\n' "$$" >"${lock}/pid"
      return 1
    fi
    holder="$(cat -- "${lock}/pid" 2>/dev/null)" || holder=''
    if [[ -n "${holder}" ]] && ! kill -0 "${holder}" 2>/dev/null; then
      rm -rf -- "${lock}"
      continue
    fi
    ((tries < 600)) || return 1
    tries=$((tries + 1))
    sleep 0.1
  done
}

# Writes what the load read to the state given, so the next check that reads
# the same Makefile and files restores it, not reads it again; drops its
# lock, and states not used for two days.
# Arguments:
#   The state's file.
_mr_save() {
  local name flags file="$1"
  local -a state=()
  for name in "${!_MR_@}"; do
    # declare -p begins "declare -<flags> ": a readonly one can't be restored.
    flags="$(declare -p "${name}")"
    flags="${flags#declare }"
    [[ "${flags%% *}" == *r* ]] || state+=("${name}")
  done
  # A file of its own, moved whole, so a reader never sees half of it.
  declare -p "${state[@]}" >"${file}.$$" && mv -- "${file}.$$" "${file}"
  rm -rf -- "${file}.lock"
  find "${file%/*}" -name '*.state' -mtime +1 -delete 2>/dev/null || true
}

# Reads back what _mr_save wrote to the state given, into the globals the
# reader keeps.
# Arguments:
#   The state's file.
_mr_restore() {
  # shellcheck disable=SC1090 # The file is the one _mr_save wrote.
  source <(sed 's/^declare /declare -g /' "$1")
  touch -- "$1"
}

# Reads the Makefile and every file it includes.
_mr_read_all() {
  _MR_RAW[CURDIR]="${PWD}"
  _mr_read_file Makefile
  local entry file line text next=0
  # A template's eval may add lines of its own to expand, at the queue's end.
  while ((next < ${#_MR_PENDING[@]})); do
    entry="${_MR_PENDING[next]}"
    next=$((next + 1))
    file="${entry%%:*}"
    entry="${entry#*:}"
    line="${entry%%:*}"
    text="${entry#*:}"
    _MR_FILE="${file}"
    _MR_LINE="${line}"
    _mr_expand "${text}"
  done
  _MR_MEMO=()
}

#######################################
# Print a variable's value, expanded, as words on one line.
# Arguments:
#   The variable's name.
#######################################
make_reader::value() {
  make_reader::load
  _mr_expand "\$(${1})"
  _mr_words "${REPLY}"
  printf '%s\n' "${_MR_WORDS[*]}"
}

# Ends the program, for a word the reader can't read, when the text still
# holds a reference.
_mr_resolved() {
  [[ "$1" != *'$('* && "$1" != *'${'* ]] || _mr_fail "$2"
}

#######################################
# Print each word of the edition table as "<kind> <id> <list name>", the list
# name empty for a font.
#######################################
make_reader::edition() {
  make_reader::load
  local word kind prefix id list
  local -a table=()
  _mr_expand '$(EDITION_BUNDLES)'
  _mr_words "${REPLY}"
  table=("${_MR_WORDS[@]}")
  for word in "${table[@]}"; do
    kind="${word%%:*}"
    prefix="${word#*:}"
    list="${prefix}_FILES"
    if [[ "${kind}" == fonts ]]; then
      _mr_expand "\$(${prefix}_FONT_BUNDLE)"
      list=''
    else
      _mr_expand "\$(${prefix}_BUNDLE)"
    fi
    id="${REPLY}"
    [[ -n "${id}" ]] || _mr_fail "the edition table word ${word}"
    _mr_resolved "${id}" "the edition table word ${word}"
    printf '%s %s %s\n' "${kind}" "${id}" "${list}"
  done
}

# Sets _MR_REACH_RE to a pattern for the text of a target that can reach the
# bundles' build folder: one that names BUNDLES, or a variable that does, or
# a variable that names such a variable, and so on, or that builds a name. A
# rule whose target can't is left unexpanded, since the test and unit
# machinery's targets take longer to expand than the rest of the check.
_mr_reach_pattern() {
  local bundles="$1" name text names='BUNDLES' found=1 ref_re
  local -A reaching=([BUNDLES]=1)
  while ((found == 1)); do
    found=0
    ref_re='(^|[^A-Za-z0-9_./-])('"${names}"')([^A-Za-z0-9_./-]|$)'
    for name in "${!_MR_RAW[@]}"; do
      [[ -z "${reaching[${name}]:-}" ]] || continue
      text="${_MR_RAW[${name}]}"
      if [[ "${text}" =~ ${ref_re} ]] || [[ "${text}" == *'$($'* ]]; then
        reaching[${name}]=1
        names+="|${name//./[.]}"
        found=1
      fi
    done
  done
  _MR_REACH_RE="${bundles//./[.]}/|[\$][({][\$]|${ref_re}"
}

#######################################
# Print each rule that makes a file in the bundles' build folder, as the
# target and the prerequisites, expanded and tab-separated, one line for each
# target.
#######################################
make_reader::rules() {
  make_reader::load
  local i target word bundles prereqs
  _mr_expand '$(BUNDLES)'
  bundles="${REPLY#"${PWD}/"}"
  _mr_reach_pattern "${bundles}"
  for i in "${!_MR_TARGETS[@]}"; do
    _MR_FILE="${_MR_WHERE[i]%:*}"
    _MR_LINE="${_MR_WHERE[i]##*:}"
    [[ "${_MR_TARGETS[i]}" =~ ${_MR_REACH_RE} ]] || continue
    _mr_expand "${_MR_TARGETS[i]}"
    target="${REPLY//"${PWD}/"/}"
    if [[ "${target}" == *'$('* ]]; then
      [[ "${_MR_TARGETS[i]}" != *BUNDLES* ]] || _mr_fail "the target ${target}"
      continue
    fi
    [[ "${target}" == "${bundles}/"* || "${target}" == *" ${bundles}/"* ]] \
      || continue
    _mr_expand "${_MR_PREREQS[i]}"
    prereqs="${REPLY//"${PWD}/"/}"
    _mr_resolved "${prereqs}" "the prerequisites of ${target}"
    _mr_words "${prereqs}"
    prereqs="${_MR_WORDS[*]}"
    _mr_words "${target}"
    for word in "${_MR_WORDS[@]}"; do
      [[ "${word}" == "${bundles}/"* ]] || continue
      printf '%s\t%s\n' "${word}" "${prereqs}"
    done
  done
}

# Prints the id of the bundle that owns a link list: the bundle whose folder
# holds the build.mk it is assigned in, else the bundle of the list's
# <prefix>_FILE in the bundles' build folder, else its <prefix>_BUNDLE.
_mr_owner() {
  local prefix="$1" from="$2" file
  if [[ "${from}" == src/*/*/build.mk ]]; then
    from="${from%/build.mk}"
    printf '%s\n' "${from##*/}"
    return 0
  fi
  file="${_MR_RAW[${prefix}_FILE]:-}"
  if [[ "${file}" =~ \$\(BUNDLES\)/\$\(([A-Z0-9_]+)_BUNDLE\)/ ]]; then
    _mr_expand "\$(${BASH_REMATCH[1]}_BUNDLE)"
    printf '%s\n' "${REPLY}"
    return 0
  fi
  if [[ -v "_MR_RAW[${prefix}_BUNDLE]" ]]; then
    _mr_expand "\$(${prefix}_BUNDLE)"
    printf '%s\n' "${REPLY}"
    return 0
  fi
  return 1
}

#######################################
# Print "<owner id> <library id>" for each id of each link list.
#######################################
make_reader::links() {
  make_reader::load
  local name prefix owner word
  local -a names=()
  for name in "${!_MR_RAW[@]}"; do
    if [[ "${name}" =~ ^[A-Z0-9_]+_LINKS$ ]]; then names+=("${name}"); fi
  done
  while read -r name; do
    prefix="${name%_LINKS}"
    _MR_FILE="${_MR_FROM[${name}]}"
    owner="$(_mr_owner "${prefix}" "${_MR_FROM[${name}]}")" \
      || _mr_fail "the owner of ${name}"
    _mr_resolved "${owner}" "the owner of ${name}"
    _mr_expand "\$(${name})"
    _mr_words "${REPLY}"
    for word in "${_MR_WORDS[@]}"; do
      _mr_resolved "${word}" "the word ${word} of ${name}"
      printf '%s %s\n' "${owner}" "${word}"
    done
  done < <(printf '%s\n' "${names[@]}" | LC_ALL=C sort)
}
