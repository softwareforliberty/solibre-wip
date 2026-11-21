/* Covers: console-shell R27, R41; display-core R35; seat-helper-split R22 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <solibre/paths.h>

#include "../../../src/org.solibre.init/sys/console.h"
#include "../../support/check.h"
#include "pty.h"
#include "scratch.h"

#define LINE_BYTES 1024
#define LONG_NAME_31 "0123456789012345678901234567890"
#define LONG_NAME_32 "01234567890123456789012345678901"
#define DEV "/dev"

static char root[256];
static char active_file[300];

/* Writes the active file holding text and opens the consoles it names. */
static void open_from(struct console *con, const char *text)
{
	scratch_write_file(active_file, text);
	console_open_from(con, active_file, DEV);
}

/* Opens the consoles named by up to two words, as the active file holds them. */
static void open_names(struct console *con, const char *first,
		       const char *second)
{
	char text[PTY_PATH_BYTES * 2 + 4];

	snprintf(text, sizeof(text), "%s %s\n", first, second ? second : "");
	open_from(con, text);
}

/* Checks that the line init said reached the master. */
static void expect_line(const struct pty *p, const char *want)
{
	char got[LINE_BYTES];

	pty_line(p, got, sizeof(got));
	CHECK_STR(got, want);
}

static void say(const struct console *con, const char *label, const char *fmt,
		...) __attribute__((format(__printf__, 3, 4)));

static void say(const struct console *con, const char *label, const char *fmt,
		...)
{
	va_list args;

	va_start(args, fmt);
	console_vsay(con, label, fmt, args);
	va_end(args);
}

/* Two ptys and the consoles opened on them, in that order. */
static void open_two(struct console *con, struct pty *a, struct pty *b)
{
	pty_open(a);
	pty_open(b);
	console_init(con);
	open_names(con, pty_name(a), pty_name(b));
}

static void init_starts_on_fd_1_with_nothing_kept(void)
{
	struct console con;

	memset(&con, 0x7f, sizeof(con));
	console_init(&con);
	CHECK(con.count == 1);
	CHECK(con.fds[0] == 1);
	CHECK(con.paths[0][0] == '\0');
	CHECK(con.named == 0);
}

static void device_joins_the_name_onto_the_devices_folder(void)
{
	char out[64];

	CHECK(console_device(out, sizeof(out), "ttyS0") == 0);
	CHECK_STR(out, SOLIBRE_PATH_VIRTUAL_DEVICES "/ttyS0");
	CHECK(console_device(out, 8, "ttyS0") == -ENAMETOOLONG);
}

static void opens_the_listed_consoles_in_order_and_says_a_line_on_each(void)
{
	struct pty a, b;
	struct console con;

	open_two(&con, &a, &b);
	CHECK(con.count == 2);
	CHECK(con.named == 2);
	CHECK_STR(con.names[0], pty_name(&a));
	CHECK_STR(con.names[1], pty_name(&b));
	CHECK_STR(con.paths[0], a.path);
	CHECK_STR(con.paths[1], b.path);
	console_say(&con, "hello %d", 5);
	expect_line(&a, "init: hello 5\n");
	expect_line(&b, "init: hello 5\n");
	say(&con, "error: ", "bad %s", "thing");
	expect_line(&a, "init: error: bad thing\n");
	expect_line(&b, "init: error: bad thing\n");
	close(con.fds[0]);
	close(con.fds[1]);
	pty_close(&a);
	pty_close(&b);
}

static void keeps_a_name_that_does_not_open_but_opens_no_fd_for_it(void)
{
	struct pty a, b;
	struct console con;

	pty_open(&a);
	pty_open(&b);
	console_init(&con);
	{
		char text[3 * PTY_PATH_BYTES];

		snprintf(text, sizeof(text), "%s nosuch/tty %s\n", pty_name(&a),
			 pty_name(&b));
		open_from(&con, text);
	}
	CHECK(con.named == 3);
	CHECK_STR(con.names[1], "nosuch/tty");
	CHECK(con.count == 2);
	CHECK_STR(con.paths[0], a.path);
	CHECK_STR(con.paths[1], b.path);
	console_say(&con, "x");
	expect_line(&a, "init: x\n");
	expect_line(&b, "init: x\n");
	close(con.fds[0]);
	close(con.fds[1]);
	pty_close(&a);
	pty_close(&b);
}

static void keeps_the_starting_console_when_none_opens(void)
{
	struct console con;

	console_init(&con);
	open_from(&con, "nosuch/one nosuch/two\n");
	CHECK(con.count == 1);
	CHECK(con.fds[0] == 1);
	CHECK(con.named == 2);
	CHECK_STR(con.names[0], "nosuch/one");
}

static void
keeps_the_starting_console_and_no_names_when_the_file_is_missing(void)
{
	struct console con;
	char missing[300];

	console_init(&con);
	scratch_path_under(root, missing, sizeof(missing), "no-such-file");
	console_open_from(&con, missing, DEV);
	CHECK(con.count == 1);
	CHECK(con.fds[0] == 1);
	CHECK(con.named == 0);
}

static void keeps_a_name_of_31_bytes_and_skips_one_of_32_bytes(void)
{
	struct console con;

	console_init(&con);
	open_names(&con, LONG_NAME_31, LONG_NAME_32);
	CHECK(con.named == 1);
	CHECK_STR(con.names[0], LONG_NAME_31);
	open_names(&con, LONG_NAME_32, LONG_NAME_31);
	CHECK(con.named == 1);
	CHECK_STR(con.names[0], LONG_NAME_31);
}

static void a_skipped_name_before_a_console_does_not_shift_its_path(void)
{
	struct pty a, b;
	struct console con;
	char text[2 * PTY_PATH_BYTES + 40];

	pty_open(&a);
	pty_open(&b);
	console_init(&con);
	snprintf(text, sizeof(text), "%s %s %s\n", LONG_NAME_32, pty_name(&a),
		 pty_name(&b));
	open_from(&con, text);
	CHECK(con.named == 2);
	CHECK(con.count == 2);
	CHECK_STR(con.paths[0], a.path);
	CHECK_STR(con.paths[1], b.path);
	console_say(&con, "y");
	expect_line(&a, "init: y\n");
	expect_line(&b, "init: y\n");
	close(con.fds[0]);
	close(con.fds[1]);
	pty_close(&a);
	pty_close(&b);
}

static void a_skipped_name_still_counts_among_the_first_8(void)
{
	struct pty a, b;
	struct console con;
	char text[2 * PTY_PATH_BYTES + 100];

	pty_open(&a);
	pty_open(&b);
	console_init(&con);
	/* The long name, a, six that don't exist: b is the ninth word. */
	snprintf(text, sizeof(text), "%s %s n1 n2 n3 n4 n5 n6 %s\n",
		 LONG_NAME_32, pty_name(&a), pty_name(&b));
	open_from(&con, text);
	CHECK(con.named == 7);
	CHECK(con.count == 1);
	CHECK_STR(con.paths[0], a.path);
	console_say(&con, "z");
	expect_line(&a, "init: z\n");
	CHECK(pty_quiet(&b));
	close(con.fds[0]);
	pty_close(&a);
	pty_close(&b);
}

static void keeps_8_names_in_order_and_opens_two_of_nine(void)
{
	struct pty a, b, c;
	struct console con;
	char text[3 * PTY_PATH_BYTES + 60];

	pty_open(&a);
	pty_open(&b);
	pty_open(&c);
	console_init(&con);
	snprintf(text, sizeof(text), "%s n1 n2 n3 n4 n5 n6 %s %s\n",
		 pty_name(&a), pty_name(&b), pty_name(&c));
	open_from(&con, text);
	CHECK(con.named == 8);
	CHECK_STR(con.names[0], pty_name(&a));
	CHECK_STR(con.names[6], "n6");
	CHECK_STR(con.names[7], pty_name(&b));
	CHECK(con.count == 2);
	console_say(&con, "line");
	expect_line(&a, "init: line\n");
	expect_line(&b, "init: line\n");
	CHECK(pty_quiet(&c));
	close(con.fds[0]);
	close(con.fds[1]);
	pty_close(&a);
	pty_close(&b);
	pty_close(&c);
}

static void skips_a_name_whose_path_does_not_fit(void)
{
	struct console con;
	char devices[CONSOLE_PATH_BYTES + 8];

	memset(devices, 'd', sizeof(devices) - 1);
	devices[0] = '/';
	devices[sizeof(devices) - 1] = '\0';
	console_init(&con);
	scratch_write_file(active_file, "ttyS0\n");
	console_open_from(&con, active_file, devices);
	CHECK(con.named == 1);
	CHECK(con.count == 1);
	CHECK(con.fds[0] == 1);
}

static void
open_active_keeps_the_starting_console_without_the_kernels_file(void)
{
	struct console con;

	console_init(&con);
	console_open_active(&con);
	CHECK(con.count == 1);
	CHECK(con.named == 0);
}

static void cuts_a_long_message_to_the_line_buffer(void)
{
	struct pty a;
	struct console con;
	char long_text[700];
	char got[LINE_BYTES];

	pty_open(&a);
	console_init(&con);
	open_names(&con, pty_name(&a), NULL);
	memset(long_text, 'x', sizeof(long_text) - 1);
	long_text[sizeof(long_text) - 1] = '\0';
	console_say(&con, "%s", long_text);
	pty_line(&a, got, sizeof(got));
	/* "init: " + the 511 bytes the text buffer holds + the newline. */
	CHECK(strlen(got) == 6 + 511 + 1);
	CHECK(got[strlen(got) - 1] == '\n');
	close(con.fds[0]);
	pty_close(&a);
}

/*
 * A console whose terminal was hung up: its fd is the slave of a pty whose
 * master is closed, so writing it fails with EIO. Returns the console, with
 * that fd first and the second console's fd, on b, after it.
 */
static void hang_up_first(struct console *con, struct pty *dead,
			  struct pty *live)
{
	open_two(con, dead, live);
	CHECK(con->count == 2);
	pty_close(dead);
}

static void repeats_a_write_that_fails_with_eio_through_the_path(void)
{
	struct pty dead, live, spare;
	struct console con;

	hang_up_first(&con, &dead, &live);
	pty_open(&spare);
	/* The dead console's path now names a live terminal, as a reopen would. */
	snprintf(con.paths[0], sizeof(con.paths[0]), "%s", spare.path);
	console_say(&con, "after");
	expect_line(&spare, "init: after\n");
	expect_line(&live, "init: after\n");
	CHECK(pty_quiet(&spare));
	close(con.fds[0]);
	close(con.fds[1]);
	pty_close(&live);
	pty_close(&spare);
}

static void
skips_a_hung_up_console_with_no_path_and_still_writes_the_others(void)
{
	struct pty dead, live;
	struct console con;

	hang_up_first(&con, &dead, &live);
	con.paths[0][0] = '\0';
	console_say(&con, "only");
	expect_line(&live, "init: only\n");
	CHECK(pty_quiet(&live));
	close(con.fds[0]);
	close(con.fds[1]);
	pty_close(&live);
}

static void skips_a_hung_up_console_whose_path_does_not_open(void)
{
	struct pty dead, live;
	struct console con;

	hang_up_first(&con, &dead, &live);
	snprintf(con.paths[0], sizeof(con.paths[0]), "%s", "/dev/pts/none");
	console_say(&con, "next");
	expect_line(&live, "init: next\n");
	close(con.fds[0]);
	close(con.fds[1]);
	pty_close(&live);
}

static void does_not_repeat_a_write_that_fails_with_another_error(void)
{
	struct pty spare;
	struct console con;
	int read_only = open("/dev/null", O_RDONLY);

	pty_open(&spare);
	CHECK(read_only >= 0);
	console_init(&con);
	con.fds[0] = read_only;
	con.count = 1;
	snprintf(con.paths[0], sizeof(con.paths[0]), "%s", spare.path);
	console_say(&con, "nothing");
	CHECK(pty_quiet(&spare));
	close(read_only);
	pty_close(&spare);
}

static int saved_stdin;

/* Closes fd 0, so the next open gets it; restore_stdin() undoes it once
 * fd 0 is free again. */
static void free_fd_0(void)
{
	saved_stdin = fcntl(0, F_DUPFD, 3);
	CHECK(saved_stdin >= 3);
	close(0);
}

static void restore_stdin(void)
{
	CHECK(fcntl(saved_stdin, F_DUPFD, 0) == 0);
	close(saved_stdin);
}

static void opens_a_console_on_fd_0(void)
{
	struct pty a;
	struct console con;

	pty_open(&a);
	console_init(&con);
	free_fd_0();
	open_names(&con, pty_name(&a), NULL);
	CHECK(con.count == 1);
	CHECK(con.fds[0] == 0);
	close(con.fds[0]);
	restore_stdin();
	pty_close(&a);
}

static void reopens_a_hung_up_console_on_fd_0(void)
{
	struct pty dead, live, spare;
	struct console con;

	hang_up_first(&con, &dead, &live);
	pty_open(&spare);
	snprintf(con.paths[0], sizeof(con.paths[0]), "%s", spare.path);
	free_fd_0();
	console_say(&con, "again");
	restore_stdin();
	expect_line(&spare, "init: again\n");
	close(con.fds[0]);
	close(con.fds[1]);
	pty_close(&live);
	pty_close(&spare);
}

static void an_empty_file_names_no_console(void)
{
	struct console con;

	console_init(&con);
	con.named = 3;
	open_from(&con, "");
	CHECK(con.named == 0);
	CHECK(con.count == 1);
}

static void writes_only_to_the_first_count_descriptors(void)
{
	struct pty a, b;
	struct console con;

	open_two(&con, &a, &b);
	con.count = 1;
	console_say(&con, "one");
	expect_line(&a, "init: one\n");
	CHECK(pty_quiet(&b));
	close(con.fds[0]);
	close(con.fds[1]);
	pty_close(&a);
	pty_close(&b);
}

/* Whether the slave has input to read, waiting up to ms for it. */
static bool has_input(const struct pty *p, int ms)
{
	struct pollfd pfd = { .fd = p->slave, .events = POLLIN };

	return poll(&pfd, 1, ms) > 0;
}

static void flush_input_discards_what_was_typed_and_not_read(void)
{
	struct pty pty;

	pty_open(&pty);
	CHECK(write(pty.master, "abc", 3) == 3);
	CHECK(has_input(&pty, PTY_WAIT_MS));

	console_flush_input_from(DEV, pty_name(&pty));

	CHECK(!has_input(&pty, 0));
	pty_close(&pty);
}

static void flush_input_leaves_input_typed_afterwards(void)
{
	struct pty pty;

	pty_open(&pty);
	console_flush_input_from(DEV, pty_name(&pty));
	CHECK(write(pty.master, "x", 1) == 1);

	CHECK(has_input(&pty, PTY_WAIT_MS));
	pty_close(&pty);
}

/* The descriptor the console opens is closed, whatever its number: with
 * descriptor 0 free, it is the one opened, and must be closed again. */
static int standard_input;
static int restored_input;

static void flush_input_closes_its_descriptor_when_it_is_zero(void)
{
	standard_input = dup(0);
	if (standard_input < 0) {
		CHECK(standard_input >= 0);
		return;
	}
	close(0);
	console_flush_input_from(DEV, "null");
	CHECK(fcntl(0, F_GETFD) < 0);
	restored_input = dup2(standard_input, 0);
	CHECK(restored_input == 0);
	close(standard_input);
}

static void flush_input_skips_a_console_that_does_not_open(void)
{
	console_flush_input_from(DEV, "no-such-console");
	console_flush_input("no-such-console");
	console_flush_input_from(DEV, "null"); /* opens, but is no terminal */
}

/* The whole of the file at path, up to size bytes, as a string. */
static void read_all(const char *path, char *out, size_t size)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got = fd < 0 ? -1 : read(fd, out, size - 1);

	out[got < 0 ? 0 : got] = '\0';
	if (fd >= 0)
		close(fd);
}

static void log_writes_one_init_line_to_the_kernel_log(void)
{
	char kmsg[300];
	char got[LINE_BYTES];

	scratch_path_under(root, kmsg, sizeof(kmsg), "kmsg");
	scratch_write_file(kmsg, "");

	console_log(kmsg, "the device helper ended by signal %d", 9);

	read_all(kmsg, got, sizeof(got));
	CHECK_STR(got, "init: the device helper ended by signal 9\n");
}

static void log_cuts_a_long_line_and_still_ends_it_with_a_newline(void)
{
	char kmsg[300];
	char got[LINE_BYTES * 2];
	char text[LINE_BYTES];

	scratch_path_under(root, kmsg, sizeof(kmsg), "kmsg-long");
	scratch_write_file(kmsg, "");
	memset(text, 'x', sizeof(text) - 1);
	text[sizeof(text) - 1] = '\0';

	console_log(kmsg, "%s", text);

	read_all(kmsg, got, sizeof(got));
	CHECK(strncmp(got, "init: xxx", 9) == 0);
	CHECK(got[strlen(got) - 1] == '\n');
	CHECK(strlen(got) < LINE_BYTES);
}

static void log_skips_a_kernel_log_that_does_not_open(void)
{
	/* The lowest free descriptor, before and after: none is left open. */
	int before = open("/dev/null", O_RDONLY);
	int after;

	CHECK(before >= 0);
	close(before);
	console_log("/no/such/kmsg", "nothing to write to");
	after = open("/dev/null", O_RDONLY);
	CHECK(after == before);
	close(after);
}

int main(int argc, char **argv)
{
	scratch_enter(root, sizeof(root), "console", argc, argv);
	scratch_path_under(root, active_file, sizeof(active_file), "active");
	init_starts_on_fd_1_with_nothing_kept();
	device_joins_the_name_onto_the_devices_folder();
	opens_the_listed_consoles_in_order_and_says_a_line_on_each();
	keeps_a_name_that_does_not_open_but_opens_no_fd_for_it();
	keeps_the_starting_console_when_none_opens();
	keeps_the_starting_console_and_no_names_when_the_file_is_missing();
	keeps_a_name_of_31_bytes_and_skips_one_of_32_bytes();
	a_skipped_name_before_a_console_does_not_shift_its_path();
	a_skipped_name_still_counts_among_the_first_8();
	keeps_8_names_in_order_and_opens_two_of_nine();
	skips_a_name_whose_path_does_not_fit();
	open_active_keeps_the_starting_console_without_the_kernels_file();
	cuts_a_long_message_to_the_line_buffer();
	repeats_a_write_that_fails_with_eio_through_the_path();
	skips_a_hung_up_console_with_no_path_and_still_writes_the_others();
	skips_a_hung_up_console_whose_path_does_not_open();
	does_not_repeat_a_write_that_fails_with_another_error();
	opens_a_console_on_fd_0();
	reopens_a_hung_up_console_on_fd_0();
	an_empty_file_names_no_console();
	writes_only_to_the_first_count_descriptors();
	flush_input_discards_what_was_typed_and_not_read();
	flush_input_leaves_input_typed_afterwards();
	flush_input_closes_its_descriptor_when_it_is_zero();
	flush_input_skips_a_console_that_does_not_open();
	log_writes_one_init_line_to_the_kernel_log();
	log_cuts_a_long_line_and_still_ends_it_with_a_newline();
	log_skips_a_kernel_log_that_does_not_open();
	return check_status();
}
