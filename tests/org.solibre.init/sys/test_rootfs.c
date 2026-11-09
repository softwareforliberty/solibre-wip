/* Covers: filesystem-hierarchy R26, R28 */
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <string.h>
#include <unistd.h>

#include "../../../src/org.solibre.init/sys/rootfs.h"
#include "../check.h"
#include "scratch.h"

#define FOLDER_MODE 0755

static char root[256];

static mode_t mode_of(const char *path)
{
	struct stat st;

	if (lstat(path, &st) != 0)
		return 0;
	return st.st_mode;
}

static void creates_the_folder_and_its_missing_parents(void)
{
	char path[300];

	scratch_path_under(root, path, sizeof(path), "a/b/c");
	CHECK(rootfs_mkdir_parents(path, FOLDER_MODE) == 0);
	CHECK(S_ISDIR(mode_of(path)));
	scratch_path_under(root, path, sizeof(path), "a/b");
	CHECK(S_ISDIR(mode_of(path)));
}

static void creates_folders_with_the_given_mode(void)
{
	char path[300];

	scratch_path_under(root, path, sizeof(path), "m/n");
	CHECK(rootfs_mkdir_parents(path, FOLDER_MODE) == 0);
	CHECK((mode_of(path) & 07777) == FOLDER_MODE);
}

static void leaves_an_existing_folder_and_its_contents_alone(void)
{
	char path[300];
	char file[320];
	int fd;

	scratch_path_under(root, path, sizeof(path), "keep");
	CHECK(rootfs_mkdir_parents(path, FOLDER_MODE) == 0);
	snprintf(file, sizeof(file), "%s/inside", path);
	fd = open(file, O_CREAT | O_WRONLY, 0600);
	CHECK(fd >= 0);
	close(fd);

	CHECK(rootfs_mkdir_parents(path, FOLDER_MODE) == 0);
	CHECK(S_ISREG(mode_of(file)));
}

static void fails_with_not_a_directory_when_a_file_is_in_the_way(void)
{
	char path[300];
	int fd;

	scratch_path_under(root, path, sizeof(path), "file");
	fd = open(path, O_CREAT | O_WRONLY, 0600);
	CHECK(fd >= 0);
	close(fd);

	CHECK(rootfs_mkdir_parents(path, FOLDER_MODE) == -ENOTDIR);
}

static void fails_with_not_a_directory_when_a_parent_is_a_file(void)
{
	char path[300];
	char file[300];
	int fd;

	scratch_path_under(root, file, sizeof(file), "parent-file");
	fd = open(file, O_CREAT | O_WRONLY, 0600);
	CHECK(fd >= 0);
	close(fd);

	scratch_path_under(root, path, sizeof(path), "parent-file/below");
	CHECK(rootfs_mkdir_parents(path, FOLDER_MODE) == -ENOTDIR);
}

static void does_not_follow_a_symlink_in_the_way(void)
{
	char link[300];
	char target[300];

	scratch_path_under(root, target, sizeof(target), "link-target");
	CHECK(mkdir(target, FOLDER_MODE) == 0);
	scratch_path_under(root, link, sizeof(link), "link");
	CHECK(symlink(target, link) == 0);

	CHECK(rootfs_mkdir_parents(link, FOLDER_MODE) == -ENOTDIR);
}

static void fails_on_a_path_that_does_not_fit(void)
{
	char path[1200];

	memset(path, 'x', sizeof(path) - 1);
	path[0] = '/';
	path[sizeof(path) - 1] = '\0';
	CHECK(rootfs_mkdir_parents(path, FOLDER_MODE) == -ENAMETOOLONG);
}

static void make_dir(const char *path)
{
	CHECK(mkdir(path, 0755) == 0);
}

static void make_file(const char *path)
{
	int fd = open(path, O_CREAT | O_WRONLY, 0600);

	CHECK(fd >= 0);
	close(fd);
}

/* Makes a folder holding a file, a nested folder with a file, and a
 * symlink to target. */
static void fill(const char *dir, const char *target)
{
	char path[400];

	make_dir(dir);
	snprintf(path, sizeof(path), "%s/file", dir);
	make_file(path);
	snprintf(path, sizeof(path), "%s/sub", dir);
	make_dir(path);
	snprintf(path, sizeof(path), "%s/sub/inner", dir);
	make_file(path);
	snprintf(path, sizeof(path), "%s/link", dir);
	CHECK(symlink(target, path) == 0);
}

static void deletes_everything_below_the_folder_but_not_the_folder(void)
{
	char dir[300];
	char kept[300];
	char path[400];
	char failed[300];

	scratch_path_under(root, dir, sizeof(dir), "wipe");
	scratch_path_under(root, kept, sizeof(kept), "kept");
	make_dir(kept);
	snprintf(path, sizeof(path), "%s/keep-me", kept);
	make_file(path);
	fill(dir, kept);

	CHECK(rootfs_delete_below(dir, failed, sizeof(failed)) == 0);
	CHECK(S_ISDIR(mode_of(dir)));
	snprintf(path, sizeof(path), "%s/file", dir);
	CHECK(mode_of(path) == 0);
	snprintf(path, sizeof(path), "%s/sub", dir);
	CHECK(mode_of(path) == 0);
	snprintf(path, sizeof(path), "%s/link", dir);
	CHECK(mode_of(path) == 0);
	snprintf(path, sizeof(path), "%s/keep-me", kept);
	CHECK(S_ISREG(mode_of(path)));
}

/* Makes dir and `levels` folders nested below it, one inside the other. */
static void nest(const char *dir, int levels, char *deepest, size_t size)
{
	make_dir(dir);
	snprintf(deepest, size, "%s", dir);
	for (int i = 0; i < levels; i++) {
		size_t used = strlen(deepest);

		snprintf(deepest + used, size - used, "/d");
		make_dir(deepest);
	}
}

static void deletes_folders_nested_15_levels_below(void)
{
	char dir[300];
	char deepest[600];
	char failed[300];

	scratch_path_under(root, dir, sizeof(dir), "deep15");
	nest(dir, 15, deepest, sizeof(deepest));

	CHECK(rootfs_delete_below(dir, failed, sizeof(failed)) == 0);
	CHECK(mode_of(deepest) == 0);
}

static void fails_with_eloop_for_a_folder_nested_16_levels_below(void)
{
	char dir[300];
	char deepest[600];
	char failed[600];

	scratch_path_under(root, dir, sizeof(dir), "deep16");
	nest(dir, 16, deepest, sizeof(deepest));

	CHECK(rootfs_delete_below(dir, failed, sizeof(failed)) == -ELOOP);
	CHECK_STR(failed, deepest); // the folder it could not enter
}

static void names_the_folder_it_cannot_open(void)
{
	char dir[300];
	char failed[300];

	scratch_path_under(root, dir, sizeof(dir), "missing");
	CHECK(rootfs_delete_below(dir, failed, sizeof(failed)) == -ENOENT);
	CHECK_STR(failed, dir);
}

static void fails_with_not_a_directory_for_a_file(void)
{
	char file[300];
	char failed[300];

	scratch_path_under(root, file, sizeof(file), "plain");
	make_file(file);

	CHECK(rootfs_delete_below(file, failed, sizeof(failed)) == -ENOTDIR);
	CHECK_STR(failed, file);
}

static void fails_with_name_too_long_when_the_path_does_not_fit(void)
{
	char dir[300];
	char deepest[600];
	char name[256];
	char failed[600];

	memset(name, 'n', 250);
	name[250] = '\0';
	scratch_path_under(root, dir, sizeof(dir), "long-names");
	make_dir(dir);
	snprintf(deepest, sizeof(deepest), "%s/%s", dir, name);
	make_dir(deepest);
	snprintf(deepest + strlen(deepest), sizeof(deepest) - strlen(deepest),
		 "/%s", name);
	make_dir(deepest);

	CHECK(rootfs_delete_below(dir, failed, sizeof(failed)) ==
	      -ENAMETOOLONG);
}

static void rootfs_mount_fails_with_a_negative_errno(void)
{
	char missing[300];

	scratch_path_under(root, missing, sizeof(missing), "no-such-mount-point");
	CHECK(rootfs_mount("none", missing, "tmpfs", 0, NULL) < 0);
}

static void rootfs_move_mount_fails_with_a_negative_errno(void)
{
	char missing[300];

	scratch_path_under(root, missing, sizeof(missing), "no-such-mount-point");
	CHECK(rootfs_move_mount(missing, missing) < 0);
}

static void rootfs_switch_to_fails_with_enoent_for_a_missing_folder(void)
{
	char missing[300];

	scratch_path_under(root, missing, sizeof(missing), "no-such-mount-point");
	CHECK(rootfs_switch_to(missing) == -ENOENT);
}

/* The first argument is the directory the test may write under. */
int main(int argc, char **argv)
{
	if (scratch_make_root(root, sizeof(root), "rootfs", argc, argv))
		return 1;
	umask(0);
	creates_the_folder_and_its_missing_parents();
	creates_folders_with_the_given_mode();
	leaves_an_existing_folder_and_its_contents_alone();
	fails_with_not_a_directory_when_a_file_is_in_the_way();
	fails_with_not_a_directory_when_a_parent_is_a_file();
	does_not_follow_a_symlink_in_the_way();
	fails_on_a_path_that_does_not_fit();
	deletes_everything_below_the_folder_but_not_the_folder();
	deletes_folders_nested_15_levels_below();
	fails_with_eloop_for_a_folder_nested_16_levels_below();
	names_the_folder_it_cannot_open();
	fails_with_not_a_directory_for_a_file();
	fails_with_name_too_long_when_the_path_does_not_fit();
	rootfs_mount_fails_with_a_negative_errno();
	rootfs_move_mount_fails_with_a_negative_errno();
	rootfs_switch_to_fails_with_enoent_for_a_missing_folder();
	return check_status();
}
