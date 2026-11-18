/*
 * The sweep that ends every live process of some users: init's R52 and R53.
 */
#ifndef SYS_SWEEP_H
#define SYS_SWEEP_H

#include <stddef.h>
#include <sys/types.h>

/**
 * sweep_end_uids() - End every live process of some users (scene-workers R52,
 * R53).
 * @uids: The real uids.
 * @n: How many.
 *
 * One round: first `sweep_kill_all()`, then SIGKILL to each process in the
 * virtual processes folder whose real uid is listed and which has not ended,
 * through a pidfd, so the process signalled is the one whose uid was read. A process has ended when its pidfd
 * is readable, which is once its whole thread group has: a leader that exited
 * while its threads run shows `State: Z`, and is still ended here. The only
 * caller of pidfd_send_signal.
 *
 * Return: How many such processes are still alive after the round. A process
 * that has ended and is not yet reaped counts as gone: init reaps its own
 * children.
 */
int sweep_end_uids(const uid_t *uids, size_t n);

/**
 * sweep_kill_all() - SIGKILL to every process that each user may signal, so a
 * process that forks and ends its parent in a loop, and changes pid faster
 * than a round can list and signal, is stopped (scene-workers R52, R53).
 * @uids: The real uids.
 * @n: How many.
 *
 * For each uid, a child takes the uid as its real, effective and saved id,
 * which leaves it no capability, and calls `kill(-1, SIGKILL)`: the kernel
 * signals every process whose real or saved uid is the uid, with the process
 * list locked, and a fork that races a fatal signal fails. Nothing else is
 * signalled. The caller needs CAP_SETUID, and waits for each child.
 */
void sweep_kill_all(const uid_t *uids, size_t n);

/**
 * sweep_end_uids_in() - sweep_end_uids() over another processes folder, so
 * that a test can sweep the build container's.
 * @folder: The folder of one folder per pid, each with a `status` file.
 * @uids: The real uids.
 * @n: How many.
 *
 * Return: As sweep_end_uids().
 */
int sweep_end_uids_in(const char *folder, const uid_t *uids, size_t n);

#endif /* SYS_SWEEP_H */
