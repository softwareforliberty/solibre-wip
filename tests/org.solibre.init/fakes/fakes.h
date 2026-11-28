/*
 * Fake sys/ edges for the step tests. Each fake returns what the test
 * scripted in `fake` and records what the steps did, so a step runs without
 * Linux. pid1_fail records its message and longjmps back to the test.
 */
#ifndef FAKES_FAKES_H
#define FAKES_FAKES_H

#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>

#include "../../../src/org.solibre.init/core/partitions.h"
#include "../../../src/org.solibre.init/sys/efi.h"
#include "../../../src/org.solibre.init/sys/events.h"

#define FAKE_FILES 8
#define FAKE_NAMES 40
#define FAKE_SCRIPT 16 // events, spawn results and reaped pids a test scripts
#define FAKE_FIRST_PID 100

/* One event events_wait() returns, at a time on the fake clock. */
struct fake_event {
	long long at_ms;
	enum event_kind kind;
	int signal;
};

struct fake_file {
	const char *path;
	const char *content; // NULL: reading the file fails with err
	int err;	     // a negative errno, for reading or listing
	const char *names[FAKE_NAMES]; // a folder's entries
};

/* What the fake edges return and record. Zero means success. */
struct fake {
	struct fake_file files[FAKE_FILES];

	struct part parts[8]; // what blockdev_scan finds
	size_t part_count;
	size_t scans_until_main; // scans that don't find the main partition
	const char *scan_failed; // the folder blockdev_scan names on a failure
	int scan_err;		 // what blockdev_scan returns, negative or 0
	size_t scan_err_from;	 // the first scan, counting from 0, that does
	enum efi_result efi;	 // what efi_loader_entry returns
	int efi_err;		 // the errno it reports, negative
	int efi_vars_err;	 // what efi_vars_dir returns, negative or 0
	int probe_err; // what files_probe_create returns, negative or 0
	int uname_err; // what pid1_uname returns, negative or 0
	const char *fail_mkdir_at; // folder whose creation fails with mkdir_err
	int mkdir_err;
	const char *fail_move_at; // source whose move fails with move_err
	int move_err;
	const char *delete_failed; // the path rootfs_delete_initramfs names
	int delete_err;
	int switch_err;
	int exec_err; // what pid1_exec returns: it only returns on failure
	const char *fail_mount_at; // target whose mount fails with mount_err
	int mount_err;		   // a negative errno
	const char
		*fail_give_at; // folder whose owners_give fails with give_err
	int give_err;	       // a negative errno
	int folder_err;	       // what owners_make_folder returns, negative or 0
	const char *fail_ensure_at; // folder whose owners_ensure_folder fails
	int ensure_err;		    // with ensure_err, a negative errno

	long long now_ms; // the fake clock; events_wait() advances it
	struct fake_event script[FAKE_SCRIPT]; // what events_wait() returns
	size_t script_len;
	size_t script_pos;
	int spawn_err
		[FAKE_SCRIPT]; // per process_spawn call: 0 or a negative errno
	size_t spawns;	       // how many times process_spawn ran
	int next_pid;	       // the pid the next successful spawn gets
	int reaped[FAKE_SCRIPT]; // what process_reap() returns, in order
	long long reaped_at_ms[FAKE_SCRIPT]; // when each can first be reaped
	int reaped_signal[FAKE_SCRIPT];	     // the signal that ended each, or 0
	size_t reaped_len;
	size_t reaped_pos;
	bool reap_echild; // process_reap() gives -ECHILD once reaped is spent
	int events_err;	  // what events_setup returns, negative or 0
	int wait_err;	  // what the first events_wait returns, negative or 0
	int device_err;	  // what console_device returns, negative or 0
	int power_err;	  // what pid1_power returns, negative or 0
	int level_err;	  // what pid1_console_level returns, negative or 0
	int cad_err;	  // what pid1_disable_cad returns, negative or 0
	int remaining[FAKE_SCRIPT]; // per sweep_end_uids call: how many it left
	size_t end_rounds;	    // how many times sweep_end_uids ran

	size_t scans;	       // how many times blockdev_scan ran
	int finished;	       // how many times pid1_finish ran
	unsigned int slept_ms; // the total pid1_sleep_ms was asked for

	char message[512]; // the boot failure text
	char said[2048];   // console lines, each ending in a newline
	char logged[1024]; // kernel log lines: the device, a space, the text
	char calls[2048];  // one line per call that changes the system
	char events[4096]; // said, read, listed and called, in the order run
	bool events_full;  // an event didn't fit in events
	jmp_buf failed;
};

extern struct fake fake;

/* Clears everything the fakes returned or recorded. */
void fake_reset(void);

/*
 * Runs fn(arg), which is expected to end in a boot failure or in
 * pid1_finish, neither of which returns.
 * Return: true when it did. A boot failure leaves its text in fake.message
 * and pid1_finish counts in fake.finished.
 */
bool fake_boot_fails(void (*fn)(void *), void *arg);

#endif /* FAKES_FAKES_H */
