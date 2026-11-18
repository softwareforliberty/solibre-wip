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
 * One round: SIGKILL to each process in the virtual processes folder whose
 * real uid is listed and which has not ended, through a pidfd, so the process
 * signalled is the one whose uid was read. A process has ended when its pidfd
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
