#include <string.h>

#include <solibre/identities.h>
#include <solibre/paths.h>

#include "../core/array.h"
#include "../core/path.h"
#include "../sys/console.h"
#include "../sys/owners.h"
#include "user.h"

#define PATH_BYTES 256
#define USER_MODE 0700 // the spec's Built-in user table

/* The table: the home folder, then the six under it. */
static const char *const FORMATS[] = {
	SOLIBRE_PATH_USERS_USER_FMT,
	SOLIBRE_PATH_USERS_USER_DESKTOP_FMT,
	SOLIBRE_PATH_USERS_USER_DOCUMENTS_FMT,
	SOLIBRE_PATH_USERS_USER_DOWNLOADS_FMT,
	SOLIBRE_PATH_USERS_USER_MUSIC_FMT,
	SOLIBRE_PATH_USERS_USER_PICTURES_FMT,
	SOLIBRE_PATH_USERS_USER_VIDEOS_FMT,
};

void user_step_make_folders(const struct pid1 *p, const char *edition)
{
	char path[PATH_BYTES];

	(void)edition;
	for (size_t i = 0; i < ARRAY_SIZE(FORMATS); i++) {
		int err = path_format(path, sizeof(path), FORMATS[i],
				      SOLIBRE_BUILT_IN_USER);

		if (!err)
			err = owners_ensure_folder(
				path, SOLIBRE_IDENTITY_APP_UID,
				SOLIBRE_IDENTITY_APP_GID, USER_MODE);
		if (err)
			console_say(&p->con,
				    "init: cannot make %s for the user: %s",
				    path, strerror(-err));
	}
}
