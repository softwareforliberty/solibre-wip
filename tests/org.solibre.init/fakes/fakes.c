#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <solibre/paths.h>

#include "../../../src/org.solibre.init/core/path.h"
#include "../../../src/org.solibre.init/sys/blockdev.h"
#include "../../../src/org.solibre.init/sys/console.h"
#include "../../../src/org.solibre.init/sys/efi.h"
#include "../../../src/org.solibre.init/sys/events.h"
#include "../../../src/org.solibre.init/sys/files.h"
#include "../../../src/org.solibre.init/sys/owners.h"
#include "../../../src/org.solibre.init/sys/pid1.h"
#include "../../../src/org.solibre.init/sys/process.h"
#include "../../../src/org.solibre.init/sys/rootfs.h"
#include "../../../src/org.solibre.init/sys/sweep.h"
#include "fakes.h"

struct fake fake;

#define MAIN_NAME SOLIBRE_MAIN_PARTNAME

void fake_reset(void)
{
	memset(&fake, 0, sizeof(fake));
	fake.next_pid = FAKE_FIRST_PID;
}

bool fake_boot_fails(void (*fn)(void *), void *arg)
{
	if (setjmp(fake.failed))
		return true;
	fn(arg);
	return false;
}

static const struct fake_file *file_at(const char *path)
{
	for (size_t i = 0; i < FAKE_FILES; i++) {
		if (fake.files[i].path && !strcmp(fake.files[i].path, path))
			return &fake.files[i];
	}
	return NULL;
}

/* Appends a line, the prefix then the text, to fake.events. */
static void event_v(const char *prefix, const char *fmt, va_list args)
	__attribute__((format(__printf__, 2, 0)));

static void event_v(const char *prefix, const char *fmt, va_list args)
{
	size_t used = strlen(fake.events);
	char text[512];
	int len;

	/* Flawfinder: ignore */
	vsnprintf(text, sizeof(text), fmt, args);
	len = snprintf(fake.events + used, sizeof(fake.events) - used, "%s%s\n",
		       prefix, text);
	if (len < 0 || (size_t)len >= sizeof(fake.events) - used)
		fake.events_full = true;
}

static void event(const char *fmt, ...)
	__attribute__((format(__printf__, 1, 2)));

static void event(const char *fmt, ...)
{
	va_list args;

	va_start(args, fmt);
	event_v("", fmt, args);
	va_end(args);
}

/* Appends a line to fake.calls and to fake.events. */
static void record(const char *fmt, ...)
	__attribute__((format(__printf__, 1, 2)));

static void record(const char *fmt, ...)
{
	size_t used = strlen(fake.calls);
	va_list args;
	va_list again;

	va_start(args, fmt);
	va_copy(again, args);
	/* Flawfinder: ignore */
	vsnprintf(fake.calls + used, sizeof(fake.calls) - used, fmt, args);
	va_end(args);
	strncat(fake.calls, "\n", sizeof(fake.calls) - strlen(fake.calls) - 1);
	event_v("", fmt, again);
	va_end(again);
}

int console_device(char *out, size_t size, const char *name)
{
	if (fake.device_err)
		return fake.device_err;
	return path_join(out, size, SOLIBRE_PATH_VIRTUAL_DEVICES, name);
}

void console_open_active(struct console *con)
{
	(void)con;
	record("open-consoles");
}

void console_say(const struct console *con, const char *fmt, ...)
{
	size_t used = strlen(fake.said);
	va_list args;
	va_list again;

	(void)con;
	va_start(args, fmt);
	va_copy(again, args);
	/* Flawfinder: ignore */
	vsnprintf(fake.said + used, sizeof(fake.said) - used, fmt, args);
	va_end(args);
	event_v("say ", fmt, again);
	va_end(again);
	strncat(fake.said, "\n", sizeof(fake.said) - strlen(fake.said) - 1);
}

void console_log(const char *kmsg, const char *fmt, ...)
{
	size_t used = strlen(fake.logged);
	va_list args;

	used += (size_t)snprintf(fake.logged + used, sizeof(fake.logged) - used,
				 "%s ", kmsg);
	if (used >= sizeof(fake.logged))
		return;
	va_start(args, fmt);
	/* Flawfinder: ignore */
	vsnprintf(fake.logged + used, sizeof(fake.logged) - used, fmt, args);
	va_end(args);
	strncat(fake.logged, "\n",
		sizeof(fake.logged) - strlen(fake.logged) - 1);
}

void pid1_fail(const struct pid1 *p, const char *fmt, ...)
{
	va_list args;

	(void)p;
	va_start(args, fmt);
	/* Flawfinder: ignore */
	vsnprintf(fake.message, sizeof(fake.message), fmt, args);
	va_end(args);
	longjmp(fake.failed, 1);
}

void pid1_finish(const struct pid1 *p)
{
	(void)p;
	fake.finished++;
	longjmp(fake.failed, 1);
}

int pid1_signal_others(int sig)
{
	record("signal-others %d", sig);
	return 0;
}

int pid1_signal(pid_t pid, int sig)
{
	record("signal %d %d", (int)pid, sig);
	return 0;
}

int sweep_end_uids(const uid_t *uids, size_t n)
{
	char list[64] = "";

	for (size_t i = 0; i < n; i++) {
		size_t used = strlen(list);

		/* Flawfinder: ignore */
		snprintf(list + used, sizeof(list) - used, " %u",
			 (unsigned)uids[i]);
	}
	record("end-uids%s", list);
	return fake.remaining[fake.end_rounds++ % FAKE_SCRIPT];
}

int pid1_disable_cad(void)
{
	record("disable-cad");
	return fake.cad_err;
}

void console_flush_input(const char *name)
{
	record("flush-input %s", name);
}

int pid1_power(int command)
{
	record("power %#x", (unsigned int)command);
	return fake.power_err;
}

int pid1_console_level(int level)
{
	record("console-level %d", level);
	return fake.level_err;
}

void pid1_idle(void)
{
	record("idle");
	longjmp(fake.failed, 1);
}

int pid1_uname(struct utsname *u)
{
	if (fake.uname_err)
		return fake.uname_err;
	snprintf(u->release, sizeof(u->release), "7.3.3");
	snprintf(u->machine, sizeof(u->machine), "x86_64");
	return 0;
}

int files_probe_create(const char *dir, const char *name)
{
	(void)dir;
	(void)name;
	return fake.probe_err;
}

long files_read(const char *path, char *buf, size_t size)
{
	const struct fake_file *f = file_at(path);

	event("read %s", path);
	if (!f)
		return -ENOENT;
	if (!f->content)
		return f->err;
	snprintf(buf, size, "%s", f->content);
	return (long)strlen(buf);
}

int files_names(const char *path, char *pool, size_t pool_size,
		const char **names, size_t cap, size_t *n)
{
	const struct fake_file *f = file_at(path);
	size_t used = 0;

	event("list %s", path);
	*n = 0;
	if (!f)
		return -ENOENT;
	if (f->err)
		return f->err;
	for (size_t i = 0; i < FAKE_NAMES && f->names[i]; i++) {
		size_t len = strlen(f->names[i]) + 1;

		if (*n == cap)
			return -E2BIG;
		if (len > pool_size - used)
			return -ENOSPC;
		memcpy(pool + used, f->names[i], len);
		names[(*n)++] = pool + used;
		used += len;
	}
	return 0;
}

int files_stat(const char *path)
{
	const struct fake_file *f = file_at(path);

	if (!f)
		return -ENOENT;
	return f->content ? 0 : f->err;
}

int rootfs_mkdir_parents(const char *path, mode_t mode)
{
	record("mkdir %s %#o", path, (unsigned int)mode);
	if (fake.fail_mkdir_at && !strcmp(path, fake.fail_mkdir_at))
		return fake.mkdir_err;
	return 0;
}

int rootfs_move_mount(const char *from, const char *to)
{
	record("move %s %s", from, to);
	if (fake.fail_move_at && !strcmp(from, fake.fail_move_at))
		return fake.move_err;
	return 0;
}

int owners_give(const char *path, uid_t uid, gid_t gid, mode_t mode)
{
	record("give %s uid=%u gid=%u %#o", path, (unsigned int)uid,
	       (unsigned int)gid, (unsigned int)mode);
	if (fake.fail_give_at && !strcmp(path, fake.fail_give_at))
		return fake.give_err;
	return 0;
}

int owners_make_folder(const char *path, uid_t uid, gid_t gid, mode_t mode)
{
	record("make-folder %s uid=%u gid=%u %#o", path, (unsigned int)uid,
	       (unsigned int)gid, (unsigned int)mode);
	return fake.folder_err;
}

int owners_ensure_folder(const char *path, uid_t uid, gid_t gid, mode_t mode)
{
	record("ensure-folder %s uid=%u gid=%u %#o", path, (unsigned int)uid,
	       (unsigned int)gid, (unsigned int)mode);
	if (fake.fail_ensure_at && !strcmp(path, fake.fail_ensure_at))
		return fake.ensure_err;
	return 0;
}

int rootfs_delete_initramfs(char *failed, size_t size)
{
	record("delete");
	snprintf(failed, size, "%s",
		 fake.delete_failed ? fake.delete_failed : "");
	return fake.delete_err;
}

int rootfs_switch_to(const char *newroot)
{
	record("switch %s", newroot);
	return fake.switch_err;
}

int pid1_exec(const char *path, char *const argv[])
{
	char args[128] = "";

	for (size_t i = 0; argv[i]; i++) {
		size_t used = strlen(args);

		snprintf(args + used, sizeof(args) - used, " %s", argv[i]);
	}
	record("exec %s%s", path, args);
	return fake.exec_err;
}

int rootfs_mount(const char *source, const char *target, const char *fstype,
		 unsigned long flags, const char *data)
{
	record("mount %s %s %s %#lx %s", source, target, fstype, flags,
	       data ? data : "-");
	if (fake.fail_mount_at && !strcmp(target, fake.fail_mount_at))
		return fake.mount_err;
	return 0;
}

enum efi_result efi_loader_entry(char *out, size_t size, int *err)
{
	snprintf(out, size, "dev.efi");
	*err = fake.efi_err;
	return fake.efi;
}

int efi_vars_dir(char *out, size_t size)
{
	if (fake.efi_vars_err)
		return fake.efi_vars_err;
	return path_join(out, size, SOLIBRE_PATH_VIRTUAL_KERNEL, EFI_VARS_NAME);
}

void pid1_sleep_ms(unsigned int ms)
{
	fake.slept_ms += ms;
}

int blockdev_scan(struct part *v, size_t cap, size_t *n, char *failed,
		  size_t size)
{
	size_t scan = fake.scans++;
	bool main_hidden = scan < fake.scans_until_main;
	size_t count = 0;

	*n = 0;
	if (fake.scan_err && scan >= fake.scan_err_from) {
		snprintf(failed, size, "%s",
			 fake.scan_failed ? fake.scan_failed : "");
		return fake.scan_err;
	}
	for (size_t i = 0; i < fake.part_count && count < cap; i++) {
		if (main_hidden && !strcmp(fake.parts[i].name, MAIN_NAME))
			continue;
		v[count++] = fake.parts[i];
	}
	*n = count;
	return 0;
}

/* Appends the words of a NULL-ended vector, space-separated, to text. */
static void join_vector(char *text, size_t size, char *const *vector)
{
	for (size_t i = 0; vector[i]; i++) {
		size_t used = strlen(text);

		snprintf(text + used, size - used, "%s%s", i ? " " : "",
			 vector[i]);
	}
}

int process_spawn(const struct process_start *start, pid_t *pid)
{
	char line[1536] = "";
	int err = fake.spawn_err[fake.spawns++ % FAKE_SCRIPT];

	snprintf(line, sizeof(line), "%s %s ", start->device, start->program);
	join_vector(line, sizeof(line), start->argv);
	strncat(line, " | ", sizeof(line) - strlen(line) - 1);
	join_vector(line, sizeof(line), start->envp);
	record("spawn %s %s %#o uid=%u gid=%u %s", line, start->dir,
	       (unsigned int)start->umask, (unsigned int)start->uid,
	       (unsigned int)start->gid,
	       start->session == PROCESS_ON_TERMINAL ? "terminal" : "service");
	if (err)
		return err;
	*pid = fake.next_pid++;
	return 0;
}

int process_reap(pid_t *pid)
{
	if (fake.reaped_pos < fake.reaped_len &&
	    fake.now_ms >= fake.reaped_at_ms[fake.reaped_pos]) {
		*pid = fake.reaped[fake.reaped_pos++];
		record("reap %d", (int)*pid);
		return 1;
	}
	record(fake.reap_echild ? "reap echild" : "reap none");
	return fake.reap_echild ? -ECHILD : 0;
}

int process_reap_signal(pid_t *pid, int *signal)
{
	size_t at = fake.reaped_pos;
	int got = process_reap(pid);

	*signal = got == 1 ? fake.reaped_signal[at] : 0;
	return got;
}

int events_setup(const int *signals, size_t n)
{
	char line[128] = "events-setup";

	for (size_t i = 0; i < n; i++) {
		size_t used = strlen(line);

		snprintf(line + used, sizeof(line) - used, " %d", signals[i]);
	}
	record("%s", line);
	return fake.events_err;
}

/* Returns the next scripted event if it falls within the timeout. */
static bool scripted_event(long long timeout_ms, struct event *ev)
{
	const struct fake_event *next = &fake.script[fake.script_pos];

	if (fake.script_pos >= fake.script_len)
		return false;
	if (timeout_ms >= 0 && fake.now_ms + timeout_ms < next->at_ms)
		return false;
	if (next->at_ms > fake.now_ms)
		fake.now_ms = next->at_ms;
	ev->kind = next->kind;
	ev->signal = next->signal;
	fake.script_pos++;
	return true;
}

int events_wait(long long timeout_ms, struct event *ev)
{
	record("wait %lld", timeout_ms);
	ev->signal = 0;
	if (fake.wait_err) {
		int err = fake.wait_err;

		fake.wait_err = 0;
		return err;
	}
	if (scripted_event(timeout_ms, ev))
		return 0;
	if (timeout_ms < 0) {
		record("idle");
		longjmp(fake.failed, 1);
	}
	fake.now_ms += timeout_ms;
	ev->kind = EVENT_TIMEOUT;
	return 0;
}

long long events_now_ms(void)
{
	return fake.now_ms;
}
