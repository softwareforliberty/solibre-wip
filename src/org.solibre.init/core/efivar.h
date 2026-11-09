/*
 * EFI variables: decoding the file efivarfs presents (R23). Pure logic.
 */
#ifndef CORE_EFIVAR_H
#define CORE_EFIVAR_H

#include <stddef.h>

/**
 * efivar_utf8() - Decode the UTF-16LE string in an EFI variable file.
 * @raw: The file's bytes: a 4-byte attribute header, then the value.
 * @len: Number of bytes in @raw.
 * @out: Receives the value as a NUL-terminated UTF-8 string.
 * @size: Size of @out in bytes.
 *
 * The value ends at the first NUL code unit, or at the end of @raw.
 *
 * Return: 0, -EILSEQ for invalid UTF-16, -EINVAL when @raw is shorter than
 * the header or @size is 0, or -ENAMETOOLONG when the result doesn't fit.
 */
int efivar_utf8(const unsigned char *raw, size_t len, char *out,
		size_t size);

#endif /* CORE_EFIVAR_H */
