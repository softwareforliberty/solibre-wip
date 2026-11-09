/*
 * Files: reading the small files the kernel presents. A thin edge over
 * open(2) and read(2); it returns negative errnos and prints nothing.
 */
#ifndef SYS_FILES_H
#define SYS_FILES_H

#include <stddef.h>

/**
 * files_read() - Read a small file into a buffer.
 * @path: The file.
 * @buf: Receives the contents, NUL-terminated.
 * @size: Size of @buf in bytes.
 *
 * Return: The number of bytes read, -EFBIG when the file has @size - 1 bytes
 * or more (it fills the buffer, leaving no room for a sure terminator), or
 * another negative errno.
 */
long files_read(const char *path, char *buf, size_t size);

/**
 * files_names() - List the entries of a directory.
 * @path: The directory.
 * @pool: Receives the names, one after another, each with its NUL.
 * @pool_size: Size of @pool in bytes.
 * @names: Receives a pointer to each name in @pool, "." and ".." included.
 * @cap: How many names @names holds.
 * @n: Receives how many names were stored.
 *
 * Return: 0, -E2BIG when there are more than @cap names, -ENOSPC when
 * @pool is full, or another negative errno.
 */
int files_names(const char *path, char *pool, size_t pool_size,
		const char **names, size_t cap, size_t *n);

/**
 * files_stat() - Check that a path exists.
 * @path: The path.
 *
 * Return: 0, or a negative errno.
 */
int files_stat(const char *path);

/**
 * files_probe_create() - Try to create a file, then remove it.
 * @dir: The folder.
 * @name: The file's name.
 *
 * Return: 0 when the file was created, so the folder is writable, or the
 * negative errno of the create, such as -EROFS.
 */
int files_probe_create(const char *dir, const char *name);

#endif /* SYS_FILES_H */
