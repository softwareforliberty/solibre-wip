#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

#include <solibre/identities.h>
#include <solibre/paths.h>

#include "../core/array.h"
#include "../core/path.h"
#include "../sys/console.h"
#include "../sys/owners.h"
#include "../sys/pid1.h"
#include "../sys/process.h"
#include "../sys/sweep.h"
#include "services.h"
#include "user.h"

#define PATH_BYTES 256
#define SERVICE_UMASK 022
#define KMSG_NAME "kmsg" // the kernel log, under the devices folder
#define MS_PER_SECOND 1000

#define SETTINGS_MODE 0755 // R54, the spec's Owners and modes
#define RUNTIME_MODE 0755  // R55

static void give_config_roots(const struct pid1 *p, const char *edition);
static int make_runtime_folder(const struct service_row *row);
static void flush_tty1(struct supervisor *sup);

#define DISPLAY_FAILING "the display keeps failing; starting a shell on tty1"

/*
 * The table: the pure supervisor decides by each row's rule, and the steps
 * below run, say and hook by the rest of it, so the steps name no service. The
 * two helpers and the display core are one group, whose release hands tty1
 * back, and the core starts only while both helpers run (R22).
 */
static const struct service_row ROWS[SERVICE_ROWS] = {
	/* The config service backs off (R56), takes the edition id (R49), has its
	 * roots given once (R54) and its runtime folder made each start (R55). */
	[SERVICE_CONFIG] = { { 0, 0, SERVICE_BACKS_OFF, false },
			     SOLIBRE_CONFIG_BUNDLE,
			     SOLIBRE_CONFIG_SERVICE_COMMAND,
			     "the config service",
			     "the config service keeps failing",
			     SOLIBRE_IDENTITY_CONFIG_UID,
			     SOLIBRE_IDENTITY_CONFIG_GID,
			     true,
			     give_config_roots,
			     make_runtime_folder,
			     NULL },
	/* The pinned-places service starts only while the config service runs,
	 * backs off, takes no argument and has its runtime folder made each
	 * start, as the config service has (pinned-folders R23). */
	[SERVICE_PINNED_PLACES] = { { 0, SERVICE_NEEDS(SERVICE_CONFIG),
				      SERVICE_BACKS_OFF, false },
				    SOLIBRE_PINNED_PLACES_BUNDLE,
				    SOLIBRE_PINNED_PLACES_SERVICE_COMMAND,
				    "the pinned-places service",
				    "the pinned-places service keeps failing",
				    SOLIBRE_IDENTITY_PINNED_PLACES_UID,
				    SOLIBRE_IDENTITY_PINNED_PLACES_GID,
				    false,
				    NULL,
				    make_runtime_folder,
				    NULL },
	[SERVICE_DEVICE_HELPER] = { { SERVICE_GROUP_DISPLAY, 0,
				      SERVICE_FAILS_GROUP, false },
				    SOLIBRE_DISPLAY_BUNDLE,
				    SOLIBRE_DEVICE_HELPER_COMMAND,
				    "the device helper",
				    DISPLAY_FAILING,
				    0,
				    0,
				    false,
				    NULL,
				    NULL,
				    flush_tty1 },
	[SERVICE_PROCESS_HELPER] = { { SERVICE_GROUP_DISPLAY, 0,
				       SERVICE_FAILS_GROUP, false },
				     SOLIBRE_DISPLAY_BUNDLE,
				     SOLIBRE_PROCESS_HELPER_COMMAND,
				     "the process helper",
				     DISPLAY_FAILING,
				     0,
				     0,
				     false,
				     user_step_make_folders,
				     NULL,
				     NULL },
	[SERVICE_DISPLAY_CORE] = { { SERVICE_GROUP_DISPLAY,
				     SERVICE_NEEDS(SERVICE_DEVICE_HELPER) |
					     SERVICE_NEEDS(
						     SERVICE_PROCESS_HELPER),
				     SERVICE_FAILS_GROUP, true },
				   SOLIBRE_DISPLAY_BUNDLE,
				   SOLIBRE_DISPLAY_CORE_COMMAND,
				   "the display core",
				   DISPLAY_FAILING,
				   SOLIBRE_IDENTITY_DISPLAY_UID,
				   SOLIBRE_IDENTITY_DISPLAY_GID,
				   false,
				   NULL,
				   NULL,
				   NULL },
};

/* R54: gives one settings root to `config`, unless its path was cut. A
 * failure prints one line. */
static void give_root(const struct pid1 *p, const char *path, int err)
{
	if (!err)
		err = owners_give(path, SOLIBRE_IDENTITY_CONFIG_UID,
				  SOLIBRE_IDENTITY_CONFIG_GID, SETTINGS_MODE);
	if (err)
		console_say(&p->con, "cannot give %s to the config service: %s",
			    path, strerror(-err));
}

/* R54: the edition's and the machine's settings roots, which `config` owns. */
static void give_config_roots(const struct pid1 *p, const char *edition)
{
	char path[PATH_BYTES];
	int err = path_format(
		path, sizeof(path),
		SOLIBRE_PATH_LIBRARY_SETTINGS_EDITIONS_EDITION_ID_FMT, edition);

	give_root(p, path, err);
	give_root(p, SOLIBRE_PATH_LIBRARY_SETTINGS_MACHINE, 0);
}

/* R55: the runtime folder, made before each start. */
static int make_runtime_folder(const struct service_row *row)
{
	char path[PATH_BYTES];
	int err = path_format(path, sizeof(path),
			      SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE_BUNDLE_FMT,
			      row->bundle);

	return err ? err :
		     owners_make_folder(path, row->uid, row->gid, RUNTIME_MODE);
}

void services_step_init(struct services *s)
{
	struct service_rule rules[SERVICE_ROWS] = { 0 };

	for (size_t i = 0; i < SERVICE_ROWS; i++)
		rules[i] = ROWS[i].rule;
	services_init(s, rules, SERVICE_ROWS);
}

void services_step_prepare(const struct pid1 *p, const char *edition)
{
	for (size_t i = 0; i < SERVICE_ROWS; i++) {
		if (ROWS[i].prepare)
			ROWS[i].prepare(p, edition);
	}
}

int services_step_program_path(char *out, size_t size,
			       const struct service_row *row)
{
	const char *const format =
		SOLIBRE_PATH_SYSTEM_CURRENT_SERVICES_BUNDLE_FMT;
	char bundle[PATH_BYTES];
	/* The format is a literal from paths.h. */
	int n = snprintf(bundle, sizeof(bundle), format, // Flawfinder: ignore
			 row->bundle);

	if (n < 0 || (size_t)n >= sizeof(bundle))
		return -ENAMETOOLONG;
	return path_join(out, size, bundle, row->command);
}

/* Says what a start failure, an end or a failure earned, in order. */
static void say_notes(const struct pid1 *p, const struct service_notes *notes,
		      int err)
{
	const struct service_row *row = &ROWS[notes->row];

	if (notes->cannot_start)
		console_say(&p->con, "cannot start %s: %s", row->text,
			    strerror(-err));
	if (notes->keeps_failing || notes->group_failed)
		console_say(&p->con, "%s", row->failing);
}

/* Starts a row's program as a service. Return: 0, or a negative errno. */
static int spawn_row(const struct service_row *row, const char *edition,
		     pid_t *pid)
{
	char path[PATH_BYTES];
	char kmsg[PATH_BYTES];
	char *argv[3] = { (char *)row->command, NULL, NULL };
	char *envp[] = { NULL };
	struct process_start start;
	int err = services_step_program_path(path, sizeof(path), row);

	if (!err && row->before_start)
		err = row->before_start(row);
	if (!err)
		err = path_join(kmsg, sizeof(kmsg),
				SOLIBRE_PATH_VIRTUAL_DEVICES, KMSG_NAME);
	if (err)
		return err;
	if (row->takes_edition)
		argv[1] = (char *)edition;
	start = (struct process_start){ .device = kmsg,
					.session = PROCESS_AS_SERVICE,
					.program = path,
					.argv = argv,
					.envp = envp,
					.dir = SOLIBRE_PATH_ROOT,
					.umask = SERVICE_UMASK,
					.uid = row->uid,
					.gid = row->gid };
	return process_spawn(&start, pid);
}

void services_step_start(const struct pid1 *p, struct services *s, size_t which,
			 long long now_ms, const char *edition)
{
	pid_t pid = 0;
	int err = spawn_row(&ROWS[which], edition, &pid);

	if (err) {
		struct service_notes notes =
			services_start_failed(s, which, now_ms);

		say_notes(p, &notes, err);
		return;
	}
	services_started(s, which, (long)pid, now_ms);
}

/* R22: an end by a signal leaves a line in the kernel log; an exit none. */
static void log_signal(const struct services *s, pid_t pid, int signal)
{
	size_t row;
	char kmsg[PATH_BYTES];

	if (signal == 0 || !services_find(s, (long)pid, &row))
		return;
	if (path_join(kmsg, sizeof(kmsg), SOLIBRE_PATH_VIRTUAL_DEVICES,
		      KMSG_NAME))
		return;
	console_log(kmsg, "%s ended by signal %d", ROWS[row].text, signal);
}

bool services_step_ended(const struct pid1 *p, struct services *s, pid_t pid,
			 int signal, long long now_ms)
{
	struct service_notes notes;

	log_signal(s, pid, signal);
	notes = services_ended(s, (long)pid, now_ms);

	if (notes.ours)
		say_notes(p, &notes, 0);
	return notes.ours;
}

void services_step_signal(struct services *s, size_t which)
{
	pid1_signal((pid_t)s->procs[which].pid, SIGTERM);
	services_signalled(s, which);
}

void services_step_end_leftovers(const struct pid1 *p, struct services *s,
				 long long now_ms)
{
	static const uid_t DISPLAY_ONLY[] = { SOLIBRE_IDENTITY_DISPLAY_UID };
	static const uid_t ALL[] = { SOLIBRE_IDENTITY_DISPLAY_UID,
				     SOLIBRE_IDENTITY_DISPLAY_WORKER_UID,
				     SOLIBRE_IDENTITY_APP_UID,
				     SOLIBRE_IDENTITY_DESKTOP_UID };
	bool all = services_end_all(s);
	int remaining =
		all ? sweep_end_uids(ALL, ARRAY_SIZE(ALL)) :
		      sweep_end_uids(DISPLAY_ONLY, ARRAY_SIZE(DISPLAY_ONLY));

	if (services_leftovers(s, all, remaining, now_ms))
		console_say(&p->con,
			    "display processes remain after %d seconds",
			    SERVICES_SWEEP_MS / MS_PER_SECOND);
}

/* The display group's release: the input pending on tty1 is discarded, so
 * keys typed into the scene don't reach the shell started there. */
static void flush_tty1(struct supervisor *sup)
{
	if (supervisor_release(sup, "tty1"))
		console_flush_input("tty1");
}

void services_step_release(struct services *s, size_t group,
			   struct supervisor *sup)
{
	for (size_t i = 0; i < SERVICE_ROWS; i++) {
		if ((size_t)ROWS[i].rule.group == group &&
		    ROWS[i].rule.policy == SERVICE_FAILS_GROUP &&
		    ROWS[i].on_release)
			ROWS[i].on_release(sup);
	}
	services_released(s, group);
}
