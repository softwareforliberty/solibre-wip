/*
 * The early-boot stage's sequence (R21 to R28). It reaches Linux only
 * through sys/, so the step tests can link it against fake edges.
 */
#ifndef STEPS_EARLY_BOOT_STEPS_H
#define STEPS_EARLY_BOOT_STEPS_H

#include "../core/partitions.h"
#include "../sys/pid1.h"

#define BOOT_EDITION_BYTES 80 // an edition id is at most 64 characters

/* What the early-boot steps share. */
struct boot {
	struct pid1 pid1;
	/* The early-boot stage's own arguments, passed on to the edition init. */
	char *const *argv;
	/* Where the main partition is mounted until the switch. */
	const char *staging;
	char edition[BOOT_EDITION_BYTES];
	char main_dev[PART_DEV_BYTES]; // both found by one scan
	char boot_dev[PART_DEV_BYTES];
};

/**
 * boot_mount_kernel_filesystems() - Mount devtmpfs, proc and sysfs, then
 * open the active consoles (R21).
 */
void boot_mount_kernel_filesystems(struct boot *b);

/** boot_read_edition() - Read the edition id and say so (R21, R22). */
void boot_read_edition(struct boot *b);

/**
 * boot_report_loader_entry() - Say which entry the boot loader selected
 * (R23).
 *
 * The entry is "none" when the machine didn't boot through UEFI or the
 * variable can't be read. Failing to mount or unmount efivarfs is a boot
 * failure.
 */
void boot_report_loader_entry(struct boot *b);

/**
 * boot_partitions() - Find the main and boot partitions (R24).
 *
 * Scans every 100 ms for up to 10 seconds until the main partition appears,
 * then says which device it is. A missing or duplicated partition, or a
 * failed scan, is a boot failure.
 */
void boot_partitions(struct boot *b);

/**
 * boot_mount_main() - Mount the main partition read-write at the staging
 * place (R25). Messages call that place the root.
 */
void boot_mount_main(struct boot *b);

/**
 * boot_mount_edition() - Mount the edition image read-only at
 * /system/current, and say so (R25).
 */
void boot_mount_edition(struct boot *b);

/**
 * boot_mount_boot() - Mount the boot partition read-only at /system/boot
 * (R25).
 */
void boot_mount_boot(struct boot *b);

/**
 * boot_make_library_folders() - Make the missing library folders on the
 * main partition (R26).
 */
void boot_make_library_folders(struct boot *b);

/**
 * boot_make_runtime() - Mount the runtime tmpfs and make its folders
 * (R27).
 */
void boot_make_runtime(struct boot *b);

/**
 * boot_switch_root() - Move the /virtual mounts into the main partition,
 * delete the initramfs, make the main partition the root and exec the
 * edition init (R28).
 *
 * Only returns by failing the boot: a successful exec replaces the process.
 */
void boot_switch_root(struct boot *b);

/**
 * boot_run() - Run every step in order.
 * @b: The shared state, with its pid1 filled in.
 *
 * Context: Never returns.
 */
void boot_run(struct boot *b) __attribute__((noreturn));

#endif /* STEPS_EARLY_BOOT_STEPS_H */
