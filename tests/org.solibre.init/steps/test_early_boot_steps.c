/* Covers: filesystem-hierarchy R21, R22 */
#include <errno.h>
#include <stdio.h>
#include <sys/mount.h>

#include <solibre/paths.h>

#include "../../../src/org.solibre.init/steps/early-boot-steps.h"
#include "../check.h"
#include "../fakes/fakes.h"

#define CMDLINE_FILE SOLIBRE_PATH_VIRTUAL_PROCESSES "/cmdline"
#define NO_EXEC_SUID_DEV (MS_NOSUID | MS_NODEV | MS_NOEXEC)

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
	snprintf(boot.edition, sizeof(boot.edition), "dev");
	fake.files[0] = (struct fake_file){
		CMDLINE_FILE, "console=ttyS0 solibre.edition=dev\n", 0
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
	size_t used;

	fresh();
	CHECK(passes(boot_mount_kernel_filesystems));
	mount_line(want, sizeof(want), "devtmpfs",
		   SOLIBRE_PATH_VIRTUAL_DEVICES, MS_NOSUID | MS_NOEXEC);
	used = strlen(want);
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
	CHECK_STR(fake.message, "cannot mount devtmpfs at "
				SOLIBRE_PATH_VIRTUAL_DEVICES
				": Device or resource busy");
}

static void fails_when_proc_does_not_mount(void)
{
	fresh();
	fake.fail_mount_at = SOLIBRE_PATH_VIRTUAL_PROCESSES;
	fake.mount_err = -ENODEV;

	CHECK(fails(boot_mount_kernel_filesystems));
	CHECK_STR(fake.message, "cannot mount proc at "
				SOLIBRE_PATH_VIRTUAL_PROCESSES
				": No such device");
}

static void fails_when_sysfs_does_not_mount(void)
{
	fresh();
	fake.fail_mount_at = SOLIBRE_PATH_VIRTUAL_KERNEL;
	fake.mount_err = -EPERM;

	CHECK(fails(boot_mount_kernel_filesystems));
	CHECK_STR(fake.message, "cannot mount sysfs at "
				SOLIBRE_PATH_VIRTUAL_KERNEL
				": Operation not permitted");
	CHECK(strstr(fake.calls, "open-consoles") == NULL);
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
	CHECK_STR(fake.message, "cannot unmount " EFIVARS_DIR
				": Device or resource busy");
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
	return check_status();
}
