/*
 * The edition init's sequence (R29 to R32). It reaches Linux only through
 * sys/, so the step tests can link it against fake edges.
 */
#ifndef STEPS_EDITION_INIT_STEPS_H
#define STEPS_EDITION_INIT_STEPS_H

#include "../sys/pid1.h"

#define SESSION_EDITION_BYTES 80 // an edition id is at most 64 characters

/**
 * struct session - What the edition init's steps share.
 * @pid1: The process state.
 * @edition: The edition id.
 */
struct session {
	struct pid1 pid1;
	char edition[SESSION_EDITION_BYTES];
};

/**
 * session_read_edition() - Read the edition id again.
 * @s: The shared state.
 *
 * The earlier stage isn't trusted (R32).
 */
void session_read_edition(struct session *s);

/**
 * session_list_folders() - Print the listing lines for three folders.
 * @s: The shared state.
 *
 * The folders are the root, the library and the runtime folder (R29).
 */
void session_list_folders(struct session *s);

/**
 * session_list_mounts() - Print a line for each mount.
 * @s: The shared state.
 *
 * The lines follow the table's order (R30).
 */
void session_list_mounts(struct session *s);

/**
 * session_probe_write() - Check that the edition is read-only.
 * @s: The shared state.
 *
 * Tries to create a file in /system/current and checks that it refuses
 * (R31).
 */
void session_probe_write(struct session *s);

/**
 * session_banner() - Print which edition booted on which kernel.
 * @s: The shared state.
 *
 * See R32.
 */
void session_banner(struct session *s);

/**
 * session_finish() - Power off when asked to, or start the console shells.
 * @s: The shared state.
 *
 * With the bare word poweroff on the command line, say so and power off
 * (console-shell R26). Otherwise prepare and run the console shells
 * (console-shell R25), which never end.
 *
 * Context: Never returns.
 */
void session_finish(struct session *s) __attribute__((noreturn));

/**
 * session_run() - Run every step in order, then finish.
 * @s: The shared state, with its pid1 filled in.
 *
 * Context: Never returns.
 */
void session_run(struct session *s) __attribute__((noreturn));

#endif /* STEPS_EDITION_INIT_STEPS_H */
