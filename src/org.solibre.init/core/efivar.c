#include <errno.h>
#include <stdint.h>

#include "efivar.h"

#define ATTRIBUTE_BYTES 4 // the attribute word before the value
#define HIGH_SURROGATE_FIRST 0xD800U
#define LOW_SURROGATE_FIRST 0xDC00U
#define SURROGATE_LAST 0xDFFFU
#define UTF8_CONTINUATION 0x80U
#define UTF8_SIX_BITS 0x3FU

/* Splits cp into its UTF-8 bytes and returns how many there are. */
static size_t encode_utf8(uint32_t cp, unsigned char *bytes)
{
	if (cp < 0x80U) {
		bytes[0] = (unsigned char)cp;
		return 1;
	}
	if (cp < 0x800U) {
		bytes[0] = (unsigned char)(0xC0U | (cp >> 6));
		bytes[1] = (unsigned char)(UTF8_CONTINUATION |
					   (cp & UTF8_SIX_BITS));
		return 2;
	}
	if (cp < 0x10000U) {
		bytes[0] = (unsigned char)(0xE0U | (cp >> 12));
		bytes[1] = (unsigned char)(UTF8_CONTINUATION |
					   ((cp >> 6) & UTF8_SIX_BITS));
		bytes[2] = (unsigned char)(UTF8_CONTINUATION |
					   (cp & UTF8_SIX_BITS));
		return 3;
	}
	bytes[0] = (unsigned char)(0xF0U | (cp >> 18));
	bytes[1] = (unsigned char)(UTF8_CONTINUATION |
				   ((cp >> 12) & UTF8_SIX_BITS));
	bytes[2] = (unsigned char)(UTF8_CONTINUATION |
				   ((cp >> 6) & UTF8_SIX_BITS));
	bytes[3] = (unsigned char)(UTF8_CONTINUATION | (cp & UTF8_SIX_BITS));
	return 4;
}

static uint32_t unit_at(const unsigned char *raw, size_t i)
{
	return (uint32_t)raw[i] | ((uint32_t)raw[i + 1] << 8);
}

/*
 * Reads the code point at byte offset i, and sets *bytes to how many bytes
 * of UTF-16 it took.
 */
static int next_point(const unsigned char *raw, size_t len, size_t i,
		      uint32_t *cp, size_t *bytes)
{
	uint32_t first = unit_at(raw, i);
	uint32_t second;

	*bytes = 2;
	*cp = first;
	if (first < HIGH_SURROGATE_FIRST || first > SURROGATE_LAST)
		return 0;
	if (first >= LOW_SURROGATE_FIRST || i + 4 > len)
		return -EILSEQ;
	second = unit_at(raw, i + 2);
	if (second < LOW_SURROGATE_FIRST || second > SURROGATE_LAST)
		return -EILSEQ;
	*cp = 0x10000U + ((first - HIGH_SURROGATE_FIRST) << 10) +
	      (second - LOW_SURROGATE_FIRST);
	*bytes = 4;
	return 0;
}

int efivar_utf8(const unsigned char *raw, size_t len, char *out, size_t size)
{
	size_t pos = 0;
	size_t i = ATTRIBUTE_BYTES;

	if (len < ATTRIBUTE_BYTES || size == 0)
		return -EINVAL;
	while (i + 2 <= len && unit_at(raw, i) != 0) {
		unsigned char utf8[4];
		uint32_t cp;
		size_t units;
		size_t count;
		int err = next_point(raw, len, i, &cp, &units);

		if (err)
			return err;
		count = encode_utf8(cp, utf8);
		if (pos + count >= size)
			return -ENAMETOOLONG;
		for (size_t k = 0; k < count; k++)
			out[pos++] = (char)utf8[k];
		i += units;
	}
	out[pos] = '\0';
	return 0;
}
