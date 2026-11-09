#include <string.h>

#include "cmdline.h"

#define EDITION_KEY "solibre.edition="
#define EDITION_ID_MAX 64 // longest edition id the spec allows

static bool is_space(char c)
{
	return c == ' ' || c == '\t' || c == '\n';
}

static bool is_label_char(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

bool cmdline_edition_id_valid(const char *id)
{
	size_t len = strlen(id);

	if (len == 0 || len > EDITION_ID_MAX)
		return false;
	for (size_t i = 0; i < len; i++) {
		if (is_label_char(id[i]))
			continue;
		// A hyphen only joins two labels.
		if (id[i] != '-' || i == 0 || i == len - 1 || id[i + 1] == '-')
			return false;
	}
	return true;
}

/* Finds the value after the key in the word starting at p, or NULL. */
static const char *word_value(const char *p, size_t len)
{
	size_t key_len = strlen(EDITION_KEY);

	if (len < key_len || strncmp(p, EDITION_KEY, key_len) != 0)
		return NULL;
	return p + key_len;
}

enum cmdline_result cmdline_edition(const char *cmdline, char *id,
				    size_t size)
{
	const char *value = NULL;
	size_t value_len = 0;
	const char *p = cmdline;

	while (*p != '\0') {
		const char *end;
		const char *found;

		while (is_space(*p))
			p++;
		end = p;
		while (*end != '\0' && !is_space(*end))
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
		if (strcmp(argv[i], "poweroff") == 0)
			return true;
	}
	return false;
}
