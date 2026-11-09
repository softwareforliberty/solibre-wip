/*
 * A minimal test harness: CHECK records a failed condition and carries on,
 * and check_status() turns the count into the test binary's exit status.
 */
#ifndef CHECK_H
#define CHECK_H

#include <stdio.h>
#include <string.h>

static int check_failures;

#define CHECK(cond)                                                   \
	do {                                                          \
		if (!(cond)) {                                        \
			printf("%s:%d: check failed: %s\n", __FILE__, \
			       __LINE__, #cond);                      \
			check_failures++;                             \
		}                                                     \
	} while (0)

#define CHECK_STR(actual, expected)                                        \
	do {                                                               \
		const char *actual_ = (actual);                            \
		const char *expected_ = (expected);                        \
		if (strcmp(actual_, expected_) != 0) {                     \
			printf("%s:%d: got '%s', wanted '%s'\n", __FILE__, \
			       __LINE__, actual_, expected_);              \
			check_failures++;                                  \
		}                                                          \
	} while (0)

static inline int check_status(void)
{
	return check_failures == 0 ? 0 : 1;
}

#endif /* CHECK_H */
