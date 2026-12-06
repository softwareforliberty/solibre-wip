# Measurements: step-log

## Q1: a no-change gate run, in a gate copy, at most 3% slower

Method (spec Q1): the commit before the task, `946e05f7`, against the head
(`17b29e54`), back to back in one checkout, each warm: `git switch --detach
946e05f7`, `scripts/instance ensure`, `scripts/check` four times with the
first as the warm-up; then back to `vibe/step-log`, `scripts/instance
ensure`, four runs. The median of the three warm runs is compared. The head
has the review round's cuts to the sandbox's per-step cost (no `date` for the
epoch, no `mkdir`, subshell or `printf | wc` per line, no size check for a
step's end line) and to the host's timer (no `date` for the start time).

| Run | Base `946e05f7` | Head `17b29e54` |
| --- | --- | --- |
| 1 (warm-up) | 230 s | 189 s |
| 2 | 175 s | 186 s |
| 3 | 177 s | 180 s |
| 4 | 179 s | 182 s |
| Median of 2 to 4 | 177 s | 182 s |

The head takes 2.8% longer than the base, inside the 3% of Q1. The warm
runs span 175-179 s for the base and 180-186 s for the head, and an earlier
base median was 193 s, so the margin is smaller than the run-to-run noise.
The head's
runs also include the task's own new test files (the base's do not), so the
figure is conservative. Logs: `.vibes/step-log/q1-base-*.log` and
`q1-head-*.log` (git-ignored).

Before the cuts the same comparison gave +8.3% (base median 193 s, head
209 s), with the shell tests about 5 s slower for the added test files and
the c++ static analysis up from 17-19 s to 22 s.
