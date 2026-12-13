/*
 * Listing lines: the init message that names a directory's entries (R29).
 * Pure logic.
 */
#ifndef CORE_LISTING_H
#define CORE_LISTING_H

#include <stddef.h>

/**
 * listing_line() - Write "<dir> contains: <names>".
 * @out: Buffer for the line.
 * @size: Size of @out in bytes.
 * @dir: The directory's path.
 * @names: The entries, "." and ".." included. Sorted in place.
 * @n: How many names.
 *
 * The names are sorted by byte value, leave out "." and "..", and are
 * separated by single spaces.
 *
 * Return: 0, or -ENAMETOOLONG when the line and its NUL don't fit.
 */
int listing_line(char *out, size_t size, const char *dir, const char **names,
		 size_t n);

#endif /* CORE_LISTING_H */
