/*
 * The early-boot stage's sequence (R21 to R28). It reaches Linux only
 * through sys/, so the step tests can link it against fake edges.
 */
#ifndef STEPS_EARLY_BOOT_STEPS_H
#define STEPS_EARLY_BOOT_STEPS_H

#include "../core/partitions.h"
#include "../sys/pid1.h"

#define BOOT_EDITION_BYTES 80 // an edition id is at most 64 characters

/**
 * struct boot - What the early-boot steps share.
 * @pid1: The process state.
 * @argv: The early-boot stage's own arguments, for the edition init.
 * @staging: Where the main partition is mounted until the switch.
 * @edition: The edition id.
 * @main_dev: The main partition's device, found by the same scan as
 *            @boot_dev.
 * @boot_dev: The boot partition's device.
 */
struct boot {
	struct pid1 pid1;
	char *const *argv;
	const char *staging;
	char edition[BOOT_EDITION_BYTES];
	char main_dev[PART_DEV_BYTES];
	char boot_dev[PART_DEV_BYTES];
};

/**
 * boot_mount_kernel_filesystems() - Mount the kernel filesystems.
 * @b: The shared state.
 *
 * Mounts devtmpfs, proc and sysfs, then opens the active consoles (R21).
 */
void boot_mount_kernel_filesystems(struct boot *b);

/**
 * boot_read_edition() - Read the edition id and say so.
 * @b: The shared state.
 *
 * See R21 and R22.
 */
void boot_read_edition(struct boot *b);

/**
 * boot_report_loader_entry() - Say which entry the boot loader selected.
 * @b: The shared state.
 *
 * See R23.
 *
 * The entry is "none" when the machine didn't boot through UEFI or the
 * variable can't be read. Failing to mount or unmount efivarfs is a boot
 * failure.
 */
void boot_report_loader_entry(struct boot *b);

/**
 * boot_partitions() - Find the main and boot partitions.
 * @b: The shared state.
 *
 * See R24.
 *
 * Scans every 100 ms for up to 10 seconds until the main partition appears,
 * then says which device it is. A missing or duplicated partition, or a
 * failed scan, is a boot failure.
 */
void boot_partitions(struct boot *b);

/**
 * boot_mount_main() - Mount the main partition read-write.
 * @b: The shared state.
 *
 * Mounts it at the staging place (R25). Messages call that place the root.
 */
void boot_mount_main(struct boot *b);

/**
 * boot_mount_edition() - Mount the edition image read-only.
 * @b: The shared state.
 *
 * Mounts it at /system/current, and says so (R25).
 */
void boot_mount_edition(struct boot *b);

/**
 * boot_mount_boot() - Mount the boot partition read-only.
 * @b: The shared state.
 *
 * Mounts it at /system/boot (R25).
 */
void boot_mount_boot(struct boot *b);

/**
 * boot_make_library_folders() - Make the missing library folders.
 * @b: The shared state.
 *
 * Makes them on the main partition (R26).
 */
void boot_make_library_folders(struct boot *b);

/**
 * boot_make_runtime() - Mount the runtime tmpfs and make its folders.
 * @b: The shared state.
 *
 * See R27.
 */
void boot_make_runtime(struct boot *b);

/**
 * boot_switch_root() - Switch to the main partition and run the edition init.
 * @b: The shared state.
 *
 * Moves the /virtual mounts into the main partition, deletes the initramfs,
 * makes the main partition the root and execs the edition init (R28).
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
