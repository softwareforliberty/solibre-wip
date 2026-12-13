/*
 * Paths: joining names onto a base path in a caller's buffer. Pure logic;
 * the init never allocates.
 */
#ifndef CORE_PATH_H
#define CORE_PATH_H

#include <stddef.h>

/**
 * path_join() - Join a name onto a directory path.
 * @dst: Buffer for the result.
 * @size: Size of @dst in bytes.
 * @dir: The directory. The root adds no second slash.
 * @name: The name to append, without a leading slash.
 *
 * Return: 0, or -ENAMETOOLONG when the result and its NUL don't fit.
 */
int path_join(char *dst, size_t size, const char *dir, const char *name);

/**
 * path_cat() - Put an absolute path under a prefix.
 * @dst: Buffer for the result.
 * @size: Size of @dst in bytes.
 * @prefix: The directory to put it under. The root adds nothing.
 * @path: The absolute path to append.
 *
 * Return: 0, or -ENAMETOOLONG when the result and its NUL don't fit.
 */
int path_cat(char *dst, size_t size, const char *prefix, const char *path);

/**
 * path_format() - Put a name into a paths.h format.
 * @dst: Buffer for the result.
 * @size: Size of @dst in bytes.
 * @format: A format from <solibre/paths.h>, with one `%s`.
 * @arg: What the `%s` takes.
 *
 * Return: 0, or -ENAMETOOLONG when the result and its NUL don't fit.
 */
int path_format(char *dst, size_t size, const char *format, const char *arg);

#endif /* CORE_PATH_H */
