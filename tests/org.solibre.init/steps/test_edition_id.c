/* Covers: filesystem-hierarchy R22, R32 */
/* Covers: test-scaffolding R27 */
#include <errno.h>

#include <solibre/paths.h>

#include "../../../src/org.solibre.init/steps/edition-id.h"
#include "../../support/check.h"
#include "../fakes/fakes.h"

#define CMDLINE_FILE SOLIBRE_PATH_VIRTUAL_PROCESSES "/cmdline"

static struct pid1 pid1;
static char id[16];

static void read_edition(void *unused)
{
	(void)unused;
	edition_id_read(&pid1, id, sizeof(id));
}

static void with_cmdline(const char *content)
{
	fake_reset();
	memset(id, 0, sizeof(id));
	fake.files[0] =
		(struct fake_file){ CMDLINE_FILE, content, 0, { NULL } };
}

static void reads_the_last_edition_word(void)
{
	with_cmdline("console=ttyS0 solibre.edition=x solibre.edition=dev\n");

	CHECK(!fake_boot_fails(read_edition, NULL));
	CHECK_STR(id, "dev");
}

static void fails_without_an_edition_word(void)
{
	with_cmdline("console=ttyS0\n");

	CHECK(fake_boot_fails(read_edition, NULL));
	CHECK_STR(fake.message,
		  "no solibre.edition= on the kernel command line");
}

static void fails_on_an_edition_id_that_breaks_the_rule(void)
{
	with_cmdline("solibre.edition=Bad\n");

	CHECK(fake_boot_fails(read_edition, NULL));
	CHECK_STR(fake.message, "invalid edition id 'Bad'");
}

static void fails_when_the_command_line_cannot_be_read(void)
{
	with_cmdline(NULL);
	fake.files[0].err = -EIO;

	CHECK(fake_boot_fails(read_edition, NULL));
	CHECK_STR(fake.message, "cannot read " CMDLINE_FILE ": "
				"Input/output error");
}

static void fails_when_the_command_line_is_missing(void)
{
	fake_reset();

	CHECK(fake_boot_fails(read_edition, NULL));
	CHECK_STR(fake.message, "cannot read " CMDLINE_FILE ": "
				"No such file or directory");
}

static void fails_without_an_edition_word_on_an_empty_command_line(void)
{
	with_cmdline("");

	CHECK(fake_boot_fails(read_edition, NULL));
	CHECK_STR(fake.message,
		  "no solibre.edition= on the kernel command line");
}

int main(void)
{
	reads_the_last_edition_word();
	fails_without_an_edition_word();
	fails_on_an_edition_id_that_breaks_the_rule();
	fails_when_the_command_line_cannot_be_read();
	fails_when_the_command_line_is_missing();
	fails_without_an_edition_word_on_an_empty_command_line();
	return check_status();
}
