#include <string.h>
#include <sys/mount.h>

#include <solibre/paths.h>

#include "../core/array.h"
#include "../sys/console.h"
#include "../sys/rootfs.h"
#include "early-boot-steps.h"
#include "edition-id.h"

#define NO_EXEC_SUID_DEV (MS_NOSUID | MS_NODEV | MS_NOEXEC)

struct kernel_mount {
	const char *fstype;
	const char *target;
	unsigned long flags;
};

/* Least privilege: none of these needs to run programs or hold devices,
 * except devtmpfs, which is where the devices are. */
static const struct kernel_mount KERNEL_MOUNTS[] = {
	{ "devtmpfs", SOLIBRE_PATH_VIRTUAL_DEVICES, MS_NOSUID | MS_NOEXEC },
	{ "proc", SOLIBRE_PATH_VIRTUAL_PROCESSES, NO_EXEC_SUID_DEV },
	{ "sysfs", SOLIBRE_PATH_VIRTUAL_KERNEL, NO_EXEC_SUID_DEV },
};

void boot_mount_kernel_filesystems(struct boot *b)
{
	for (size_t i = 0; i < ARRAY_SIZE(KERNEL_MOUNTS); i++) {
		const struct kernel_mount *m = &KERNEL_MOUNTS[i];
		int err = rootfs_mount(m->fstype, m->target, m->fstype,
				       m->flags, NULL);

		if (err)
			pid1_fail(&b->pid1, "cannot mount %s at %s: %s",
				  m->fstype, m->target, strerror(-err));
	}
	console_open_active(&b->pid1.con);
}

void boot_read_edition(struct boot *b)
{
	edition_id_read(&b->pid1, b->edition, sizeof(b->edition));
	console_say(&b->pid1.con, "early boot for edition %s", b->edition);
}

typedef void (*boot_step)(struct boot *);

static const boot_step STEPS[] = {
	boot_mount_kernel_filesystems,
	boot_read_edition,
};

void boot_run(struct boot *b)
{
	for (size_t i = 0; i < ARRAY_SIZE(STEPS); i++)
		STEPS[i](b);
	pid1_finish(&b->pid1);
}
