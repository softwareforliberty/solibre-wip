#include "efi.h"

#include <errno.h>
#include <sys/mount.h>

#include <solibre/paths.h>

#include "../core/efivar.h"
#include "../core/path.h"
#include "files.h"
#include "rootfs.h"

#define EFI_NAME "firmware/efi" // present when the machine booted by UEFI
#define LOADER_VARIABLE \
	"LoaderEntrySelected-4a67b082-0a4c-41cf-b6c7-440b29bb8c4f"
#define PATH_BYTES 192
#define RAW_BYTES 512 // a variable's header and an entry name
#define EFIVARFS_FLAGS (MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC)

int efi_vars_dir(char *out, size_t size)
{
	return path_join(out, size, SOLIBRE_PATH_VIRTUAL_KERNEL, EFI_VARS_NAME);
}

static int read_entry(const char *vars, char *out, size_t size)
{
	char file[PATH_BYTES];
	char raw[RAW_BYTES];
	long len;
	int err = path_join(file, sizeof(file), vars, LOADER_VARIABLE);

	if (err)
		return err;
	len = files_read(file, raw, sizeof(raw));
	if (len < 0)
		return (int)len;
	return efivar_utf8((const unsigned char *)raw, (size_t)len, out, size);
}

enum efi_result efi_loader_entry(char *out, size_t size, int *err)
{
	char efi[PATH_BYTES];
	char vars[PATH_BYTES];
	enum efi_result result;

	*err = path_join(efi, sizeof(efi), SOLIBRE_PATH_VIRTUAL_KERNEL,
			 EFI_NAME);
	if (!*err)
		*err = efi_vars_dir(vars, sizeof(vars));
	if (*err)
		return EFI_MOUNT_FAILED;
	if (files_stat(efi))
		return EFI_NOT_UEFI;
	*err = rootfs_mount("efivarfs", vars, "efivarfs", EFIVARFS_FLAGS, NULL);
	if (*err)
		return EFI_MOUNT_FAILED;
	*err = read_entry(vars, out, size);
	result = *err ? EFI_NO_ENTRY : EFI_ENTRY;
	if (umount(vars) != 0) {
		*err = -errno;
		return EFI_UNMOUNT_FAILED;
	}
	return result;
}
