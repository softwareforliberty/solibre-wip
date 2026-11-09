#include <errno.h>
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
#include "../sys/files.h"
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
#define FOLDER_MODE 0755

/*
 * One mount. The messages name it by what and target, which may differ from
 * what the kernel is given: the main partition is mounted at the staging
 * place but called the root.
 */
struct mount_spec {
	const char *source;
	const char *what;   // the device or image path, or the filesystem type
	const char *target; // as it appears after the switch
	const char *fstype;
	unsigned long flags;
	const char *data;
};

/*
 * Least privilege: none of these needs to run programs or hold devices,
 * except devtmpfs, which is where the devices are.
 */
static const struct mount_spec KERNEL_MOUNTS[] = {
	{ "devtmpfs", "devtmpfs", SOLIBRE_PATH_VIRTUAL_DEVICES, "devtmpfs",
	  MS_NOSUID | MS_NOEXEC, NULL },
	{ "proc", "proc", SOLIBRE_PATH_VIRTUAL_PROCESSES, "proc",
	  NO_EXEC_SUID_DEV, NULL },
	{ "sysfs", "sysfs", SOLIBRE_PATH_VIRTUAL_KERNEL, "sysfs",
	  NO_EXEC_SUID_DEV, NULL },
};

static const struct mount_spec RUNTIME_MOUNT = { "tmpfs",
						 "tmpfs",
						 SOLIBRE_PATH_VIRTUAL_RUNTIME,
						 "tmpfs",
						 MS_NOSUID | MS_NODEV,
						 "mode=0755" };

/* A path as it is while the main partition is staged. */
static void staged(const struct boot *b, char *dst, size_t size,
		   const char *path)
{
	if (path_cat(dst, size, b->staging, path))
		pid1_fail(&b->pid1, "path too long: %s", path);
}

/*
 * Writes the after-switch path of something per edition: format is a
 * paths.h format with one %s, kept literal so the compiler checks it.
 */
#define EDITION_PATH(b, path, format)                                        \
	check_fits((b), /* Flawfinder: ignore */                             \
		   snprintf((path), sizeof((path)), (format), (b)->edition), \
		   sizeof((path)))

static void check_fits(const struct boot *b, int written, size_t size)
{
	if (written < 0 || (size_t)written >= size)
		pid1_fail(&b->pid1, "path too long: %s", b->edition);
}

static void device_path(const struct boot *b, char *dst, size_t size,
			const char *dev)
{
	if (path_join(dst, size, SOLIBRE_PATH_VIRTUAL_DEVICES, dev))
		pid1_fail(&b->pid1, "path too long: %s", dev);
}

/* Mounts m at where, which is m->target unless it is staged. */
static void mount_at(const struct boot *b, const struct mount_spec *m,
		     const char *where)
{
	int err = rootfs_mount(m->source, where, m->fstype, m->flags, m->data);

	if (err)
		pid1_fail(&b->pid1, "cannot mount %s at %s: %s", m->what,
			  m->target, strerror(-err));
}

static void mount_staged(const struct boot *b, const struct mount_spec *m)
{
	char where[PATH_BYTES];

	staged(b, where, sizeof(where), m->target);
	mount_at(b, m, where);
}

void boot_mount_kernel_filesystems(struct boot *b)
{
	for (size_t i = 0; i < ARRAY_SIZE(KERNEL_MOUNTS); i++)
		mount_at(b, &KERNEL_MOUNTS[i], KERNEL_MOUNTS[i].target);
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
static void find_partition(const struct boot *b, const struct part *v, size_t n,
			   const char *name, char *dev)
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
		     PART_MISSING &&
	     waited < PARTITIONS_WAIT_MS;
	     waited += PARTITIONS_POLL_MS) {
		pid1_sleep_ms(PARTITIONS_POLL_MS);
		n = scan_partitions(b, v);
	}
	find_partition(b, v, n, SOLIBRE_MAIN_PARTNAME, b->main_dev);
	find_partition(b, v, n, SOLIBRE_BOOT_PARTNAME, b->boot_dev);
	console_say(&b->pid1.con, "main partition: %s", b->main_dev);
}

void boot_mount_main(struct boot *b)
{
	char device[PATH_BYTES];
	struct mount_spec m = { device,	 b->main_dev, SOLIBRE_PATH_ROOT,
				"btrfs", 0,	      NULL };

	device_path(b, device, sizeof(device), b->main_dev);
	mount_at(b, &m, b->staging);
}

void boot_mount_edition(struct boot *b)
{
	char shown[PATH_BYTES];
	char image[PATH_BYTES];
	struct mount_spec m = { image,
				shown,
				SOLIBRE_PATH_SYSTEM_CURRENT,
				"erofs",
				MS_RDONLY | MS_NODEV,
				NULL };

	EDITION_PATH(b, shown, SOLIBRE_PATH_SYSTEM_EDITIONS_EDITION_ID_IMG_FMT);
	staged(b, image, sizeof(image), shown);
	int err = files_stat(image);

	if (err == -ENOENT)
		pid1_fail(&b->pid1, "edition image %s not found", shown);
	if (err)
		pid1_fail(&b->pid1, "cannot read %s: %s", shown,
			  strerror(-err));
	mount_staged(b, &m);
	console_say(&b->pid1.con, "mounted edition %s (erofs, read-only) at %s",
		    b->edition, SOLIBRE_PATH_SYSTEM_CURRENT);
}

void boot_mount_boot(struct boot *b)
{
	char device[PATH_BYTES];
	struct mount_spec m = { device,
				b->boot_dev,
				SOLIBRE_PATH_SYSTEM_BOOT,
				"vfat",
				MS_RDONLY | NO_EXEC_SUID_DEV,
				"fmask=0077,dmask=0077" };

	device_path(b, device, sizeof(device), b->boot_dev);
	mount_staged(b, &m);
}

/* Makes the folder at where, which messages call shown. */
static void create_folder(const struct boot *b, const char *where,
			  const char *shown)
{
	int err = rootfs_mkdir_parents(where, FOLDER_MODE);

	if (err)
		pid1_fail(&b->pid1, "cannot create %s: %s", shown,
			  strerror(-err));
}

static void make_staged_folder(const struct boot *b, const char *shown)
{
	char where[PATH_BYTES];

	staged(b, where, sizeof(where), shown);
	create_folder(b, where, shown);
}

void boot_make_library_folders(struct boot *b)
{
	char path[PATH_BYTES];

	make_staged_folder(b, SOLIBRE_PATH_LIBRARY_SETTINGS_MACHINE);
	EDITION_PATH(b, path,
		     SOLIBRE_PATH_LIBRARY_SETTINGS_EDITIONS_EDITION_ID_FMT);
	make_staged_folder(b, path);
	EDITION_PATH(b, path,
		     SOLIBRE_PATH_LIBRARY_STATE_EDITIONS_EDITION_ID_FMT);
	make_staged_folder(b, path);
	EDITION_PATH(b, path,
		     SOLIBRE_PATH_LIBRARY_CACHES_EDITIONS_EDITION_ID_FMT);
	make_staged_folder(b, path);
	make_staged_folder(b, SOLIBRE_PATH_LIBRARY_LOGS);
}

void boot_make_runtime(struct boot *b)
{
	mount_at(b, &RUNTIME_MOUNT, RUNTIME_MOUNT.target);
	/* The tmpfs is still at its initramfs place, so nothing is staged. */
	create_folder(b, SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE,
		      SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE);
	create_folder(b, SOLIBRE_PATH_VIRTUAL_RUNTIME_USERS,
		      SOLIBRE_PATH_VIRTUAL_RUNTIME_USERS);
}

/* The /virtual mounts that move into the main partition at the switch. */
static const char *const MOVED_MOUNTS[] = {
	SOLIBRE_PATH_VIRTUAL_DEVICES,
	SOLIBRE_PATH_VIRTUAL_PROCESSES,
	SOLIBRE_PATH_VIRTUAL_KERNEL,
	SOLIBRE_PATH_VIRTUAL_RUNTIME,
};

static void move_virtual_mounts(const struct boot *b)
{
	for (size_t i = 0; i < ARRAY_SIZE(MOVED_MOUNTS); i++) {
		char target[PATH_BYTES];
		int err;

		staged(b, target, sizeof(target), MOVED_MOUNTS[i]);
		err = rootfs_move_mount(MOVED_MOUNTS[i], target);
		if (err)
			pid1_fail(&b->pid1, "cannot move %s: %s",
				  MOVED_MOUNTS[i], strerror(-err));
	}
}

/* The edition init's path as it is after the switch. */
static void init_program(const struct boot *b, char *program, size_t size)
{
	char dir[PATH_BYTES];
	/* The format is a paths.h macro, so a literal. */
	int n = snprintf(dir, sizeof(dir), // Flawfinder: ignore
			 SOLIBRE_PATH_SYSTEM_CURRENT_COMMANDS_BUNDLE_FMT,
			 SOLIBRE_INIT_BUNDLE);

	if (n < 0 || (size_t)n >= sizeof(dir) ||
	    path_join(program, size, dir, SOLIBRE_INIT_COMMAND))
		pid1_fail(&b->pid1, "path too long: %s", SOLIBRE_INIT_COMMAND);
}

void boot_switch_root(struct boot *b)
{
	char failed[PATH_BYTES];
	char program[PATH_BYTES];
	int err;

	console_say(&b->pid1.con, "switching to the main partition");
	init_program(b, program, sizeof(program));
	move_virtual_mounts(b);
	err = rootfs_delete_initramfs(failed, sizeof(failed));
	if (err)
		pid1_fail(&b->pid1, "cannot delete %s: %s", failed,
			  strerror(-err));
	err = rootfs_switch_to(b->staging);
	if (err)
		pid1_fail(&b->pid1, "cannot switch to the main partition: %s",
			  strerror(-err));
	err = pid1_exec(program, b->argv);
	pid1_fail(&b->pid1, "cannot run %s: %s", program, strerror(-err));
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
	boot_mount_main,
	boot_mount_edition,
	boot_mount_boot,
	boot_make_library_folders,
	boot_make_runtime,
	boot_switch_root,
};

void boot_run(struct boot *b)
{
	for (size_t i = 0; i < ARRAY_SIZE(STEPS); i++)
		STEPS[i](b);
	pid1_finish(&b->pid1);
}
