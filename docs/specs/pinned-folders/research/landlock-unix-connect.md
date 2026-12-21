# Under a ruleset from `sandbox_restrict_paths`, can a process still connect(2) to a pathname AF_UNIX socket outside the allowed paths?

Checked: 2026-12-21, against Linux 7.3.3 (the pinned kernel, Landlock ABI 11) and this worktree's `org.solibre.sandbox` at 083b305c (branch vibe/config).

## Answer

No. On the pinned kernel, `sandbox_restrict_paths` handles `LANDLOCK_ACCESS_FS_RESOLVE_UNIX` (ABI 9+), and none of its `SANDBOX_PATH_*` rights grants it. So a connect(2) (or a sendmsg(2) with an explicit address) to a pathname socket whose listener was created outside the caller's Landlock domain fails with `EACCES`, wherever the socket is. That includes the config service's socket, because the config service has no Landlock domain. It still fails if R20 adds the config runtime folder with today's rights (READ/WRITE/DEVICE/REMOVE). The sandbox library needs a new right that maps to `LANDLOCK_ACCESS_FS_RESOLVE_UNIX`, and the pinned-folders service needs a rule granting it on the config runtime folder or on the socket.

## Findings

- The kernel is pinned at 7.3.3 [1], and its Landlock reports ABI version 11 (`landlock_abi_version = 11`) [4]. Landlock is built in and first in `CONFIG_LSM` [2].
- `LANDLOCK_ACCESS_FS_RESOLVE_UNIX` (bit 16, ABI 9) "restricts both calls to connect(2) as well as calls to sendmsg(2) with an explicit recipient address" on pathname UNIX sockets. A denial returns `EACCES` [3][5]. It is the last FS right in 7.3.3 (`LANDLOCK_LAST_ACCESS_FS`) [6].
- `LANDLOCK_ACCESS_FS_MAKE_SOCK` covers only creating, renaming or linking a socket file [3]. `LANDLOCK_SCOPE_ABSTRACT_UNIX_SOCKET` (ABI 6) covers only abstract sockets [5]. Neither affects connecting to a pathname socket.
- The project handles the right: `sandbox_paths_handled` adds `FS_RESOLVE_UNIX (1ULL << 16)` when the ABI is 9 or higher [7], and the unit tests expect this for ABI 9–11 [8]. `sandbox_paths_kernel_handled` then widens the mask only while the kernel accepts it [9].
- No project right grants it: `sandbox_paths_access` maps READ to READ_FILE(+READ_DIR), WRITE to WRITE_FILE, DEVICE to IOCTL_DEV and REMOVE to REMOVE_FILE [7]. The public rights are only those four [10]. So no `sandbox_path_rule` can allow resolving a UNIX socket today.
- How the kernel checks it: `hook_unix_find` runs from `unix_find_bsd` via `security_unix_find` [11]. It first clears the requirement for layers where the server socket's creator (`f_cred` of the socket file) is in the same domain as the client, or in a parent of it. If the server has no Landlock domain, nothing is cleared. It then calls `is_access_to_paths_allowed` for `RESOLVE_UNIX` on the socket's path, and returns `-EACCES` if no rule beneath that path grants it [4].
- The config service enters only a seccomp allow-list (R51) and no Landlock ruleset [12]. So, as the server, it has no domain, and a Landlock-sandboxed client gets no exemption.
- Path lookup itself needs no handled right. No Landlock FS access right covers directory traversal or lookup [3], and the UNIX check runs only at `unix_find` on the final socket path [4][11]. Only `RESOLVE_UNIX` is checked.
- No existing client shows the pattern. The only caller of `sandbox_restrict_paths` is the display's device-helper [13], and it does not connect to the config socket. No Landlock-sandboxed process reaches the config socket today.
- On a kernel with ABI 5–8, the right is not handled and the connect would succeed. That does not apply to the pinned 7.3.3 kernel [5][7].

## Sources

1. Kernel pin, `vendor/kernel/org.kernel.linux/get.sh` (`VERSION=7.3.3`), read 2026-12-21.
2. `config/kernel.config` lines 66–69 (`CONFIG_SECURITY_LANDLOCK=y`, `CONFIG_LSM="landlock,..."`), read 2026-12-21.
3. Linux v7.3.3 `include/uapi/linux/landlock.h`, https://raw.githubusercontent.com/gregkh/linux/v7.3.3/include/uapi/linux/landlock.h (the stable maintainer's mirror, at a Makefile showing 7.3.3), read 2026-12-21.
4. Linux v7.3.3 `security/landlock/fs.c` (`unmask_scoped_access`, `hook_unix_find`, around lines 1697–1802) and `security/landlock/syscalls.c` line 175, same mirror, read 2026-12-21.
5. Linux v7.3.3 `Documentation/userspace-api/landlock.rst` ("Abstract UNIX socket (ABI < 6)", "Pathname UNIX sockets (ABI < 9)", the scoping section), same mirror, read 2026-12-21.
6. Linux v7.3.3 `security/landlock/limits.h` line 22, same mirror, read 2026-12-21.
7. `src/commands/org.solibre.sandbox/core/paths.c` (`sandbox_paths_handled`, `sandbox_paths_access`), read 2026-12-21.
8. `src/commands/org.solibre.sandbox/tests/core/test_paths.c` (`handled_set_follows_the_abi`), read 2026-12-21.
9. `src/commands/org.solibre.sandbox/sys/paths.c` (`sandbox_paths_kernel_handled`, `sandbox_restrict_paths`), read 2026-12-21.
10. `src/commands/org.solibre.sandbox/sandbox.h` lines 99–102, read 2026-12-21.
11. Linux v7.3.3 `net/unix/af_unix.c` line 1243 (`security_unix_find`), same mirror, read 2026-12-21.
12. `src/services/org.solibre.config/service/main.cc` (step 6, R51) and `service/sandbox_rules.cc`; there is no `restrict_paths` or Landlock call under `src/services/org.solibre.config/`, read 2026-12-21.
13. `src/services/org.solibre.display/device-helper/sys/sandbox.cc` line 38, the only caller outside the sandbox library, read 2026-12-21.

## Not settled

- The kernel source was read from the stable maintainer's GitHub mirror at tag v7.3.3. git.kernel.org's plain view returned a non-source page to the command-line fetch.
- This was not tested on a running guest.
- How to add the right is a design choice for the spec, for example a new `SANDBOX_PATH_CONNECT` bit, and whether it goes on the folder or on the socket file.
