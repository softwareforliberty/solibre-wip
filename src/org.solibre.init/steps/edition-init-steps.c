#include <errno.h>
#include <string.h>
#include <sys/utsname.h>

#include <solibre/paths.h>

#include "../core/array.h"
#include "../core/listing.h"
#include "../core/mounttab.h"
#include "../core/path.h"
#include "../sys/console.h"
#include "../sys/files.h"
#include "console-shells.h"
#include "edition-id.h"
#include "edition-init-steps.h"

#define PATH_BYTES 256
#define NAMES_MAX 64 // entries of one folder the listing can hold
#define POOL_BYTES 2048
#define LINE_BYTES 512
#define TABLE_BYTES 8192 // the mount table, seven lines on this machine
#define PROBE_NAME ".write-probe" // created and removed again
#define MOUNTS_NAME "self/mounts" // under the processes mount

static void cannot_read(const struct session *s, const char *path, int err)
{
	pid1_fail(&s->pid1, "cannot read %s: %s", path, strerror(-err));
}

void session_read_edition(struct session *s)
{
	edition_id_read(&s->pid1, s->edition, sizeof(s->edition));
}

/* Prints the listing line of one folder. */
static void list_folder(const struct session *s, const char *dir)
{
	char pool[POOL_BYTES];
	char line[LINE_BYTES];
	const char *names[NAMES_MAX];
	size_t n;
	int err = files_names(dir, pool, sizeof(pool), names, NAMES_MAX, &n);

	if (!err)
		err = listing_line(line, sizeof(line), dir, names, n);
	if (err)
		cannot_read(s, dir, err);
	console_say(&s->pid1.con, "%s", line);
}

static const char *const LISTED_FOLDERS[] = {
	SOLIBRE_PATH_ROOT,
	SOLIBRE_PATH_LIBRARY,
	SOLIBRE_PATH_VIRTUAL_RUNTIME,
};

void session_list_folders(struct session *s)
{
	for (size_t i = 0; i < ARRAY_SIZE(LISTED_FOLDERS); i++)
		list_folder(s, LISTED_FOLDERS[i]);
}

/* Cuts the next line off *cursor, which ends at the end of the text. */
static char *next_line(char **cursor)
{
	char *line = *cursor;
	char *end = strchr(line, '\n');

	if (end) {
		*end = '\0';
		*cursor = end + 1;
	} else {
		*cursor = line + strlen(line);
	}
	return line;
}

void session_list_mounts(struct session *s)
{
	char table[TABLE_BYTES];
	char file[PATH_BYTES];
	char *cursor = table;

	if (path_join(file, sizeof(file), SOLIBRE_PATH_VIRTUAL_PROCESSES,
		      MOUNTS_NAME))
		pid1_fail(&s->pid1, "path too long: %s", MOUNTS_NAME);
	long len = files_read(file, table, sizeof(table));
	if (len < 0)
		cannot_read(s, file, (int)len);
	while (*cursor) {
		struct mount_entry e;

		if (mounttab_parse(next_line(&cursor), &e))
			cannot_read(s, file, -EINVAL);
		console_say(&s->pid1.con, "mount %s %s %s", e.point, e.type,
			    e.read_only ? "ro" : "rw");
	}
}

void session_probe_write(struct session *s)
{
	int err = files_probe_create(SOLIBRE_PATH_SYSTEM_CURRENT, PROBE_NAME);

	if (!err)
		pid1_fail(&s->pid1, "%s is writable",
			  SOLIBRE_PATH_SYSTEM_CURRENT);
	if (err != -EROFS)
		pid1_fail(&s->pid1, "write to %s failed: %s",
			  SOLIBRE_PATH_SYSTEM_CURRENT, strerror(-err));
	console_say(&s->pid1.con, "write to %s refused: %s",
		    SOLIBRE_PATH_SYSTEM_CURRENT, strerror(-err));
}

void session_banner(struct session *s)
{
	struct utsname u;
	int err = pid1_uname(&u);

	if (err)
		pid1_fail(&s->pid1, "cannot read the kernel version: %s",
			  strerror(-err));
	console_say(&s->pid1.con, "booted Solibre %s on Linux %s %s",
		    s->edition, u.release, u.machine);
}

void session_finish(struct session *s)
{
	if (s->pid1.poweroff) {
		console_say(&s->pid1.con, "powering off");
		pid1_finish(&s->pid1);
	}
	console_shells_prepare(&s->pid1);
	console_shells_supervise(&s->pid1, s->edition);
}

static void (*const STEPS[])(struct session *) = {
	session_read_edition, session_list_folders, session_list_mounts,
	session_probe_write,  session_banner,
};

void session_run(struct session *s)
{
	for (size_t i = 0; i < ARRAY_SIZE(STEPS); i++)
		STEPS[i](s);
	session_finish(s);
}
