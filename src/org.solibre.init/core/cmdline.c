#include <string.h>

#include "cmdline.h"
#include "words.h"

#define EDITION_KEY "solibre.edition="
#define EDITION_ID_MAX 64 // longest edition id the spec allows

static bool is_label_char(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

bool cmdline_edition_id_valid(const char *id)
{
	size_t len = strlen(id);

	if (!len || len > EDITION_ID_MAX)
		return false;
	for (size_t i = 0; i < len; i++) {
		if (is_label_char(id[i]))
			continue;
		/* A hyphen only joins two labels. */
		if (id[i] != '-' || !i || i == len - 1 || id[i + 1] == '-')
			return false;
	}
	return true;
}

/* Finds the value after the key in the word starting at p, or NULL. */
static const char *word_value(const char *p, size_t len)
{
	size_t key_len = strlen(EDITION_KEY);

	if (len < key_len || strncmp(p, EDITION_KEY, key_len))
		return NULL;
	return p + key_len;
}

enum cmdline_result cmdline_edition(const char *cmdline, char *id, size_t size)
{
	const char *value = NULL;
	size_t value_len = 0;
	const char *p = cmdline;

	while (*p) {
		const char *end;
		const char *found;

		while (words_is_space(*p))
			p++;
		end = p;
		while (*end && !words_is_space(*end))
			end++;
		found = word_value(p, (size_t)(end - p));
		if (found) {
			value = found;
			value_len = (size_t)(end - found);
		}
		p = end;
	}
	if (!value)
		return CMDLINE_NO_EDITION;
	if (value_len >= size)
		value_len = size - 1;
	memcpy(id, value, value_len);
	id[value_len] = '\0';
	return cmdline_edition_id_valid(id) ? CMDLINE_OK : CMDLINE_INVALID;
}

bool cmdline_args_poweroff(int argc, char **argv)
{
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "poweroff"))
			return true;
	}
	return false;
}
