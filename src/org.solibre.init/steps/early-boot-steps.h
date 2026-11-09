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
	char edition[BOOT_EDITION_BYTES];
	char main_dev[PART_DEV_BYTES]; // both found by one scan
	char boot_dev[PART_DEV_BYTES];
};

/** boot_mount_kernel_filesystems() - Mount devtmpfs, proc and sysfs, then
 * open the active consoles (R21). */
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
 * boot_run() - Run every step in order.
 * @b: The shared state, with its pid1 filled in.
 *
 * Context: Never returns.
 */
void boot_run(struct boot *b) __attribute__((noreturn));

#endif /* STEPS_EARLY_BOOT_STEPS_H */
