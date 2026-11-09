#include <string.h>

#include <solibre/paths.h>

#include "../core/cmdline.h"
#include "../core/path.h"
#include "../sys/files.h"
#include "edition-id.h"

#define CMDLINE_NAME \
	"cmdline"	   // under the processes mount, as the kernel names it
#define CMDLINE_BYTES 4096 // the kernel's command line limit
#define PATH_BYTES 256

void edition_id_read(const struct pid1 *p, char *id, size_t size)
{
	char cmdline[CMDLINE_BYTES];
	char file[PATH_BYTES];
	long len;

	if (path_join(file, sizeof(file), SOLIBRE_PATH_VIRTUAL_PROCESSES,
		      CMDLINE_NAME) != 0)
		pid1_fail(p, "path too long: %s", CMDLINE_NAME);
	len = files_read(file, cmdline, sizeof(cmdline));
	if (len < 0)
		pid1_fail(p, "cannot read %s: %s", file, strerror((int)-len));
	switch (cmdline_edition(cmdline, id, size)) {
	case CMDLINE_NO_EDITION:
		pid1_fail(p, "no solibre.edition= on the kernel command line");
	case CMDLINE_INVALID:
		pid1_fail(p, "invalid edition id '%s'", id);
	case CMDLINE_OK:
		break;
	}
}
