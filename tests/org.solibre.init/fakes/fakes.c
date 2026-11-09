#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../src/org.solibre.init/sys/console.h"
#include "../../../src/org.solibre.init/sys/files.h"
#include "../../../src/org.solibre.init/sys/pid1.h"
#include "fakes.h"

struct fake fake;

void fake_reset(void)
{
	memset(&fake, 0, sizeof(fake));
}

int fake_boot_fails(void (*fn)(void *), void *arg)
{
	if (setjmp(fake.failed) != 0)
		return 1;
	fn(arg);
	return 0;
}

static const struct fake_file *file_at(const char *path)
{
	for (size_t i = 0; i < FAKE_FILES; i++) {
		if (fake.files[i].path && strcmp(fake.files[i].path, path) == 0)
			return &fake.files[i];
	}
	return NULL;
}

void console_say(const struct console *con, const char *fmt, ...)
{
	size_t used = strlen(fake.said);
	va_list args;

	(void)con;
	va_start(args, fmt);
	vsnprintf(fake.said + used, sizeof(fake.said) - used, fmt, args); // Flawfinder: ignore
	va_end(args);
	strncat(fake.said, "\n", sizeof(fake.said) - strlen(fake.said) - 1);
}

void pid1_fail(const struct pid1 *p, const char *fmt, ...)
{
	va_list args;

	(void)p;
	va_start(args, fmt);
	vsnprintf(fake.message, sizeof(fake.message), fmt, args); // Flawfinder: ignore
	va_end(args);
	longjmp(fake.failed, 1);
}

void pid1_finish(const struct pid1 *p)
{
	(void)p;
	abort();
}

long files_read(const char *path, char *buf, size_t size)
{
	const struct fake_file *f = file_at(path);

	if (!f)
		return -ENOENT;
	if (!f->content)
		return f->err;
	snprintf(buf, size, "%s", f->content);
	return (long)strlen(buf);
}
