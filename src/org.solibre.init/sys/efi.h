/*
 * EFI: the boot loader's selected entry (R23). A thin edge over efivarfs;
 * it returns results and negative errnos and prints nothing.
 */
#ifndef SYS_EFI_H
#define SYS_EFI_H

#include <stddef.h>

#define EFI_VARS_NAME "firmware/efi/efivars" // under the kernel mount

enum efi_result {
	EFI_NOT_UEFI,
	EFI_ENTRY,
	EFI_NO_ENTRY,
	EFI_MOUNT_FAILED,
	EFI_UNMOUNT_FAILED,
};

/**
 * efi_loader_entry() - Read the boot loader's selected entry.
 * @out: Receives the entry as UTF-8 for EFI_ENTRY.
 * @size: Size of @out in bytes.
 * @err: Receives a negative errno for EFI_NO_ENTRY, EFI_MOUNT_FAILED and
 *       EFI_UNMOUNT_FAILED.
 *
 * Mounts efivarfs read-only, reads the LoaderEntrySelected variable and
 * unmounts it again.
 *
 * Return: EFI_NOT_UEFI when the machine didn't boot through UEFI, EFI_ENTRY
 * with the entry in @out, EFI_NO_ENTRY when the variable can't be read or
 * decoded, EFI_MOUNT_FAILED or EFI_UNMOUNT_FAILED.
 */
enum efi_result efi_loader_entry(char *out, size_t size, int *err);

/**
 * efi_vars_dir() - Name the efivarfs mount point.
 * @out: Receives the path.
 * @size: Size of @out in bytes.
 *
 * Only efi.c builds this path, so the steps can name it in their messages.
 *
 * Return: 0, or -ENAMETOOLONG.
 */
int efi_vars_dir(char *out, size_t size);

#endif /* SYS_EFI_H */
