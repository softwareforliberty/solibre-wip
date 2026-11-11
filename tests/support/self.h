/*
 * The path of the running test program, for the tests that start it again.
 * Needs _GNU_SOURCE (or _DEFAULT_SOURCE) before the first include.
 */
#ifndef SELF_H
#define SELF_H

#include <sys/types.h>
#include <unistd.h>

#include "check.h"

/* Writes the path of the running program, which no one else can change. */
static inline void self_path(char *out, size_t size)
{
	ssize_t len = readlink( // Flawfinder: ignore
		"/proc/self/exe", out, size - 1);

	if (len < 0)
		len = 0;
	out[len] = '\0';
	CHECK(len > 0);
}

#endif /* SELF_H */
