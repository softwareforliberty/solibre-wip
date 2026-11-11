/*
 * A minimal test harness: CHECK records a failed condition and carries on,
 * and check_status() turns the count into the test binary's exit status.
 */
#ifndef CHECK_H
#define CHECK_H

#include <stdio.h>
#include <string.h>

/*
 * The C++ tests include this header too, and clang-tidy reads it as C++. It is
 * a C harness, so the checks that ask for C++ idioms are off for it.
 */
// NOLINTBEGIN(cppcoreguidelines-avoid-do-while,cppcoreguidelines-avoid-non-const-global-variables,cppcoreguidelines-macro-usage,cppcoreguidelines-pro-type-vararg,modernize-redundant-void-arg,modernize-use-std-print,readability-identifier-naming,readability-implicit-bool-conversion)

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
		if (strcmp(actual_, expected_)) {                          \
			printf("%s:%d: got '%s', wanted '%s'\n", __FILE__, \
			       __LINE__, actual_, expected_);              \
			check_failures++;                                  \
		}                                                          \
	} while (0)

static inline int check_status(void)
{
	return check_failures ? 1 : 0;
}
// NOLINTEND(cppcoreguidelines-avoid-do-while,cppcoreguidelines-avoid-non-const-global-variables,cppcoreguidelines-macro-usage,cppcoreguidelines-pro-type-vararg,modernize-redundant-void-arg,modernize-use-std-print,readability-identifier-naming,readability-implicit-bool-conversion)

#endif /* CHECK_H */
