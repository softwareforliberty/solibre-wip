/*
 * The edition init's sequence (R29 to R32). It reaches Linux only through
 * sys/, so the step tests can link it against fake edges.
 */
#ifndef STEPS_EDITION_INIT_STEPS_H
#define STEPS_EDITION_INIT_STEPS_H

#include "../sys/pid1.h"

#define SESSION_EDITION_BYTES 80 // an edition id is at most 64 characters

/* What the edition init's steps share. */
struct session {
	struct pid1 pid1;
	char edition[SESSION_EDITION_BYTES];
};

/**
 * session_read_edition() - Read the edition id again (R32); the earlier
 * stage isn't trusted.
 */
void session_read_edition(struct session *s);

/**
 * session_list_folders() - Print the listing lines for the root, the
 * library and the runtime folder (R29).
 */
void session_list_folders(struct session *s);

/**
 * session_list_mounts() - Print a line for each mount in table order
 * (R30).
 */
void session_list_mounts(struct session *s);

/**
 * session_probe_write() - Try to create a file in /system/current and
 * check that the read-only edition refuses (R31).
 */
void session_probe_write(struct session *s);

/**
 * session_banner() - Print which Solibre edition booted on which kernel
 * (R32).
 */
void session_banner(struct session *s);

/**
 * session_finish() - Say powering off when asked to, then finish (R32).
 * @s: The shared state.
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
