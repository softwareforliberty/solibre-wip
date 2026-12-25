# Which inotify events reach a watch on a file's inode, held only by an O_PATH fd, on Linux 7.3.3?

Checked: 2026-12-25, against Linux 7.3.3 (pin: `vendor/kernel/org.kernel.linux/get.sh`,
`VERSION=7.3.3`). The local `src/` is empty on the host (it lives in a Docker volume), so the
source was read from the v7.3.3 tag of the stable mirror (gregkh/linux on GitHub, Makefile
confirms 7.3.3). Also checked against inotify(7), man-pages 6.20 (2026-09-11).

## Answer

The watch is on the inode, not on the name. Here is what it receives in each case
(mask IN_MOVE_SELF | IN_DELETE_SELF | IN_ATTRIB | IN_CLOSE_WRITE | IN_MODIFY):

| Case | Events on the file's watch | `readlink /proc/self/fd/N` afterwards |
|---|---|---|
| a) rename in its folder | IN_MOVE_SELF | new path |
| b) move to another folder, same fs | IN_MOVE_SELF | new path |
| c) a folder above it renamed | nothing | new path (through the renamed folder) |
| d) last link unlinked, O_PATH fd open | IN_ATTRIB now; IN_DELETE_SELF then IN_IGNORED only when the last dentry reference goes (our O_PATH fd closes) | `<old path> (deleted)` |
| e) another file renamed over its path | IN_ATTRIB now (link count fell to 0); no IN_MOVE_SELF; IN_DELETE_SELF + IN_IGNORED when our O_PATH fd closes | `<old path> (deleted)` |
| f) written in place (open/write/close) | IN_MODIFY (O_TRUNC, each write), IN_CLOSE_WRITE on close (IN_OPEN too, if asked for) | unchanged |
| g) moved to another fs (copy + unlink) | the copy's reads give only IN_OPEN/IN_ACCESS/IN_CLOSE_NOWRITE, if asked for; then as in (d): IN_ATTRIB now, IN_DELETE_SELF + IN_IGNORED when our fd closes | `<old path> (deleted)` |

IN_DELETE_SELF does not arrive at the unlink. It arrives when the inode's last dentry
reference is dropped while i_nlink is 0. The O_PATH fd holds that dentry, so it delays the
event, and so does any other process's open fd on the file. The inotify watch holds only an
inode reference (no dentry), so it does not delay it. So while the app holds the O_PATH fd, a
delete, a rename-over or a cross-fs move shows as **IN_ATTRIB on an inode whose link count is
now 0**. The app has to fstat the fd (st_nlink == 0) or readlink it (" (deleted)" suffix) to
tell a delete from a chmod.

`inotify_add_watch(ifd, "/proc/self/fd/N", mask)` works on an O_PATH fd, without
IN_DONT_FOLLOW. The magic link jumps straight to the file's `f_path`, so it watches that inode
even after a rename or an unlink. You need read permission on the file (MAY_READ). Opening the
file O_PATH does not need it.

## Findings

- A rename sends FS_MOVE_SELF to the moved inode (`fsnotify_inode(source, FS_MOVE_SELF)`).
  FS_RENAME, FS_MOVED_FROM and FS_MOVED_TO go only to the old and new folders. A replaced
  target gets `fsnotify_link_count(target)`, which is FS_ATTRIB, and no MOVE_SELF. [1][2]
- Events that name a folder entry (`inode == NULL`) are matched against the folder's marks
  only, never against the child's inode marks. [3]
- Renaming a folder above the file sends MOVE_SELF only to that folder's inode (the `moved`
  dentry). Nothing reaches the file's inode. [1]
- `vfs_unlink` calls `fsnotify_link_count(target)` (FS_ATTRIB), then `d_delete_notify`. [2]
- `d_delete` turns the dentry negative (`dentry_unlink_inode`) only if `d_lockref.count == 1`.
  Otherwise it only unhashes it (`__d_drop`). [4]
- `dentry_unlink_inode` sends `fsnotify_inoderemove`, which is FS_DELETE_SELF and then clears
  the marks, and inotify's `freeing_mark` sends IN_IGNORED. It does this only
  `if (!inode->i_nlink)`, at the point where the dentry loses its inode: in `d_delete` when the
  caller is the only user, or when the dentry is finally killed (`__dentry_kill`). [4][1][5]
- A rename-over unhashes the target dentry in `__d_move` (`___d_drop(target)`,
  `target->d_hash.pprev = NULL`). `vfs_rename` then drops its reference with
  `dput(new_dentry)`. With our O_PATH fd still holding that dentry, it is not killed until the
  fd closes. [4][2]
- inotify marks pin the inode with `ihold` (`fsnotify_get_inode_ref`). That is an inode
  reference, not a dentry reference, so it does not keep the dentry alive. Marks are cleared
  at `fsnotify_inoderemove`. [6][1]
- An O_PATH open sets `FMODE_PATH` and `FMODE_NONOTIFY`. `fsnotify_file` skips such files, so
  the app's own O_PATH open and close produce no events. [7][1]
- An in-place write: an O_TRUNC open goes through `do_truncate` with `ATTR_SIZE`, which
  `fsnotify_change` maps to FS_MODIFY. `fsnotify_close` gives FS_CLOSE_WRITE when the file was
  open for writing. Changes through mmap are not reported. [2][7][1][8]
- `inotify_add_watch` resolves the path with `user_path_at` and `LOOKUP_FOLLOW` (unless
  IN_DONT_FOLLOW is set), then checks `path_permission(path, MAY_READ)`. [9]
- `/proc/<pid>/fd/N` resolves through `proc_pid_get_link`, then `proc_fd_link`
  (`*path = fd_file->f_path`), then `nd_jump_link`. That fails only under
  LOOKUP_NO_MAGICLINKS, NO_XDEV or a scoped lookup, and `user_path_at` sets none of them. [10][11][2]
- readlink on the fd uses `d_path(&f_path)`. That walks the dentry's current parents (so a
  renamed folder shows its new name) and adds " (deleted)" when `d_unlinked(dentry)` (unhashed
  and not root). The dentry of a moved file is rehashed under its new name, so it gets no
  suffix. [12][10][4]
- inotify(7) agrees: IN_MOVE_SELF means "Watched file/directory was itself moved", IN_ATTRIB
  includes link count, and IN_DELETE_SELF is followed by IN_IGNORED. It says nothing about
  open fds delaying IN_DELETE_SELF. The kernel code settles that. [8]

How stable this is: the code read above is all at 7.3.3. The same structure (MOVE_SELF from
`fsnotify_move`, ATTRIB on link-count change, DELETE_SELF from `dentry_unlink_inode` when
nlink is 0) is long-standing, but I did not diff it against other versions.

## Sources

1. `include/linux/fsnotify.h` at v7.3.3 (`fsnotify_move`, `fsnotify_link_count`, `fsnotify_inoderemove`, `fsnotify_file`, `fsnotify_change`, `fsnotify_close`), https://raw.githubusercontent.com/gregkh/linux/v7.3.3/include/linux/fsnotify.h, read 2026-12-25.
2. `fs/namei.c` at v7.3.3 (`vfs_unlink` lines 5622-5666, `vfs_rename` lines 6200-6245, `nd_jump_link` line 1168, `handle_truncate` line 4300), same mirror, read 2026-12-25.
3. `fs/notify/fsnotify.c` at v7.3.3 (`fsnotify()` lines 495-531, `__fsnotify_inode_delete`), same mirror, read 2026-12-25.
4. `fs/dcache.c` at v7.3.3 (`dentry_unlink_inode` line 457, `__dentry_kill` around line 800, `retain_dentry` line 864, `d_delete` line 2693, `__d_move` line 3061), same mirror, read 2026-12-25.
5. `fs/notify/inotify/inotify_fsnotify.c` at v7.3.3 (`inotify_freeing_mark`), same mirror, read 2026-12-25.
6. `fs/notify/mark.c` at v7.3.3 (`fsnotify_get_inode_ref`, `fsnotify_update_iref`), same mirror, read 2026-12-25.
7. `fs/open.c` at v7.3.3 (O_PATH sets `FMODE_PATH`, `FMODE_NONOTIFY` at line 947; `do_truncate` `ATTR_SIZE`), same mirror, read 2026-12-25.
8. inotify(7), man-pages 6.20 (2026-09-11), https://man7.org/linux/man-pages/man7/inotify.7.html, read 2026-12-25.
9. `fs/notify/inotify/inotify_user.c` at v7.3.3 (`inotify_find_inode` line 372, `inotify_add_watch` lines 717-756), same mirror, read 2026-12-25.
10. `fs/proc/base.c` at v7.3.3 (`proc_pid_get_link`, `do_proc_readlink`), same mirror, read 2026-12-25.
11. `fs/proc/fd.c` at v7.3.3 (`proc_fd_link` line 174), same mirror, read 2026-12-25.
12. `fs/d_path.c` at v7.3.3 (`d_path` lines 265-296), same mirror, read 2026-12-25.

## Not settled

- Nothing here was observed by running it: every row comes from reading the code. A QEMU
  test of rows (a) to (g) would confirm the order of events in practice.
- Filesystems that set FS_RENAME_DOES_D_MOVE or have their own `d_iput`/`d_delete` (network
  or FUSE filesystems) may behave differently. Only the generic VFS path was read.
- Row (g) assumes the mover first gets EXDEV from rename (which sends no events), then copies
  and unlinks. That is what a copy-then-unlink move means, but no particular `mv` was read.
- A "safe save" made with `renameat2(RENAME_EXCHANGE)` instead of a plain rename would give
  our inode IN_MOVE_SELF (it moves to the temp name), not IN_ATTRIB. This follows from
  `vfs_rename` [2] but was not asked about.
