/*
 * The edition init, /system/current/commands/org.solibre.init/init. The
 * sequence is in steps/edition-init-steps.c; this only wires up the process.
 */
#include "core/cmdline.h"
#include "steps/edition-init-steps.h"
#include "sys/console.h"

int main(int argc, char **argv)
{
	struct session s = { 0 };

	console_init(&s.pid1.con);
	console_open_active(&s.pid1.con);
	s.pid1.poweroff = cmdline_args_poweroff(argc, argv);
	session_run(&s);
}
