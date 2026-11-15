#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/reboot.h>

#include <solibre/paths.h>

#include "../core/array.h"
#include "../core/services.h"
#include "../core/supervisor.h"
#include "../core/ttys.h"
#include "../sys/console.h"
#include "../sys/events.h"
#include "../sys/pid1.h"
#include "../sys/process.h"
#include "../sys/rootfs.h"
#include "console-shells.h"
#include "services.h"

#define PATH_BYTES 128 // a bundle or the temp folder
#define FILE_BYTES 256 // a file in a bundle
#define VAR_BYTES 272  // NAME= and a file
#define ENV_BYTES 1024 // the longest variable, PATH
#define ENV_COUNT 5
#define ARG_COUNT 3
#define TEMP_MODE 0700
#define SHELL_UMASK 022
/* The shells run as root until the accounts work gives them users. */
#define SHELL_UID 0
#define SHELL_GID 0
#define GRACE_MS 3000	// R33: how long the other processes get to end
#define CONSOLE_LEVEL 4 // R42: only errors and worse break into a shell

/* One shutdown request: a row of the spec's Shutdown table. */
struct shutdown_row {
	int signal;
	const char *message;
	int command; // for reboot(2)
};

static const struct shutdown_row SHUTDOWN[] = {
	{ SIGUSR2, "powering off", RB_POWER_OFF },
	{ SIGTERM, "rebooting", RB_AUTOBOOT },
	{ SIGUSR1, "halting", RB_HALT_SYSTEM },
};

/* The command bundles on the shell's PATH, in order. */
static const char *const PATH_BUNDLES[] = { SOLIBRE_SHELL_PATH_BUNDLES };

/* The supervisor holds a slot, and its name, for every console. */
typedef char
	supervisor_holds_every_console[CONSOLE_MAX <= SUPERVISOR_MAX ? 1 : -1];
typedef char supervisor_holds_every_name
	[CONSOLE_NAME_BYTES <= SUPERVISOR_NAME_BYTES ? 1 : -1];

static void temp_folder(char *out, size_t size)
{
	const char *const format =
		SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE_BUNDLE_FMT;

	/* The format is a literal from paths.h. */
	snprintf(out, size, format, SOLIBRE_BASH_BUNDLE); // Flawfinder: ignore
}

void console_shells_prepare(const struct pid1 *p)
{
	int signals[ARRAY_SIZE(SHUTDOWN)];
	char dir[PATH_BYTES];
	int err;

	temp_folder(dir, sizeof(dir));
	err = rootfs_mkdir_parents(dir, TEMP_MODE);
	if (err)
		pid1_fail(p, "cannot create %s: %s", dir, strerror(-err));
	for (size_t i = 0; i < ARRAY_SIZE(SHUTDOWN); i++)
		signals[i] = SHUTDOWN[i].signal;
	err = events_setup(signals, ARRAY_SIZE(SHUTDOWN));
	if (err)
		pid1_fail(p, "cannot set up shutdown: %s", strerror(-err));
	err = pid1_console_level(CONSOLE_LEVEL);
	if (err)
		console_say(&p->con, "cannot lower the console log level: %s",
			    strerror(-err));
}

/* The shell's PATH: the bundles, colon-joined. */
static void shell_path(char *out, size_t size)
{
	size_t used = strlen("PATH=");

	memcpy(out, "PATH=", used + 1);
	for (size_t i = 0; i < ARRAY_SIZE(PATH_BUNDLES); i++) {
		int n = snprintf(out + used, size - used, "%s%s", i ? ":" : "",
				 PATH_BUNDLES[i]);

		if (n < 0 || (size_t)n >= size - used)
			break; // the buffer is full; the path ends short
		used += (size_t)n;
	}
}

/* The paths and variables of one shell, in buffers the caller owns. */
struct shell_spec {
	char tty[FILE_BYTES];
	char program[FILE_BYTES];
	char profile[FILE_BYTES];
	char path[ENV_BYTES];
	char shell[VAR_BYTES];
	char term[VAR_BYTES];
	char tmpdir[VAR_BYTES];
	char *argv[ARG_COUNT + 1];
	char *envp[ENV_COUNT + 1];
};

static void fill_files(struct shell_spec *spec)
{
	char bundle[PATH_BYTES];
	const char *const format =
		SOLIBRE_PATH_SYSTEM_CURRENT_COMMANDS_BUNDLE_FMT;

	/* The format is a literal from paths.h. */
	snprintf(bundle, sizeof(bundle), format, // Flawfinder: ignore
		 SOLIBRE_BASH_BUNDLE);
	snprintf(spec->program, sizeof(spec->program), "%s/%s", bundle,
		 SOLIBRE_BASH_COMMAND);
	snprintf(spec->profile, sizeof(spec->profile), "%s/%s", bundle,
		 SOLIBRE_BASH_PROFILE);
	spec->argv[0] = (char *)SOLIBRE_BASH_COMMAND;
	spec->argv[1] = (char *)"--rcfile";
	spec->argv[2] = spec->profile;
	spec->argv[3] = NULL;
}

static void fill_environment(struct shell_spec *spec, const char *console)
{
	char temp[PATH_BYTES];

	shell_path(spec->path, sizeof(spec->path));
	snprintf(spec->shell, sizeof(spec->shell), "SHELL=%s", spec->program);
	snprintf(spec->term, sizeof(spec->term), "TERM=%s", ttys_term(console));
	temp_folder(temp, sizeof(temp));
	snprintf(spec->tmpdir, sizeof(spec->tmpdir), "TMPDIR=%s", temp);
	size_t n = 0;

	spec->envp[n++] = spec->path;
	spec->envp[n++] = spec->shell;
	spec->envp[n++] = spec->term;
	spec->envp[n++] = spec->tmpdir;
	spec->envp[n++] = (char *)"HISTFILE=";
	spec->envp[n] = NULL;
}

/* Starts the shell of one console. Return: 0, or a negative errno. */
static int spawn_shell(const char *console, pid_t *pid)
{
	struct shell_spec spec;
	struct process_start start;
	int err = console_device(spec.tty, sizeof(spec.tty), console);

	if (err)
		return err;
	fill_files(&spec);
	fill_environment(&spec, console);
	start = (struct process_start){ .device = spec.tty,
					.session = PROCESS_ON_TERMINAL,
					.program = spec.program,
					.argv = spec.argv,
					.envp = spec.envp,
					.dir = SOLIBRE_PATH_ROOT,
					.umask = SHELL_UMASK,
					.uid = SHELL_UID,
					.gid = SHELL_GID };
	return process_spawn(&start, pid);
}

/* Starts the shell of one slot; a failure gives the console up (R29). */
static void start_slot(const struct pid1 *p, struct supervisor *sup,
		       size_t slot)
{
	const char *console = supervisor_name(sup, slot);
	pid_t pid = 0;
	int err = spawn_shell(console, &pid);

	if (err) {
		console_say(&p->con, "cannot start a shell on %s: %s", console,
			    strerror(-err));
		supervisor_failed(sup, slot);
		return;
	}
	supervisor_started(sup, slot, (long)pid, events_now_ms());
}

/*
 * Reaps every child that has ended: the services' processes are given to the
 * services, the shells among the rest are noted.
 */
static void reap_children(const struct pid1 *p, struct supervisor *sup,
			  struct services *svc)
{
	pid_t pid;
	int signal = 0;

	while (process_reap_signal(&pid, &signal) == 1) {
		if (!services_step_ended(p, svc, pid, signal, events_now_ms()))
			supervisor_ended(sup, (long)pid);
	}
}

/*
 * Carries out what the services supervisor decides until nothing is due.
 * Return: the wait until the next start, or -1.
 */
static long long run_services(const struct pid1 *p, struct supervisor *sup,
			      struct services *svc, const char *edition)
{
	for (;;) {
		size_t which = 0;
		long long wait_ms = -1;
		enum services_next what =
			services_next(svc, events_now_ms(), &which, &wait_ms);

		if (what == SERVICES_START)
			services_step_start(p, svc, which, events_now_ms(),
					    edition);
		else if (what == SERVICES_SIGNAL)
			services_step_signal(svc, which);
		else if (what == SERVICES_END_LEFTOVERS)
			services_step_end_leftovers(p, svc, events_now_ms());
		else if (what == SERVICES_RELEASE)
			services_step_release(svc, which, sup);
		else
			return wait_ms;
	}
}

/*
 * Reaps the other processes as they end, until none is left or GRACE_MS have
 * passed since @started_ms. Events that arrive meanwhile are taken and
 * dropped (R34).
 */
static void reap_until_none_left(long long started_ms)
{
	long long deadline = started_ms + GRACE_MS;
	struct event ev;
	pid_t pid;

	for (;;) {
		int got = process_reap(&pid);
		long long left = deadline - events_now_ms();

		if (got == -ECHILD)
			return;
		if (got == 1)
			continue;
		if (left <= 0 || events_wait(left, &ev) < 0)
			return;
	}
}

/*
 * Carries out a shutdown request (R33): the message, no more shells, TERM
 * and HUP to the rest, a grace period, KILL, then the machine.
 */
static void shut_down(const struct pid1 *p, struct supervisor *sup,
		      struct services *svc, const struct shutdown_row *row)
{
	console_say(&p->con, "%s", row->message);
	supervisor_stop(sup);
	services_stop(svc);
	pid1_signal_others(SIGTERM);
	pid1_signal_others(SIGHUP);
	reap_until_none_left(events_now_ms());
	pid1_signal_others(SIGKILL);
	pid1_power(row->command);
	pid1_idle();
}

/* A shutdown request starts the shutdown; any other signal is dropped. */
static void handle_signal(const struct pid1 *p, struct supervisor *sup,
			  struct services *svc, int sig)
{
	for (size_t i = 0; i < ARRAY_SIZE(SHUTDOWN); i++) {
		if (SHUTDOWN[i].signal == sig)
			shut_down(p, sup, svc, &SHUTDOWN[i]);
	}
}

/* R59: Ctrl-Alt-Del sends init SIGINT, which it ignores. */
static void disable_ctrl_alt_del(const struct pid1 *p)
{
	int err = pid1_disable_cad();

	if (err)
		console_say(&p->con, "cannot disable Ctrl-Alt-Del: %s",
			    strerror(-err));
}

/* Starts every shell that is due, and gives what the supervisor wants next,
 * with the wait it gives in @wait_ms. */
static enum supervisor_next start_due_shells(const struct pid1 *p,
					     struct supervisor *sup,
					     long long *wait_ms)
{
	size_t slot = 0;
	enum supervisor_next what =
		supervisor_next(sup, events_now_ms(), &slot, wait_ms);

	while (what == SUPERVISOR_START) {
		start_slot(p, sup, slot);
		what = supervisor_next(sup, events_now_ms(), &slot, wait_ms);
	}
	return what;
}

/* The shorter of two waits, a negative one being none. */
static long long shorter_wait(long long a, long long b)
{
	if (b >= 0 && (a < 0 || b < a))
		return b;
	return a;
}

void console_shells_supervise(const struct pid1 *p, const char *edition)
{
	struct supervisor sup;
	struct services svc;
	const char *names[CONSOLE_MAX];

	for (size_t i = 0; i < p->con.named; i++)
		names[i] = p->con.names[i];
	supervisor_init(&sup, names, p->con.named);
	supervisor_hold(&sup, "tty1"); // the display has tty1 until it fails
	services_step_init(&svc);
	disable_ctrl_alt_del(p);
	services_step_prepare(p, edition);
	for (;;) {
		long long wait_ms = -1;
		long long services_wait = run_services(p, &sup, &svc, edition);
		struct event ev;

		if (start_due_shells(p, &sup, &wait_ms) == SUPERVISOR_NONE_LEFT)
			pid1_fail(p,
				  "no shell could be started on any console");
		if (events_wait(shorter_wait(wait_ms, services_wait), &ev) < 0)
			continue;
		if (ev.kind == EVENT_CHILD)
			reap_children(p, &sup, &svc);
		else if (ev.kind == EVENT_SIGNAL)
			handle_signal(p, &sup, &svc, ev.signal);
	}
}
