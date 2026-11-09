/*
 * Helpers for the tests that write files under a scratch directory.
 */
#ifndef SCRATCH_H
#define SCRATCH_H

#include <stdio.h>
#include <stdlib.h>

/* Builds root/name in path. */
static inline void scratch_path_under(const char *root, char *path, size_t size,
				    const char *name)
{
	snprintf(path, size, "%s/%s", root, name);
}

/*
 * Makes a fresh directory named prefix.XXXXXX in root, under the directory
 * given as the first argument (or the current one). Returns 0, or 1 when it
 * cannot be made.
 */
static inline int scratch_make_root(char *root, size_t size, const char *prefix,
				  int argc, char **argv)
{
	snprintf(root, size, "%s/%s.XXXXXX", argc > 1 ? argv[1] : ".", prefix);
	if (!mkdtemp(root)) {
		printf("cannot make a test directory\n");
		return 1;
	}
	return 0;
}

#endif /* SCRATCH_H */
