#include <signal.h>
#include <stdio.h>
#include <string.h>

#include <solibre/identities.h>
#include <solibre/paths.h>

#include "../core/array.h"
#include "../core/path.h"
#include "../sys/console.h"
#include "../sys/pid1.h"
#include "../sys/process.h"
#include "../sys/sweep.h"
#include "display.h"

#define PATH_BYTES 256
#define SERVICE_UMASK 022
#define KMSG_NAME "kmsg" // the kernel log, under the devices folder
#define MS_PER_SECOND 1000

/* What differs between the three: the program, the identity and the words. */
struct program {
	const char *command;
	const char *text;
	uid_t uid;
	gid_t gid;
};

static const struct program PROGRAMS[DISPLAY_COUNT] = {
	[DISPLAY_DEVICE_HELPER] = { SOLIBRE_DEVICE_HELPER_COMMAND,
				    "the device helper", 0, 0 },
	[DISPLAY_PROCESS_HELPER] = { SOLIBRE_PROCESS_HELPER_COMMAND,
				     "the process helper", 0, 0 },
	[DISPLAY_CORE] = { SOLIBRE_DISPLAY_CORE_COMMAND, "the display core",
			   SOLIBRE_IDENTITY_DISPLAY_UID,
			   SOLIBRE_IDENTITY_DISPLAY_GID },
};

static void announce_failure(const struct pid1 *p)
{
	console_say(&p->con,
		    "the display keeps failing; starting a shell on tty1");
}

static void program_path(char *out, size_t size, const char *command)
{
	const char *const format =
		SOLIBRE_PATH_SYSTEM_CURRENT_SERVICES_BUNDLE_FMT;
	char bundle[PATH_BYTES];

	/* The format is a literal from paths.h. */
	snprintf(bundle, sizeof(bundle), format, // Flawfinder: ignore
		 SOLIBRE_DISPLAY_BUNDLE);
	snprintf(out, size, "%s/%s", bundle, command);
}

void display_step_start(const struct pid1 *p, struct display *d,
			enum display_which which, long long now_ms)
{
	const struct program *program = &PROGRAMS[which];
	char path[PATH_BYTES];
	char kmsg[PATH_BYTES];
	char *argv[] = { (char *)program->command, NULL };
	char *envp[] = { NULL };
	struct process_start start;
	pid_t pid = 0;
	int err;

	program_path(path, sizeof(path), program->command);
	start = (struct process_start){ .device = kmsg,
					.session = PROCESS_AS_SERVICE,
					.program = path,
					.argv = argv,
					.envp = envp,
					.dir = SOLIBRE_PATH_ROOT,
					.umask = SERVICE_UMASK,
					.uid = program->uid,
					.gid = program->gid };
	err = path_join(kmsg, sizeof(kmsg), SOLIBRE_PATH_VIRTUAL_DEVICES,
			KMSG_NAME);
	if (!err)
		err = process_spawn(&start, &pid);
	if (err) {
		console_say(&p->con, "cannot start %s: %s", program->text,
			    strerror(-err));
		display_start_failed(d);
		announce_failure(p);
		return;
	}
	display_started(d, which, (long)pid, now_ms);
}

/* R22: an end by a signal leaves a line in the kernel log; an exit none. */
static void log_signal(const struct display *d, pid_t pid, int signal)
{
	enum display_which which;
	char kmsg[PATH_BYTES];

	if (signal == 0 || !display_find(d, (long)pid, &which))
		return;
	if (path_join(kmsg, sizeof(kmsg), SOLIBRE_PATH_VIRTUAL_DEVICES,
		      KMSG_NAME))
		return;
	console_log(kmsg, "%s ended by signal %d", PROGRAMS[which].text,
		    signal);
}

bool display_step_ended(const struct pid1 *p, struct display *d, pid_t pid,
			int signal, long long now_ms)
{
	enum display_end end;

	log_signal(d, pid, signal);
	end = display_ended(d, (long)pid, now_ms);

	if (end == DISPLAY_FAILED)
		announce_failure(p);
	return end != DISPLAY_NOT_OURS;
}

void display_step_signal(struct display *d, enum display_which which)
{
	pid1_signal((pid_t)d->procs[which].pid, SIGTERM);
	display_signalled(d, which);
}

void display_step_end_leftovers(const struct pid1 *p, struct display *d,
				long long now_ms)
{
	static const uid_t DISPLAY_ONLY[] = { SOLIBRE_IDENTITY_DISPLAY_UID };
	static const uid_t ALL[] = { SOLIBRE_IDENTITY_DISPLAY_UID,
				     SOLIBRE_IDENTITY_DISPLAY_WORKER_UID,
				     SOLIBRE_IDENTITY_APP_UID };
	bool all = display_end_all(d);
	int remaining =
		all ? sweep_end_uids(ALL, ARRAY_SIZE(ALL)) :
		      sweep_end_uids(DISPLAY_ONLY, ARRAY_SIZE(DISPLAY_ONLY));

	if (display_leftovers(d, all, remaining, now_ms))
		console_say(&p->con,
			    "display processes remain after %d seconds",
			    DISPLAY_SWEEP_MS / MS_PER_SECOND);
}

void display_step_release(struct display *d, struct supervisor *sup)
{
	if (supervisor_release(sup, "tty1"))
		console_flush_input("tty1");
	display_released(d);
}
