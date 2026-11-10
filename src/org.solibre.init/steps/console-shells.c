#include <signal.h>
#include <stdio.h>
#include <string.h>

#include <solibre/paths.h>

#include "../core/array.h"
#include "../sys/events.h"
#include "../sys/pid1.h"
#include "../sys/rootfs.h"
#include "console-shells.h"

#define PATH_BYTES 128 // a bundle or the temp folder
#define TEMP_MODE 0700

/* The shutdown requests init handles: the spec's Shutdown table. */
static const int SHUTDOWN_SIGNALS[] = { SIGUSR2, SIGTERM, SIGUSR1 };

static void temp_folder(char *out, size_t size)
{
	const char *const format =
		SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE_BUNDLE_FMT;

	/* The format is a literal from paths.h. */
	snprintf(out, size, format, SOLIBRE_BASH_BUNDLE); // Flawfinder: ignore
}

void console_shells_prepare(const struct pid1 *p)
{
	char dir[PATH_BYTES];
	int err;

	temp_folder(dir, sizeof(dir));
	err = rootfs_mkdir_parents(dir, TEMP_MODE);
	if (err)
		pid1_fail(p, "cannot create %s: %s", dir, strerror(-err));
	err = events_setup(SHUTDOWN_SIGNALS, ARRAY_SIZE(SHUTDOWN_SIGNALS));
	if (err)
		pid1_fail(p, "cannot set up shutdown: %s", strerror(-err));
}
