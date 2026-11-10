#include <string.h>

#include "ttys.h"

#define VT_PREFIX "tty"

const char *ttys_shell_name(const char *console)
{
	return strcmp(console, "tty0") ? console : "tty1";
}

const char *ttys_term(const char *console)
{
	size_t prefix = sizeof(VT_PREFIX) - 1;

	if (strncmp(console, VT_PREFIX, prefix) || !console[prefix])
		return "vt100";
	for (const char *c = console + prefix; *c; c++) {
		if (*c < '0' || *c > '9')
			return "vt100";
	}
	return "linux";
}
