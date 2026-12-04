# Can an overlay's lowerdir be another overlay's merged dir (store seed -> checkout overlay -> gate copy overlay) inside a long-lived Docker Desktop container with CAP_SYS_ADMIN, do directory renames in the top layer work, what are the limits, and can the upper sit on one named volume while the lower is on another?

Checked: 2026-12-04, by experiment on Docker Desktop server 29.9.3, VM kernel
7.0.14-linuxkit (aarch64), image ubuntu:24.04
(sha256:2198e4c6...), and against the Linux v7.0 sources and
Documentation/filesystems/overlayfs.rst.

## Answer

Yes, for exactly two levels. An overlay whose lowerdir is another overlay's
merged dir mounts and works: lower on one named volume, upper and work on
another named volume. A third level is refused. The kernel's maximum
stacking depth is 2, so store seed -> checkout overlay -> gate-copy overlay is
the deepest stack allowed. Nothing can go on top of the gate copy. A layer
that is itself on the container's own overlay root uses up one level.

With the defaults (redirect_dir off), `rename(2)` of a directory that comes
from a lower layer fails with EXDEV. `mv` copes by copying the whole tree, so
builds still work, but they pay for the copy. A program that calls
`rename(2)` itself and does not handle EXDEV fails. Mounting each layer with
`redirect_dir=on` makes those renames real renames, and that works in the
stacked layer too.

The upperdir cannot be on the container's own overlay root. It must be on a
volume (ext4) or a tmpfs. Index and nfs_export stay off: they are off by
default, and asking for them falls back to off in this container.

Writing to the checkout overlay while a gate-copy overlay is mounted on top
of it is undefined behaviour by the kernel's rules, even though it appeared
to work in the test.

## Findings

- **Two-level stacking mounts.** The test mounted L1 (lowerdir=`/store/seed`
  on volume A, upper and work on volume B), then L2 (lowerdir=L1's merged
  dir, upper and work on volume B). Both mounted with `--cap-add SYS_ADMIN`
  under Docker's default seccomp profile, with no warning in dmesg. L2 showed
  the seed's files and L1's changes. Writes, `rm -rf`, symlinks, hard links,
  chmod and copy-up in L2 worked, and they left L1 and the seed unchanged.
  [1]
- **Seccomp: the default profile is enough for overlay mounts.** `mount` is
  in its CAP_SYS_ADMIN group, so `seccomp=unconfined` was not used. The custom
  profile (the default plus `pivot_root`) allows everything the default does.
  `--cap-add SYSLOG` was added only to read dmesg. [1][6]
- **Depth limit: 2.** Mounting L3 with lowerdir=L2's merged dir fails with
  EINVAL and the dmesg line `overlayfs: maximum fs stacking depth exceeded`.
  [1] In the code, `FILESYSTEM_MAX_STACK_DEPTH` is 2 [3]. `ovl_get_lowerstack`
  takes the deepest lower layer's depth, adds 1, and refuses anything over
  2 [4]. The docs say "The lower filesystem can even be another overlayfs."
  [2]
- **The container root counts as a level.** The container's `/` is an overlay
  from containerd's overlayfs snapshotter. An overlay with its lowerdir on
  `/` mounted. An overlay stacked on top of that one was refused with the
  same "maximum fs stacking depth exceeded" error. So the seed, every upper
  and every work dir must be on volumes (or a tmpfs), not on the container's
  own filesystem. [1]
- **The upperdir cannot be on the container root.** An upperdir on `/` fails
  with `overlay: filesystem on /rootup/u not supported as upperdir`. [1]
- **Upper on a volume with the lower on another volume works.** Both Docker
  Desktop named volumes are the same VM ext4 disk (`/dev/vda1` showed for
  both mounts). An upper on a tmpfs over L1's merged dir also worked. [1] The
  docs require an upper filesystem with trusted.* or user.* xattrs and a valid
  d_type, so NFS is not suitable. [2] The mounts show `nouserxattr`, so
  trusted.* xattrs are used, and they need CAP_SYS_ADMIN. [1]
- **Directory rename with the defaults: EXDEV.** The module parameters are
  `redirect_dir=N`, `redirect_always_follow=Y`, `index=N`, `nfs_export=N`,
  `xino_auto=N` and `metacopy=N`. [1] In L1 and in stacked L2, `rename(2)` on
  a directory from a lower layer gave "Invalid cross-device link". Renaming a
  file, or a directory made in the upper layer, worked. `mv` fell back to a
  recursive copy plus a whiteout: the upper ended up holding a full copy of
  the renamed tree. [1] The docs describe the same thing: "If this feature is
  disabled, then rename(2) on a lower or merged directory will fail with
  EXDEV", and "mv(1) for example recursively copies the directory tree". [2]
- **Directory rename with `redirect_dir=on`, stacked: works.** With L1 and L2
  both mounted `redirect_dir=on`, `rename(2)` worked in both. That included
  a rename in L2 of a directory that L1 had already renamed by redirect, and
  a move of a lower subdir to the top level. The upper held only an empty
  directory plus the redirect and a whiteout, with no copied files. Remounting
  both layers from the upper dirs kept the tree. Remounting L2 without
  `redirect_dir=on` still showed the renamed tree, because "off" means
  "follow" when `redirect_always_follow=Y`. [1][2]
- **Index and NFS export stay off.** `index=on` and `nfs_export=on` are
  accepted, but they fall back. The dmesg lines are `upper fs does not
  support file handles, falling back to index=off.` and `NFS export requires
  "index=on", falling back to nfs_export=off.` [1] In the code,
  `ovl_can_decode_fh` returns 0 when the mounter lacks CAP_DAC_READ_SEARCH,
  which Docker does not grant by default. [5] With index off, copying up a
  hard-linked file breaks the link. [2] In the test, a hard link made inside
  L2 kept a link count of 2. [1]
- **No xino warning, but stat values are not uniform.** No xino line appeared
  in the mount options or in dmesg. A file had the same st_ino in the seed,
  L1 and L2 (474146), and after copy-up. But in L2 a directory showed
  st_dev 80 while its files showed st_dev 82. [1] The docs' table says that
  when the layers are not on the same fs and xino is off, st_dev is not
  uniform and st_ino is not persistent for directories. [2] A stacked lower is
  a different fs from the upper, so this case applies. Tools that compare
  st_dev, such as `find -xdev` or `du -x`, may treat L2 as more than one
  filesystem.
- **Writing to the lower while the top layer is mounted.** Files and
  directories made in L1 while L2 was mounted showed up in L2. [1] But the
  kernel docs say: "Changes to the underlying filesystems while part of a
  mounted overlay filesystem are not allowed. If the underlying filesystem
  is changed, the behavior of the overlay is undefined, though it will not
  result in a crash or deadlock." Offline changes to a lower are allowed only
  if redirect_dir, index, xino and metacopy were never used. [2] Using the
  same dir as one overlay's lowerdir and another's upperdir or workdir gives
  the dmesg warning `lowerdir is in-use as upperdir/workdir of another
  mount, accessing files from both mounts will result in undefined
  behavior.` [1]
- **L1's mount point can be unmounted while L2 is up.** `umount` of L1's
  merged dir returned 0 while L2 was mounted on it, and L2 went on working.
  The overlay keeps its own reference to its layers. [1]

## Sources

1. Experiment: `docker run --rm --name myfoss-os-research-ovl --cap-add SYS_ADMIN [--cap-add SYSLOG]` with the default seccomp profile, on ubuntu:24.04, with volumes `myfoss-os-research-ovl-store` and `myfoss-os-research-ovl-co`. Run 2026-12-04, three runs. The volumes were then removed and no container is left.
2. Linux v7.0 Documentation/filesystems/overlayfs.rst, https://raw.githubusercontent.com/torvalds/linux/v7.0/Documentation/filesystems/overlayfs.rst ("Upper and Lower", "Inode properties", "Renaming directories", "redirect_dir", "index", "xino", "Changes to underlying filesystems"), read 2026-12-04.
3. Linux v7.0 include/linux/fs.h line 299, `#define FILESYSTEM_MAX_STACK_DEPTH 2`, read 2026-12-04.
4. Linux v7.0 fs/overlayfs/super.c, `ovl_get_lowerstack` (`sb->s_stack_depth++` and the "maximum fs stacking depth exceeded" check, around line 1206), and the index fallback around line 788, read 2026-12-04.
5. Linux v7.0 fs/overlayfs/util.c, `ovl_can_decode_fh` (line 80: returns 0 without CAP_DAC_READ_SEARCH), read 2026-12-04.
6. .vibes/two-instances/research/bwrap-in-docker.md (the default profile's CAP_SYS_ADMIN group includes mount, and the custom profile adds pivot_root).

## Not settled

- Tested in a short-lived container, not a long-lived one. The kernel and the
  capabilities are the same, so the result should not depend on how long the
  container lives. The custom seccomp profile itself was not loaded; the
  default profile, which it contains, was enough.
- How a real build fares under the undefined-behaviour rule is not known: for
  example, a checkout overlay that changes while a gate copy is mounted on
  it. The test saw no failure, but the kernel makes no promise. Whether to
  freeze or snapshot the checkout layer before stacking on it is a design
  choice.
- Whether the toolchain in this project calls `rename(2)` on directories
  without handling EXDEV was not checked. Mounting with `redirect_dir=on`
  avoids the question. The cost is that the lower tree may then not be
  changed offline.
