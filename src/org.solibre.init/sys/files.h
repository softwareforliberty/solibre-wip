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
 * Return: The number of bytes read, -EFBIG when the file doesn't fit, or
 * another negative errno.
 */
long files_read(const char *path, char *buf, size_t size);

#endif /* SYS_FILES_H */
