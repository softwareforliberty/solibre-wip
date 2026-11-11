/* Covers: blockdev-failed-path R6, R7, R9; filesystem-hierarchy R21, R22, R23, R24, R25, R26, R27, R28 */
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/mount.h>

#include <solibre/paths.h>

#include "../../../src/org.solibre.init/steps/early-boot-steps.h"
#include "../../support/check.h"
#include "../fakes/fakes.h"

#define CMDLINE_FILE SOLIBRE_PATH_VIRTUAL_PROCESSES "/cmdline"
#define MAIN_NAME SOLIBRE_MAIN_PARTNAME
#define BOOT_NAME SOLIBRE_BOOT_PARTNAME
#define CLASS_BLOCK SOLIBRE_PATH_VIRTUAL_KERNEL "/class/block"
#define NO_EXEC_SUID_DEV (MS_NOSUID | MS_NODEV | MS_NOEXEC)

static char *const ARGV[] = { "/init", "poweroff", NULL };
static struct boot boot;
static void (*current)(struct boot *);

static void call_step(void *unused)
{
	(void)unused;
	current(&boot);
}

/* A booted machine: the edition is dev and nothing has failed. */
static void fresh(void)
{
	fake_reset();
	memset(&boot, 0, sizeof(boot));
	boot.argv = ARGV;
	boot.staging = SOLIBRE_PATH_VOLUMES;
	snprintf(boot.edition, sizeof(boot.edition), "dev");
	snprintf(boot.main_dev, sizeof(boot.main_dev), "vda2");
	snprintf(boot.boot_dev, sizeof(boot.boot_dev), "vda1");
	fake.parts[0] = (struct part){ "vda1", BOOT_NAME };
	fake.parts[1] = (struct part){ "vda2", MAIN_NAME };
	fake.part_count = 2;
	fake.files[0] = (struct fake_file){
		CMDLINE_FILE, "console=ttyS0 solibre.edition=dev\n", 0, { NULL }
	};
	fake.files[1] = (struct fake_file){
		SOLIBRE_PATH_VOLUMES "/system/editions/dev.img", "", 0, { NULL }
	};
}

static bool passes(void (*step)(struct boot *))
{
	current = step;
	return !fake_boot_fails(call_step, NULL);
}

static bool fails(void (*step)(struct boot *))
{
	current = step;
	return fake_boot_fails(call_step, NULL);
}

/* fresh(), but with no edition id and no devices, so the steps find them. */
static void fresh_run(void)
{
	fresh();
	boot.edition[0] = '\0';
	boot.main_dev[0] = '\0';
	boot.boot_dev[0] = '\0';
}

static void run_boot(void *unused)
{
	(void)unused;
	boot_run(&boot);
}

/* Formats one expected fake.calls line for a mount. */
static void mount_line(char *out, size_t size, const char *source,
		       const char *target, unsigned long flags)
{
	snprintf(out, size, "mount %s %s %s %#lx -\n", source, target, source,
		 flags);
}

static void mounts_the_kernel_filesystems_then_opens_the_consoles(void)
{
	char want[512];

	fresh();
	CHECK(passes(boot_mount_kernel_filesystems));
	mount_line(want, sizeof(want), "devtmpfs", SOLIBRE_PATH_VIRTUAL_DEVICES,
		   MS_NOSUID | MS_NOEXEC);
	size_t used = strlen(want);

	mount_line(want + used, sizeof(want) - used, "proc",
		   SOLIBRE_PATH_VIRTUAL_PROCESSES, NO_EXEC_SUID_DEV);
	used = strlen(want);
	mount_line(want + used, sizeof(want) - used, "sysfs",
		   SOLIBRE_PATH_VIRTUAL_KERNEL, NO_EXEC_SUID_DEV);
	used = strlen(want);
	snprintf(want + used, sizeof(want) - used, "open-consoles\n");
	CHECK_STR(fake.calls, want);
}

static void fails_when_devtmpfs_does_not_mount(void)
{
	fresh();
	fake.fail_mount_at = SOLIBRE_PATH_VIRTUAL_DEVICES;
	fake.mount_err = -EBUSY;

	CHECK(fails(boot_mount_kernel_filesystems));
	CHECK_STR(fake.message,
		  "cannot mount devtmpfs at " SOLIBRE_PATH_VIRTUAL_DEVICES
		  ": Device or resource busy");
}

static void fails_when_proc_does_not_mount(void)
{
	fresh();
	fake.fail_mount_at = SOLIBRE_PATH_VIRTUAL_PROCESSES;
	fake.mount_err = -ENODEV;

	CHECK(fails(boot_mount_kernel_filesystems));
	CHECK_STR(fake.message,
		  "cannot mount proc at " SOLIBRE_PATH_VIRTUAL_PROCESSES
		  ": No such device");
}

static void fails_when_sysfs_does_not_mount(void)
{
	fresh();
	fake.fail_mount_at = SOLIBRE_PATH_VIRTUAL_KERNEL;
	fake.mount_err = -EPERM;

	CHECK(fails(boot_mount_kernel_filesystems));
	CHECK_STR(fake.message,
		  "cannot mount sysfs at " SOLIBRE_PATH_VIRTUAL_KERNEL
		  ": Operation not permitted");
	CHECK(!strstr(fake.calls, "open-consoles"));
}

static void reads_the_edition_and_says_so(void)
{
	fresh();
	memset(boot.edition, 0, sizeof(boot.edition));

	CHECK(passes(boot_read_edition));
	CHECK_STR(boot.edition, "dev");
	CHECK_STR(fake.said, "early boot for edition dev\n");
}

static void fails_without_an_edition_on_the_command_line(void)
{
	fresh();
	fake.files[0].content = "console=ttyS0\n";

	CHECK(fails(boot_read_edition));
	CHECK_STR(fake.message,
		  "no solibre.edition= on the kernel command line");
	CHECK_STR(fake.said, "");
}

#define EFIVARS_DIR SOLIBRE_PATH_VIRTUAL_KERNEL "/" EFI_VARS_NAME

static void reports_the_selected_loader_entry(void)
{
	fresh();
	fake.efi = EFI_ENTRY;

	CHECK(passes(boot_report_loader_entry));
	CHECK_STR(fake.said, "boot loader entry: dev.efi\n");
}

static void reports_none_when_the_machine_did_not_boot_by_uefi(void)
{
	fresh();
	fake.efi = EFI_NOT_UEFI;

	CHECK(passes(boot_report_loader_entry));
	CHECK_STR(fake.said, "boot loader entry: none\n");
}

static void reports_none_when_the_variable_is_unreadable(void)
{
	fresh();
	fake.efi = EFI_NO_ENTRY;
	fake.efi_err = -ENOENT;

	CHECK(passes(boot_report_loader_entry));
	CHECK_STR(fake.said, "boot loader entry: none\n");
}

static void fails_when_efivarfs_does_not_mount(void)
{
	fresh();
	fake.efi = EFI_MOUNT_FAILED;
	fake.efi_err = -ENODEV;

	CHECK(fails(boot_report_loader_entry));
	CHECK_STR(fake.message,
		  "cannot mount efivarfs at " EFIVARS_DIR ": No such device");
	CHECK_STR(fake.said, "");
}

static void fails_when_efivarfs_does_not_unmount(void)
{
	fresh();
	fake.efi = EFI_UNMOUNT_FAILED;
	fake.efi_err = -EBUSY;

	CHECK(fails(boot_report_loader_entry));
	CHECK_STR(fake.message,
		  "cannot unmount " EFIVARS_DIR ": Device or resource busy");
}

static void fails_when_the_efivarfs_path_is_too_long(void)
{
	fresh();
	fake.efi = EFI_MOUNT_FAILED;
	fake.efi_err = -ENAMETOOLONG;
	fake.efi_vars_err = -ENAMETOOLONG;

	CHECK(fails(boot_report_loader_entry));
	CHECK_STR(fake.message, "path too long: " EFI_VARS_NAME);
}

static void finds_both_partitions_with_one_scan(void)
{
	fresh();

	CHECK(passes(boot_partitions));
	CHECK_STR(boot.main_dev, "vda2");
	CHECK_STR(boot.boot_dev, "vda1");
	CHECK(fake.scans == 1);
	CHECK(!fake.slept_ms);
	CHECK_STR(fake.said, "main partition: vda2\n");
}

static void scans_every_100_ms_until_the_main_partition_appears(void)
{
	fresh();
	fake.scans_until_main = 3;

	CHECK(passes(boot_partitions));
	CHECK(fake.scans == 4);
	CHECK(fake.slept_ms == 300);
	CHECK_STR(boot.main_dev, "vda2");
}

static void gives_up_on_the_main_partition_after_10_seconds(void)
{
	fresh();
	fake.scans_until_main = 1000;

	CHECK(fails(boot_partitions));
	CHECK_STR(fake.message, "partition " MAIN_NAME " not found");
	CHECK(fake.slept_ms == 10000);
	CHECK(fake.scans == 101);
}

static void fails_when_the_boot_partition_is_missing(void)
{
	fresh();
	fake.part_count = 1;
	fake.parts[0] = (struct part){ "vda2", MAIN_NAME };

	CHECK(fails(boot_partitions));
	CHECK_STR(fake.message, "partition " BOOT_NAME " not found");
	CHECK(!fake.slept_ms);
}

static void fails_when_the_main_name_matches_two_partitions(void)
{
	fresh();
	fake.parts[2] = (struct part){ "vdb2", MAIN_NAME };
	fake.part_count = 3;

	CHECK(fails(boot_partitions));
	CHECK_STR(fake.message,
		  "more than one " MAIN_NAME " partition: vda2, vdb2");
	CHECK(!fake.slept_ms);
}

static void fails_when_the_boot_name_matches_two_partitions(void)
{
	fresh();
	fake.parts[2] = (struct part){ "vdb1", BOOT_NAME };
	fake.part_count = 3;

	CHECK(fails(boot_partitions));
	CHECK_STR(fake.message,
		  "more than one " BOOT_NAME " partition: vda1, vdb1");
}

static void fails_when_the_scan_fails(void)
{
	fresh();
	fake.scan_failed = CLASS_BLOCK;
	fake.scan_err = -EIO;

	CHECK(fails(boot_partitions));
	CHECK_STR(fake.message,
		  "cannot read " CLASS_BLOCK ": Input/output error");
}

static void names_the_folder_the_scan_reports(void)
{
	fresh();
	fake.scan_failed = "/fake/class/block";
	fake.scan_err = -EIO;

	CHECK(fails(boot_partitions));
	CHECK_STR(fake.message,
		  "cannot read /fake/class/block: Input/output error");
}

static void fails_when_there_are_too_many_partitions(void)
{
	fresh();
	fake.scan_failed = CLASS_BLOCK;
	fake.scan_err = -E2BIG;

	CHECK(fails(boot_partitions));
	CHECK_STR(fake.message,
		  "cannot read " CLASS_BLOCK ": Argument list too long");
}

static void fails_when_a_later_scan_fails(void)
{
	fresh();
	fake.scans_until_main = 2;
	fake.scan_failed = CLASS_BLOCK;
	fake.scan_err = -EIO;
	fake.scan_err_from = 1;

	CHECK(fails(boot_partitions));
	CHECK_STR(fake.message,
		  "cannot read " CLASS_BLOCK ": Input/output error");
	CHECK(fake.slept_ms == 100);
}

#define DEVICES SOLIBRE_PATH_VIRTUAL_DEVICES
/*
 * Folders below the volumes folder, such as /system/current, are written
 * out in full on purpose: the test pins the layout the built init makes.
 */
#define VOLUMES SOLIBRE_PATH_VOLUMES
#define FOLDER_MODE "0755"

static char long_prefix[300];

/* A staging prefix too long for any staged path to fit. */
static void with_long_staging_prefix(void)
{
	memset(long_prefix, 'x', sizeof(long_prefix) - 1);
	long_prefix[0] = '/';
	boot.staging = long_prefix;
}

static void mounts_the_main_partition_at_the_staging_place(void)
{
	fresh();

	CHECK(passes(boot_mount_main));
	CHECK_STR(fake.calls, "mount " DEVICES "/vda2 " VOLUMES " btrfs 0 -\n");
}

static void fails_when_the_main_partition_does_not_mount(void)
{
	fresh();
	fake.fail_mount_at = VOLUMES;
	fake.mount_err = -EIO;

	CHECK(fails(boot_mount_main));
	CHECK_STR(fake.message, "cannot mount vda2 at /: Input/output error");
}

static void mounts_the_edition_image_read_only_and_says_so(void)
{
	char want[256];

	fresh();
	CHECK(passes(boot_mount_edition));
	snprintf(want, sizeof(want),
		 "mount " VOLUMES "/system/editions/dev.img " VOLUMES
		 "/system/current erofs %#lx -\n",
		 (unsigned long)(MS_RDONLY | MS_NODEV));
	CHECK_STR(fake.calls, want);
	CHECK_STR(
		fake.said,
		"mounted edition dev (erofs, read-only) at /system/current\n");
}

static void fails_when_the_edition_image_is_missing(void)
{
	fresh();
	fake.files[1].path = NULL;

	CHECK(fails(boot_mount_edition));
	CHECK_STR(fake.message,
		  "edition image /system/editions/dev.img not found");
	CHECK_STR(fake.calls, "");
}

static void fails_when_the_edition_image_cannot_be_read(void)
{
	fresh();
	fake.files[1].content = NULL;
	fake.files[1].err = -EIO;

	CHECK(fails(boot_mount_edition));
	CHECK_STR(fake.message, "cannot read /system/editions/dev.img: "
				"Input/output error");
	CHECK_STR(fake.calls, "");
}

static void fails_when_the_edition_image_does_not_mount(void)
{
	fresh();
	fake.fail_mount_at = VOLUMES "/system/current";
	fake.mount_err = -EINVAL;

	CHECK(fails(boot_mount_edition));
	CHECK_STR(fake.message, "cannot mount /system/editions/dev.img at "
				"/system/current: Invalid argument");
	CHECK_STR(fake.said, "");
}

static void fails_when_the_edition_image_path_is_too_long(void)
{
	fresh();
	with_long_staging_prefix();

	CHECK(fails(boot_mount_edition));
	CHECK_STR(fake.message, "path too long: /system/editions/dev.img");
}

static void mounts_the_boot_partition_read_only_with_masks(void)
{
	char want[256];

	fresh();
	CHECK(passes(boot_mount_boot));
	snprintf(want, sizeof(want),
		 "mount " DEVICES "/vda1 " VOLUMES "/system/boot vfat %#lx "
		 "fmask=0077,dmask=0077\n",
		 (unsigned long)(MS_RDONLY | NO_EXEC_SUID_DEV));
	CHECK_STR(fake.calls, want);
}

static void fails_when_the_boot_partition_does_not_mount(void)
{
	fresh();
	fake.fail_mount_at = VOLUMES "/system/boot";
	fake.mount_err = -EROFS;

	CHECK(fails(boot_mount_boot));
	CHECK_STR(fake.message,
		  "cannot mount vda1 at /system/boot: Read-only file system");
}

static void fails_when_the_boot_mount_point_path_is_too_long(void)
{
	fresh();
	with_long_staging_prefix();

	CHECK(fails(boot_mount_boot));
	CHECK_STR(fake.message, "path too long: /system/boot");
}

static void makes_the_library_folders_on_the_main_partition(void)
{
	fresh();

	CHECK(passes(boot_make_library_folders));
	CHECK_STR(fake.calls,
		  "mkdir " VOLUMES "/library/settings/machine " FOLDER_MODE "\n"
		  "mkdir " VOLUMES "/library/settings/editions/dev " FOLDER_MODE
		  "\n"
		  "mkdir " VOLUMES "/library/state/editions/dev " FOLDER_MODE
		  "\n"
		  "mkdir " VOLUMES "/library/caches/editions/dev " FOLDER_MODE
		  "\n"
		  "mkdir " VOLUMES "/library/logs " FOLDER_MODE "\n");
}

static void fails_when_a_library_folder_cannot_be_made(void)
{
	fresh();
	fake.fail_mkdir_at = VOLUMES "/library/logs";
	fake.mkdir_err = -EACCES;

	CHECK(fails(boot_make_library_folders));
	CHECK_STR(fake.message,
		  "cannot create /library/logs: Permission denied");
}

static void fails_when_a_library_folder_is_a_file(void)
{
	fresh();
	fake.fail_mkdir_at = VOLUMES "/library/settings/editions/dev";
	fake.mkdir_err = -ENOTDIR;

	CHECK(fails(boot_make_library_folders));
	CHECK_STR(fake.message, "cannot create /library/settings/editions/dev: "
				"Not a directory");
}

static void fails_when_a_library_folder_path_is_too_long(void)
{
	fresh();
	with_long_staging_prefix();

	CHECK(fails(boot_make_library_folders));
	CHECK_STR(fake.message, "path too long: /library/settings/machine");
}

static void mounts_the_runtime_tmpfs_and_makes_its_two_folders(void)
{
	char want[256];

	fresh();
	CHECK(passes(boot_make_runtime));
	snprintf(want, sizeof(want),
		 "mount tmpfs /virtual/runtime tmpfs %#lx mode=0755\n"
		 "mkdir /virtual/runtime/machine " FOLDER_MODE "\n"
		 "mkdir /virtual/runtime/users " FOLDER_MODE "\n",
		 (unsigned long)(MS_NOSUID | MS_NODEV));
	CHECK_STR(fake.calls, want);
}

static void fails_when_the_runtime_tmpfs_does_not_mount(void)
{
	fresh();
	fake.fail_mount_at = SOLIBRE_PATH_VIRTUAL_RUNTIME;
	fake.mount_err = -ENOMEM;

	CHECK(fails(boot_make_runtime));
	CHECK_STR(fake.message, "cannot mount tmpfs at /virtual/runtime: "
				"Cannot allocate memory");
}

static void fails_when_a_runtime_folder_cannot_be_made(void)
{
	fresh();
	fake.fail_mkdir_at = SOLIBRE_PATH_VIRTUAL_RUNTIME_USERS;
	fake.mkdir_err = -ENOSPC;

	CHECK(fails(boot_make_runtime));
	CHECK_STR(fake.message, "cannot create /virtual/runtime/users: "
				"No space left on device");
}

#define INIT_PROGRAM                                                 \
	SOLIBRE_PATH_SYSTEM_CURRENT "/commands/" SOLIBRE_INIT_BUNDLE \
				    "/" SOLIBRE_INIT_COMMAND

static void switches_in_order_and_passes_the_arguments_to_the_new_init(void)
{
	fresh();
	fake.exec_err = -ENOENT;

	CHECK(fails(boot_switch_root));
	CHECK_STR(fake.said, "switching to the main partition\n");
	CHECK_STR(fake.calls,
		  "move /virtual/devices " VOLUMES "/virtual/devices\n"
		  "move /virtual/processes " VOLUMES "/virtual/processes\n"
		  "move /virtual/kernel " VOLUMES "/virtual/kernel\n"
		  "move /virtual/runtime " VOLUMES "/virtual/runtime\n"
		  "delete\n"
		  "switch " VOLUMES "\n"
		  "exec " INIT_PROGRAM " /init poweroff\n");
}

static void fails_when_the_new_init_cannot_run(void)
{
	fresh();
	fake.exec_err = -ENOENT;

	CHECK(fails(boot_switch_root));
	CHECK_STR(fake.message,
		  "cannot run " INIT_PROGRAM ": No such file or directory");
}

static void fails_when_a_virtual_mount_cannot_move(void)
{
	fresh();
	fake.fail_move_at = SOLIBRE_PATH_VIRTUAL_KERNEL;
	fake.move_err = -EBUSY;

	CHECK(fails(boot_switch_root));
	CHECK_STR(fake.message,
		  "cannot move /virtual/kernel: Device or resource busy");
	CHECK(!strstr(fake.calls, "delete"));
}

static void fails_when_the_initramfs_cannot_be_deleted(void)
{
	fresh();
	fake.delete_err = -EBUSY;
	fake.delete_failed = "/init";

	CHECK(fails(boot_switch_root));
	CHECK_STR(fake.message, "cannot delete /init: Device or resource busy");
	CHECK(!strstr(fake.calls, "switch"));
}

static void fails_when_the_switch_fails(void)
{
	fresh();
	fake.switch_err = -EPERM;

	CHECK(fails(boot_switch_root));
	CHECK_STR(
		fake.message,
		"cannot switch to the main partition: Operation not permitted");
	CHECK(!strstr(fake.calls, "exec"));
}

static void fails_before_moving_when_a_virtual_mount_path_is_too_long(void)
{
	fresh();
	with_long_staging_prefix();

	CHECK(fails(boot_switch_root));
	CHECK_STR(fake.message, "path too long: /virtual/devices");
	CHECK_STR(fake.calls, "");
}

/* Appends to the expected event log. */
static void add(char *log, size_t size, const char *fmt, ...)
	__attribute__((format(__printf__, 3, 4)));

static void add(char *log, size_t size, const char *fmt, ...)
{
	size_t used = strlen(log);
	va_list args;

	va_start(args, fmt);
	/* Flawfinder: ignore */
	vsnprintf(log + used, size - used, fmt, args);
	va_end(args);
}

static void add_mount(char *log, size_t size, const char *source,
		      const char *target, unsigned long flags)
{
	size_t used = strlen(log);

	mount_line(log + used, size - used, source, target, flags);
}

/* The events up to the main partition's mount (R1 items 1 to 5). */
static void expect_events_to_main_mount(char *log, size_t size)
{
	log[0] = '\0';
	add_mount(log, size, "devtmpfs", DEVICES, MS_NOSUID | MS_NOEXEC);
	add_mount(log, size, "proc", SOLIBRE_PATH_VIRTUAL_PROCESSES,
		  NO_EXEC_SUID_DEV);
	add_mount(log, size, "sysfs", SOLIBRE_PATH_VIRTUAL_KERNEL,
		  NO_EXEC_SUID_DEV);
	add(log, size, "open-consoles\n");
	add(log, size, "read %s\n", CMDLINE_FILE);
	add(log, size, "say early boot for edition dev\n");
	add(log, size, "say boot loader entry: dev.efi\n");
	add(log, size, "say main partition: vda2\n");
	add(log, size, "mount " DEVICES "/vda2 " VOLUMES " btrfs 0 -\n");
}

/* Covers: test-scaffolding R1, R5 */
static void runs_every_step_in_order_until_the_new_init_fails_to_run(void)
{
	char want[sizeof(fake.events)];

	fresh_run();
	fake.efi = EFI_ENTRY;
	fake.exec_err = -ENOENT;

	CHECK(fake_boot_fails(run_boot, NULL));
	expect_events_to_main_mount(want, sizeof(want));
	add(want, sizeof(want),
	    "mount " VOLUMES "/system/editions/dev.img " VOLUMES
	    "/system/current erofs %#lx -\n",
	    (unsigned long)(MS_RDONLY | MS_NODEV));
	add(want, sizeof(want),
	    "say mounted edition dev (erofs, read-only) at /system/current\n");
	add(want, sizeof(want),
	    "mount " DEVICES "/vda1 " VOLUMES "/system/boot vfat %#lx "
	    "fmask=0077,dmask=0077\n",
	    (unsigned long)(MS_RDONLY | NO_EXEC_SUID_DEV));
	add(want, sizeof(want),
	    "mkdir " VOLUMES "/library/settings/machine " FOLDER_MODE "\n"
	    "mkdir " VOLUMES "/library/settings/editions/dev " FOLDER_MODE "\n"
	    "mkdir " VOLUMES "/library/state/editions/dev " FOLDER_MODE "\n"
	    "mkdir " VOLUMES "/library/caches/editions/dev " FOLDER_MODE "\n"
	    "mkdir " VOLUMES "/library/logs " FOLDER_MODE "\n");
	add(want, sizeof(want),
	    "mount tmpfs /virtual/runtime tmpfs %#lx mode=0755\n"
	    "mkdir /virtual/runtime/machine " FOLDER_MODE "\n"
	    "mkdir /virtual/runtime/users " FOLDER_MODE "\n",
	    (unsigned long)(MS_NOSUID | MS_NODEV));
	add(want, sizeof(want),
	    "say switching to the main partition\n"
	    "move /virtual/devices " VOLUMES "/virtual/devices\n"
	    "move /virtual/processes " VOLUMES "/virtual/processes\n"
	    "move /virtual/kernel " VOLUMES "/virtual/kernel\n"
	    "move /virtual/runtime " VOLUMES "/virtual/runtime\n"
	    "delete\n"
	    "switch " VOLUMES "\n"
	    "exec " INIT_PROGRAM " /init poweroff\n");
	CHECK_STR(fake.events, want);
	CHECK_STR(fake.message,
		  "cannot run " INIT_PROGRAM ": No such file or directory");
	CHECK(fake.finished == 0);
	CHECK(!fake.events_full);
}

/* Covers: test-scaffolding R2, R5 */
static void stops_at_the_main_partition_when_it_does_not_mount(void)
{
	char want[sizeof(fake.events)];

	fresh_run();
	fake.efi = EFI_ENTRY;
	fake.fail_mount_at = VOLUMES;
	fake.mount_err = -EIO;

	CHECK(fake_boot_fails(run_boot, NULL));
	expect_events_to_main_mount(want, sizeof(want));
	CHECK_STR(fake.events, want);
	CHECK_STR(fake.message, "cannot mount vda2 at /: Input/output error");
	CHECK(fake.finished == 0);
	CHECK(!fake.events_full);
}

int main(void)
{
	mounts_the_kernel_filesystems_then_opens_the_consoles();
	fails_when_devtmpfs_does_not_mount();
	fails_when_proc_does_not_mount();
	fails_when_sysfs_does_not_mount();
	reads_the_edition_and_says_so();
	fails_without_an_edition_on_the_command_line();
	reports_the_selected_loader_entry();
	reports_none_when_the_machine_did_not_boot_by_uefi();
	reports_none_when_the_variable_is_unreadable();
	fails_when_efivarfs_does_not_mount();
	fails_when_efivarfs_does_not_unmount();
	fails_when_the_efivarfs_path_is_too_long();
	finds_both_partitions_with_one_scan();
	scans_every_100_ms_until_the_main_partition_appears();
	gives_up_on_the_main_partition_after_10_seconds();
	fails_when_the_boot_partition_is_missing();
	fails_when_the_main_name_matches_two_partitions();
	fails_when_the_boot_name_matches_two_partitions();
	fails_when_the_scan_fails();
	names_the_folder_the_scan_reports();
	fails_when_there_are_too_many_partitions();
	fails_when_a_later_scan_fails();
	mounts_the_main_partition_at_the_staging_place();
	fails_when_the_main_partition_does_not_mount();
	mounts_the_edition_image_read_only_and_says_so();
	fails_when_the_edition_image_is_missing();
	fails_when_the_edition_image_cannot_be_read();
	fails_when_the_edition_image_does_not_mount();
	fails_when_the_edition_image_path_is_too_long();
	mounts_the_boot_partition_read_only_with_masks();
	fails_when_the_boot_partition_does_not_mount();
	fails_when_the_boot_mount_point_path_is_too_long();
	makes_the_library_folders_on_the_main_partition();
	fails_when_a_library_folder_cannot_be_made();
	fails_when_a_library_folder_is_a_file();
	fails_when_a_library_folder_path_is_too_long();
	mounts_the_runtime_tmpfs_and_makes_its_two_folders();
	fails_when_the_runtime_tmpfs_does_not_mount();
	fails_when_a_runtime_folder_cannot_be_made();
	switches_in_order_and_passes_the_arguments_to_the_new_init();
	fails_when_the_new_init_cannot_run();
	fails_when_a_virtual_mount_cannot_move();
	fails_when_the_initramfs_cannot_be_deleted();
	fails_when_the_switch_fails();
	fails_before_moving_when_a_virtual_mount_path_is_too_long();
	runs_every_step_in_order_until_the_new_init_fails_to_run();
	stops_at_the_main_partition_when_it_does_not_mount();
	return check_status();
}
