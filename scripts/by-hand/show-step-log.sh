#!/usr/bin/env bash
#
# Task: summarizes the time lines of the step log or of saved gate output
#
# Summarise time lines: the step log of this checkout's instance, or the time
# lines of any files, such as a saved gate or audit output (step-log spec
# R14 to R18). Prints, leaving out each section with nothing in it, the
# timed items with no end line, the ten slowest, the commands that took the
# most time in all, and what waited longest. A file of - is standard input.
#
# When:    by hand, to see where a run's time went.
# How:     run (bash).
# Started: a person or agent.
#
# Usage: scripts/by-hand/show-step-log.sh [--run <id>] [<file>...]
#
# Exit status: 0; 1 when a file can't be read; 2 on a usage error; the status
# of scripts/instance log when that fails.
#
# Guides: languages/BASH

set -euo pipefail

SCRIPTS_DIR="$(cd -- "$(dirname -- "$0")/.." && pwd)"
readonly SCRIPTS_DIR
INSTANCE_CLI="${INSTANCE_CLI:-${SCRIPTS_DIR}/instance}"
readonly INSTANCE_CLI
readonly USAGE='usage: step-log [--run <id>] [<file>...]'

#######################################
# Print the summary of the time lines on standard input.
# Arguments:
#   The run id to keep, or empty for every run.
#######################################
summarise() {
  LC_ALL=C awk -v run="$1" -f "${SCRIPTS_DIR}/lib/step-log/summary.awk"
}

#######################################
# Print the summary of the files, or of the step log with no file. Prints
# nothing on stdout when a file can't be read or the step log can't be.
# Arguments:
#   The run id to keep, or empty for every run, then the files.
# Returns:
#   0, 1 when a file can't be read, or the status of scripts/instance log.
#######################################
summarise_files() {
  local run="$1" file text
  shift
  for file in "$@"; do
    if [[ "${file}" != - && (-d "${file}" || ! -r "${file}") ]]; then
      printf 'step-log: cannot read %s\n' "${file}" >&2
      return 1
    fi
  done
  if (($# == 0)); then
    # Read whole before printing, so a failure leaves stdout empty.
    text="$("${INSTANCE_CLI}" log)" || return "$?"
    summarise "${run}" <<<"${text}"
  else
    cat -- "$@" | summarise "${run}"
  fi
}

#######################################
# Read the options, then summarise the files, or the step log with no file.
# Arguments:
#   The options and the files.
# Returns:
#   2 on a usage error, else the status of summarise_files.
#######################################
main() {
  local run=''
  while (($# > 0)); do
    case "$1" in
      --run)
        if (($# < 2)); then
          printf '%s\n' "${USAGE}" >&2
          script_log_reason 'the arguments do not match the usage'
          return 2
        fi
        run="$2"
        shift 2
        ;;
      --)
        shift
        break
        ;;
      -*)
        # A lone - is standard input, a file; any other is an option.
        [[ "$1" != - ]] || break
        printf '%s\n' "${USAGE}" >&2
        script_log_reason 'the arguments do not match the usage'
        return 2
        ;;
      *) break ;;
    esac
  done
  summarise_files "${run}" "$@"
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../lib/script-log.sh"
script_log_start "$@"
main "$@"
