/* Covers: config-server R54, R55; desktop R3 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../../../src/org.solibre.init/sys/owners.h"
#include "../../support/check.h"
#include "scratch.h"

#define PATH_BYTES 512
#define CONFIG_UID 4103
#define CONFIG_GID 4104
#define FOLDER_MODE 0755
#define LONG_PARENT 300

static char root[256];

/* The path of name under the scratch folder. */
static void path_of(const char *name, char *path, size_t size)
{
	scratch_path_under(root, path, size, name);
}

/* What lstat says of name, or all zeroes when it is missing. */
static struct stat stat_of(const char *name)
{
	char path[PATH_BYTES];
	struct stat st = { 0 };

	path_of(name, path, sizeof(path));
	if (lstat(path, &st))
		memset(&st, 0, sizeof(st));
	return st;
}

static void gives_a_folder_its_owner_group_and_mode(void)
{
	char path[PATH_BYTES];
	struct stat st;

	path_of("given", path, sizeof(path));
	CHECK(!mkdir(path, 0700));

	CHECK(owners_give(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) == 0);

	st = stat_of("given");
	CHECK(S_ISDIR(st.st_mode));
	CHECK(st.st_uid == CONFIG_UID);
	CHECK(st.st_gid == CONFIG_GID);
	CHECK((st.st_mode & 07777) == FOLDER_MODE);
}

static void refuses_a_missing_path_a_file_and_a_link(void)
{
	char path[PATH_BYTES];
	char target[PATH_BYTES];
	struct stat st;

	path_of("missing", path, sizeof(path));
	CHECK(owners_give(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      -ENOENT);
	path_of("plain", path, sizeof(path));
	scratch_write_file(path, "x");
	CHECK(owners_give(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      -ENOTDIR);
	path_of("real", target, sizeof(target));
	CHECK(!mkdir(target, 0700));
	path_of("link", path, sizeof(path));
	CHECK(!symlink(target, path));

	CHECK(owners_give(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) < 0);

	/* What the link points to is as it was. */
	st = stat_of("real");
	CHECK(st.st_uid == getuid());
	CHECK((st.st_mode & 07777) == 0700);
}

static void makes_a_missing_folder_with_its_owner_and_mode(void)
{
	char path[PATH_BYTES];
	struct stat st;

	path_of("made", path, sizeof(path));

	CHECK(owners_make_folder(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      0);

	st = stat_of("made");
	CHECK(S_ISDIR(st.st_mode));
	CHECK(st.st_uid == CONFIG_UID);
	CHECK(st.st_gid == CONFIG_GID);
	CHECK((st.st_mode & 07777) == FOLDER_MODE);
}

static void fixes_the_owner_and_mode_of_a_folder_that_is_there(void)
{
	char path[PATH_BYTES];
	char inside[PATH_BYTES];
	struct stat st;

	path_of("there", path, sizeof(path));
	CHECK(!mkdir(path, 0777));
	path_of("there/kept", inside, sizeof(inside));
	scratch_write_file(inside, "x");

	CHECK(owners_make_folder(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      0);

	st = stat_of("there");
	CHECK(st.st_uid == CONFIG_UID);
	CHECK((st.st_mode & 07777) == FOLDER_MODE);
	CHECK(stat_of("there/kept").st_size == 1);
}

static void replaces_a_file_or_a_link_at_the_path_by_a_folder(void)
{
	char path[PATH_BYTES];
	char target[PATH_BYTES];

	path_of("file", path, sizeof(path));
	scratch_write_file(path, "x");
	CHECK(owners_make_folder(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      0);
	CHECK(S_ISDIR(stat_of("file").st_mode));

	path_of("elsewhere", target, sizeof(target));
	CHECK(!mkdir(target, 0700));
	path_of("link2", path, sizeof(path));
	CHECK(!symlink(target, path));
	CHECK(owners_make_folder(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      0);
	CHECK(S_ISDIR(stat_of("link2").st_mode));
	/* The link's target is neither removed nor given. */
	CHECK((stat_of("elsewhere").st_mode & 07777) == 0700);
	CHECK(stat_of("elsewhere").st_uid == getuid());
}

static void refuses_a_path_whose_parent_is_missing_or_has_no_parent(void)
{
	char path[PATH_BYTES];

	path_of("no-parent/child", path, sizeof(path));
	CHECK(owners_make_folder(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      -ENOENT);
	CHECK(owners_make_folder("bare", CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      -EINVAL);
	CHECK(owners_make_folder("/top", CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      -EINVAL);
}

static void refuses_a_parent_path_that_does_not_fit(void)
{
	char path[PATH_BYTES];

	memset(path, 'p', LONG_PARENT);
	path[0] = '/';
	memcpy(path + LONG_PARENT, "/child", sizeof("/child"));

	CHECK(owners_make_folder(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      -ENAMETOOLONG);
}

static void ensures_a_missing_folder_with_its_owner_and_mode(void)
{
	char path[PATH_BYTES];
	struct stat st;

	path_of("ensured", path, sizeof(path));

	CHECK(owners_ensure_folder(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      0);

	st = stat_of("ensured");
	CHECK(S_ISDIR(st.st_mode));
	CHECK(st.st_uid == CONFIG_UID);
	CHECK(st.st_gid == CONFIG_GID);
	CHECK((st.st_mode & 07777) == FOLDER_MODE);
}

static void ensure_corrects_a_folder_and_leaves_its_contents(void)
{
	char path[PATH_BYTES];
	char inside[PATH_BYTES];
	struct stat st;

	path_of("corrected", path, sizeof(path));
	CHECK(!mkdir(path, 0777));
	path_of("corrected/kept", inside, sizeof(inside));
	scratch_write_file(inside, "x");

	CHECK(owners_ensure_folder(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      0);

	st = stat_of("corrected");
	CHECK(st.st_uid == CONFIG_UID);
	CHECK((st.st_mode & 07777) == FOLDER_MODE);
	CHECK(stat_of("corrected/kept").st_size == 1);
}

static void ensure_removes_nothing_and_follows_no_link(void)
{
	char path[PATH_BYTES];
	char target[PATH_BYTES];

	path_of("in-the-way", path, sizeof(path));
	scratch_write_file(path, "x");
	CHECK(owners_ensure_folder(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      -ENOTDIR);
	CHECK(stat_of("in-the-way").st_size == 1);

	path_of("ensure-target", target, sizeof(target));
	CHECK(!mkdir(target, 0700));
	path_of("ensure-link", path, sizeof(path));
	CHECK(!symlink(target, path));
	CHECK(owners_ensure_folder(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) <
	      0);
	CHECK(S_ISLNK(stat_of("ensure-link").st_mode));
	CHECK(stat_of("ensure-target").st_uid == getuid());
	CHECK((stat_of("ensure-target").st_mode & 07777) == 0700);
}

static void ensure_refuses_a_path_with_no_parent_or_a_long_one(void)
{
	char path[PATH_BYTES];

	CHECK(owners_ensure_folder("bare", CONFIG_UID, CONFIG_GID,
				   FOLDER_MODE) == -EINVAL);
	CHECK(owners_ensure_folder("/top", CONFIG_UID, CONFIG_GID,
				   FOLDER_MODE) == -EINVAL);
	path_of("no-parent/child", path, sizeof(path));
	CHECK(owners_ensure_folder(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      -ENOENT);
	memset(path, 'p', LONG_PARENT);
	path[0] = '/';
	memcpy(path + LONG_PARENT, "/child", sizeof("/child"));
	CHECK(owners_ensure_folder(path, CONFIG_UID, CONFIG_GID, FOLDER_MODE) ==
	      -ENAMETOOLONG);
}

int main(int argc, char **argv)
{
	scratch_enter(root, sizeof(root), "owners", argc, argv);
	gives_a_folder_its_owner_group_and_mode();
	refuses_a_missing_path_a_file_and_a_link();
	makes_a_missing_folder_with_its_owner_and_mode();
	fixes_the_owner_and_mode_of_a_folder_that_is_there();
	replaces_a_file_or_a_link_at_the_path_by_a_folder();
	refuses_a_path_whose_parent_is_missing_or_has_no_parent();
	refuses_a_parent_path_that_does_not_fit();
	ensures_a_missing_folder_with_its_owner_and_mode();
	ensure_corrects_a_folder_and_leaves_its_contents();
	ensure_removes_nothing_and_follows_no_link();
	ensure_refuses_a_path_with_no_parent_or_a_long_one();
	return check_status();
}
