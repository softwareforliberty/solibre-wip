/* Covers: filesystem-hierarchy R26 */
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../../../src/org.solibre.init/sys/rootfs.h"
#include "../check.h"

#define FOLDER_MODE 0755

static char root[256];

/* Builds root/name in path. */
static void under_root(char *path, size_t size, const char *name)
{
	snprintf(path, size, "%s/%s", root, name);
}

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

	under_root(path, sizeof(path), "a/b/c");
	CHECK(rootfs_mkdir_parents(path, FOLDER_MODE) == 0);
	CHECK(S_ISDIR(mode_of(path)));
	under_root(path, sizeof(path), "a/b");
	CHECK(S_ISDIR(mode_of(path)));
}

static void creates_folders_with_the_given_mode(void)
{
	char path[300];

	under_root(path, sizeof(path), "m/n");
	CHECK(rootfs_mkdir_parents(path, FOLDER_MODE) == 0);
	CHECK((mode_of(path) & 07777) == FOLDER_MODE);
}

static void leaves_an_existing_folder_and_its_contents_alone(void)
{
	char path[300];
	char file[320];
	int fd;

	under_root(path, sizeof(path), "keep");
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

	under_root(path, sizeof(path), "file");
	fd = open(path, O_CREAT | O_WRONLY, 0600);
	CHECK(fd >= 0);
	close(fd);

	CHECK(rootfs_mkdir_parents(path, FOLDER_MODE) == -ENOTDIR);
}

static void fails_with_not_a_directory_when_a_parent_is_a_file(void)
{
	char path[300];

	under_root(path, sizeof(path), "file/below");
	CHECK(rootfs_mkdir_parents(path, FOLDER_MODE) == -ENOTDIR);
}

static void does_not_follow_a_symlink_in_the_way(void)
{
	char link[300];
	char target[300];

	under_root(target, sizeof(target), "a");
	under_root(link, sizeof(link), "link");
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

/* The first argument is the directory the test may write under. */
int main(int argc, char **argv)
{
	snprintf(root, sizeof(root), "%s/rootfs.XXXXXX",
		 argc > 1 ? argv[1] : ".");
	if (!mkdtemp(root)) {
		printf("cannot make a test directory\n");
		return 1;
	}
	umask(0);
	creates_the_folder_and_its_missing_parents();
	creates_folders_with_the_given_mode();
	leaves_an_existing_folder_and_its_contents_alone();
	fails_with_not_a_directory_when_a_file_is_in_the_way();
	fails_with_not_a_directory_when_a_parent_is_a_file();
	does_not_follow_a_symlink_in_the_way();
	fails_on_a_path_that_does_not_fit();
	return check_status();
}
