/*
 * The early-boot stage, /init in the initramfs. The sequence is in
 * steps/early-boot-steps.c; this only wires up the process.
 */
#include <solibre/paths.h>

#include "core/cmdline.h"
#include "steps/early-boot-steps.h"
#include "sys/console.h"

int main(int argc, char **argv)
{
	struct boot b = { .argv = argv, .staging = SOLIBRE_PATH_VOLUMES };

	console_init(&b.pid1.con);
	b.pid1.poweroff = cmdline_args_poweroff(argc, argv);
	boot_run(&b);
}
