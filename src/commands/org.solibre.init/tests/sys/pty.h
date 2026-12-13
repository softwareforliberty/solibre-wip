/*
 * Helpers for the tests that need a terminal: a pseudo-terminal whose master
 * the test reads, and whose slave, raw and kept open, never lets it hang up.
 * Needs _GNU_SOURCE before the first include.
 */
#ifndef PTY_H
#define PTY_H

#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include "../../../../../tests/support/check.h"

#define PTY_PATH_BYTES 64
#define PTY_WAIT_MS 5000
#define PTY_QUIET_MS 150
#define PTY_DEV_PREFIX_BYTES 5 // "/dev/"

struct pty {
	int master;
	int slave;
	char path[PTY_PATH_BYTES]; // /dev/pts/<n>
};

static inline void pty_open(struct pty *p)
{
	struct termios tio;

	p->master = posix_openpt(O_RDWR | O_NOCTTY);
	CHECK(p->master >= 0);
	CHECK(!grantpt(p->master));
	CHECK(!unlockpt(p->master));
	CHECK(!ptsname_r(p->master, p->path, sizeof(p->path)));
	p->slave = open(p->path, O_RDWR | O_NOCTTY);
	CHECK(p->slave >= 0);
	CHECK(!tcgetattr(p->slave, &tio));
	cfmakeraw(&tio);
	CHECK(!tcsetattr(p->slave, TCSANOW, &tio));
}

static inline void pty_close(struct pty *p)
{
	if (p->master >= 0)
		close(p->master);
	close(p->slave);
	p->master = -1;
}

/* The name of the slave under the devices folder /dev: pts/<n>. */
static inline const char *pty_name(const struct pty *p)
{
	return p->path + PTY_DEV_PREFIX_BYTES;
}

/*
 * Reads from the master into out until it holds end or PTY_WAIT_MS passes
 * without more. out keeps the most recent output that fits, so a program
 * that writes much more than the buffer, as the coverage library does when
 * it can't merge a file, never leaves the master unread.
 */
static inline void pty_read_until(const struct pty *p, char *out, size_t size,
				  const char *end)
{
	size_t used = 0;
	struct pollfd pfd = { .fd = p->master, .events = POLLIN };

	out[0] = '\0';
	while (!strstr(out, end) && poll(&pfd, 1, PTY_WAIT_MS) > 0) {
		ssize_t got;

		if (used + 1 >= size) {
			size_t keep = size / 2;

			memmove(out, out + used - keep, keep);
			used = keep;
		}
		got = read(p->master, out + used, size - 1 - used);
		if (got <= 0)
			return;
		used += (size_t)got;
		out[used] = '\0';
	}
}

/* Reads from the master up to the end of a line. */
static inline void pty_line(const struct pty *p, char *out, size_t size)
{
	pty_read_until(p, out, size, "\n");
}

/* True when the master has nothing to read for a short while. */
static inline int pty_quiet(const struct pty *p)
{
	struct pollfd pfd = { .fd = p->master, .events = POLLIN };

	return poll(&pfd, 1, PTY_QUIET_MS) == 0;
}

#endif /* PTY_H */
