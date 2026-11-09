/*
 * Fake sys/ edges for the step tests. Each fake returns what the test
 * scripted in `fake` and records what the steps did, so a step runs without
 * Linux. pid1_fail records its message and longjmps back to the test.
 */
#ifndef FAKES_FAKES_H
#define FAKES_FAKES_H

#include <setjmp.h>
#include <stddef.h>

#include "../../../src/org.solibre.init/sys/efi.h"

#define FAKE_FILES 8

struct fake_file {
	const char *path;
	const char *content; // NULL: reading the file fails with err
	int err;             // a negative errno
};

/* What the fake edges return and record. Zero means success. */
struct fake {
	struct fake_file files[FAKE_FILES];

	enum efi_result efi;       // what efi_loader_entry returns
	int efi_err;               // the errno it reports, negative
	int efi_vars_err;          // what efi_vars_dir returns, negative or 0
	const char *fail_mount_at; // target whose mount fails with mount_err
	int mount_err;             // a negative errno

	char message[512]; // the boot failure text
	char said[2048];   // console lines, each ending in a newline
	char calls[2048];  // one line per call that changes the system
	jmp_buf failed;
};

extern struct fake fake;

/* Clears everything the fakes returned or recorded. */
void fake_reset(void);

/*
 * Runs fn(arg), which is expected to end in a boot failure.
 * Return: true when it did, with the text in fake.message.
 */
int fake_boot_fails(void (*fn)(void *), void *arg);

#endif /* FAKES_FAKES_H */
