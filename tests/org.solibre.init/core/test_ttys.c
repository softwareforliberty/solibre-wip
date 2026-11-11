/* Covers: console-shell R27, R28 */
#include "../../support/check.h"
#include "../../../src/org.solibre.init/core/ttys.h"

static void shell_name_maps_only_tty0(void)
{
	CHECK_STR(ttys_shell_name("tty0"), "tty1");
	CHECK_STR(ttys_shell_name("tty1"), "tty1");
	CHECK_STR(ttys_shell_name("tty00"), "tty00");
	CHECK_STR(ttys_shell_name("ttyS0"), "ttyS0");
}

static void term_is_linux_for_tty_and_digits(void)
{
	CHECK_STR(ttys_term("tty0"), "linux");
	CHECK_STR(ttys_term("tty1"), "linux");
	CHECK_STR(ttys_term("tty19"), "linux");
}

static void term_is_vt100_for_anything_else(void)
{
	CHECK_STR(ttys_term("tty"), "vt100");
	CHECK_STR(ttys_term("ttyS0"), "vt100");
	CHECK_STR(ttys_term("tty1x"), "vt100");
	CHECK_STR(ttys_term("hvc0"), "vt100");
	CHECK_STR(ttys_term(""), "vt100");
	/* The characters either side of the digits '0' and '9'. */
	CHECK_STR(ttys_term("tty/"), "vt100");
	CHECK_STR(ttys_term("tty:"), "vt100");
}

int main(void)
{
	shell_name_maps_only_tty0();
	term_is_linux_for_tty_and_digits();
	term_is_vt100_for_anything_else();
	return check_status();
}
