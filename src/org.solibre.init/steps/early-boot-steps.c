#include <stdio.h>
#include <string.h>
#include <sys/mount.h>

#include <solibre/paths.h>

#include "../core/array.h"
#include "../core/partitions.h"
#include "../core/path.h"
#include "../sys/blockdev.h"
#include "../sys/console.h"
#include "../sys/efi.h"
#include "../sys/rootfs.h"
#include "early-boot-steps.h"
#include "edition-id.h"

#define NO_EXEC_SUID_DEV (MS_NOSUID | MS_NODEV | MS_NOEXEC)
#define ENTRY_BYTES 128 // a boot loader entry name
#define PATH_BYTES 256
#define PARTITIONS_MAX 32 // more partitions than a machine this boots has
#define PARTITIONS_LIST_BYTES 128
#define PARTITIONS_WAIT_MS 10000 // R24: how long to wait for the main one
#define PARTITIONS_POLL_MS 100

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

/* The efivarfs mount point, for the messages about mounting it. */
static const char *efivars_dir(const struct boot *b, char *dir, size_t size)
{
	if (efi_vars_dir(dir, size))
		pid1_fail(&b->pid1, "path too long: %s", EFI_VARS_NAME);
	return dir;
}

void boot_report_loader_entry(struct boot *b)
{
	char entry[ENTRY_BYTES];
	char dir[PATH_BYTES];
	int err = 0;

	switch (efi_loader_entry(entry, sizeof(entry), &err)) {
	case EFI_ENTRY:
		break;
	case EFI_MOUNT_FAILED:
		pid1_fail(&b->pid1, "cannot mount efivarfs at %s: %s",
			  efivars_dir(b, dir, sizeof(dir)), strerror(-err));
	case EFI_UNMOUNT_FAILED:
		pid1_fail(&b->pid1, "cannot unmount %s: %s",
			  efivars_dir(b, dir, sizeof(dir)), strerror(-err));
	case EFI_NOT_UEFI:
	case EFI_NO_ENTRY:
		snprintf(entry, sizeof(entry), "none");
		break;
	}
	console_say(&b->pid1.con, "boot loader entry: %s", entry);
}

/* Scans the block devices, failing the boot when the scan does. */
static size_t scan_partitions(const struct boot *b, struct part *v)
{
	char dir[PATH_BYTES];
	size_t n = 0;
	int err;

	err = blockdev_scan(v, PARTITIONS_MAX, &n);
	if (err) {
		if (path_join(dir, sizeof(dir), SOLIBRE_PATH_VIRTUAL_KERNEL,
			      BLOCKDEV_NAME))
			pid1_fail(&b->pid1, "path too long: %s", BLOCKDEV_NAME);
		pid1_fail(&b->pid1, "cannot read %s: %s", dir, strerror(-err));
	}
	return n;
}

/* Copies the device of the partition called name, or fails the boot. */
static void find_partition(const struct boot *b, const struct part *v,
			   size_t n, const char *name, char *dev)
{
	char devices[PARTITIONS_LIST_BYTES];
	size_t index = 0;

	switch (partitions_find(v, n, name, &index)) {
	case PART_FOUND:
		snprintf(dev, PART_DEV_BYTES, "%s", v[index].dev);
		return;
	case PART_DUPLICATE:
		partitions_list(v, n, name, devices, sizeof(devices));
		pid1_fail(&b->pid1, "more than one %s partition: %s", name,
			  devices);
	case PART_MISSING:
		break;
	}
	pid1_fail(&b->pid1, "partition %s not found", name);
}

void boot_partitions(struct boot *b)
{
	struct part v[PARTITIONS_MAX];
	size_t index;
	size_t n = scan_partitions(b, v);

	for (unsigned int waited = 0;
	     partitions_find(v, n, SOLIBRE_MAIN_PARTNAME, &index) ==
		     PART_MISSING && waited < PARTITIONS_WAIT_MS;
	     waited += PARTITIONS_POLL_MS) {
		pid1_sleep_ms(PARTITIONS_POLL_MS);
		n = scan_partitions(b, v);
	}
	find_partition(b, v, n, SOLIBRE_MAIN_PARTNAME, b->main_dev);
	find_partition(b, v, n, SOLIBRE_BOOT_PARTNAME, b->boot_dev);
	console_say(&b->pid1.con, "main partition: %s", b->main_dev);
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
	boot_report_loader_entry,
	boot_partitions,
};

void boot_run(struct boot *b)
{
	for (size_t i = 0; i < ARRAY_SIZE(STEPS); i++)
		STEPS[i](b);
	pid1_finish(&b->pid1);
}
