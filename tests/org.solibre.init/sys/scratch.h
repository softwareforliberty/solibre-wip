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

/* Makes the file at path holding text. */
static inline void scratch_write_file(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (!f) {
		printf("cannot write %s\n", path);
		exit(1);
	}
	fputs(text, f);
	fclose(f);
}

/*
 * Makes a fresh directory named prefix.XXXXXX in root, under the directory
 * given as the first argument (or the current one). Exits the test with
 * status 1 when it cannot be made.
 */
static inline void scratch_enter(char *root, size_t size, const char *prefix,
				 int argc, char **argv)
{
	snprintf(root, size, "%s/%s.XXXXXX", argc > 1 ? argv[1] : ".", prefix);
	if (!mkdtemp(root)) {
		printf("cannot make a test directory\n");
		exit(1);
	}
}

#endif /* SCRATCH_H */
