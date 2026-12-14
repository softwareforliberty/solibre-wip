/*
 * Owners: giving a folder to an identity, and making a service's runtime
 * folder (config-service R54, R55). A thin edge over openat(2), fchown(2) and
 * fchmod(2) that follows no symlink; it returns negative errnos and prints
 * nothing.
 */
#ifndef SYS_OWNERS_H
#define SYS_OWNERS_H

#include <sys/types.h>

/**
 * owners_give() - Give an existing folder an owner, a group and a mode.
 * @path: The folder.
 * @uid: Its owner.
 * @gid: Its group.
 * @mode: Its mode.
 *
 * Follows no symlink: a link at @path, or anything that isn't a folder, is
 * -ENOTDIR (or -ELOOP).
 *
 * Return: 0, or a negative errno.
 */
int owners_give(const char *path, uid_t uid, gid_t gid, mode_t mode);

/**
 * owners_make_folder() - Make a folder match its owner, group and mode.
 * @path: The folder, whose parent exists.
 * @uid: As owners_give() has it.
 * @gid: As owners_give() has it.
 * @mode: As owners_give() has it.
 *
 * Creates the folder when it's missing, removes anything else that is at
 * @path first, and gives it, following no symlink.
 *
 * Return: 0, or a negative errno.
 */
int owners_make_folder(const char *path, uid_t uid, gid_t gid, mode_t mode);

/**
 * owners_ensure_folder() - Keep a folder's contents, and make it match.
 * @path: As owners_make_folder() has it.
 * @uid: As owners_make_folder() has it.
 * @gid: As owners_make_folder() has it.
 * @mode: As owners_make_folder() has it.
 *
 * Creates the folder when it's missing and gives it, following no symlink and
 * removing nothing: a link or a file at @path is -ELOOP or -ENOTDIR, and a
 * folder's contents are left as they are.
 *
 * Return: 0, or a negative errno.
 */
int owners_ensure_folder(const char *path, uid_t uid, gid_t gid, mode_t mode);

#endif /* SYS_OWNERS_H */
