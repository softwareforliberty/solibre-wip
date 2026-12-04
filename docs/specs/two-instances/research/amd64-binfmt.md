# Can an arm64 container run an amd64 rootfs's x86-64 programs through Docker Desktop's binfmt_misc handler, with no `--platform linux/amd64` container?

Checked: 2026-12-04, against Docker Desktop on this machine (server 29.9.3,
linux/arm64, kernel 7.0.14-linuxkit) and the kernel binfmt_misc docs.

## Answer

Yes. In an ordinary (not privileged) arm64 container, `chroot` into an
extracted x86-64 root filesystem ran its x86-64 programs: `uname -m` gave
`x86_64`. The Docker Desktop VM's binfmt_misc entry for x86-64 (flags POCF,
so F is set) handled them. On this machine that entry runs QEMU user-mode
(`/usr/bin/qemu-x86_64`), not Rosetta. The interpreter does not have to be in
the container or in the rootfs.

## Findings

- The VM has x86-64 binfmt_misc entries `x86_64` (interpreter
  `/usr/bin/qemu-x86_64`), `rosetta` (`/run/rosetta/rosetta`) and
  `rosetta-wrapper` (`/usr/bin/rosetta-wrapper`). All three have the same
  ELF x86-64 magic and mask, and the flags `POCF`. Seen by mounting
  binfmt_misc in a throwaway privileged container. [1]
- binfmt_misc is not mounted inside an ordinary container, but the kernel
  still applies the VM's entries to execs made in it. [1]
- An ordinary arm64 `alpine` container (`uname -m` gives `aarch64`)
  downloaded the Alpine 3.22.0 x86_64 minirootfs and ran
  `chroot rf /bin/uname -m`, which printed `x86_64`. A dynamically linked
  musl program and `ld-musl-x86_64.so.1 --version` also ran. Neither
  `/usr/bin/qemu-x86_64` nor `/run/rosetta` exists in that rootfs. [1]
- The running x86-64 process had `/proc/<pid>/exe` =
  `/usr/bin/qemu-x86_64` and the cmdline
  `/usr/bin/qemu-x86_64 /bin/sleep sleep 3`, so the `x86_64` QEMU entry
  served it, not Rosetta. [1]
- The kernel docs say F "opens the binary as soon as the emulation is
  installed", so the emulator stays usable across mount-namespace and chroot
  changes. That is why the interpreter can be missing from both the
  container and the rootfs. When several entries match, "later added
  entries are matched first". [2]
- Docker's settings docs say "Use Rosetta for x86_64/amd64 emulation on
  Apple Silicon" is off by default. This machine's settings-store.json has
  no Rosetta key, so it uses the default. That fits QEMU serving the exec. [3]

## Sources

1. Read-only experiments on this machine's Docker Desktop, 2026-12-04. Each
   used a `--rm` container named `myfoss-os-research-*`: `docker version`;
   `mount -t binfmt_misc` and `cat` of each entry in a privileged alpine
   container; a chroot test in an ordinary alpine container using
   https://dl-cdn.alpinelinux.org/alpine/v3.22/releases/x86_64/alpine-minirootfs-3.22.0-x86_64.tar.gz
2. Linux kernel docs, "Kernel Support for miscellaneous Binary Formats
   (binfmt_misc)", https://docs.kernel.org/admin-guide/binfmt-misc.html,
   read 2026-12-04.
3. Docker Desktop settings docs,
   https://docs.docker.com/desktop/settings-and-maintenance/settings/, read
   2026-12-04. Also this machine's
   `~/Library/Group Containers/group.com.docker/settings-store.json`.

## Not settled

- Only `chroot` was tested. bwrap was not, and it needs user namespaces or
  extra capabilities inside the container. A glibc rootfs (such as the
  ubuntu:24.04 amd64 dev image) and the real bats suites
  (tools/sandbox_check/toolchain.bats) were not run this way.
- If the user turns on Rosetta in Docker Desktop, which entry serves the
  exec depends on registration order ("later added entries are matched
  first"). Rosetta inside a chroot was not tested.
- `build_amd64_image` runs `docker build --platform linux/amd64` (BuildKit),
  not `docker run`. Whether that build can become a step inside the
  long-lived container is a separate question, and this note does not
  settle it.
- Speed compared with a `--platform linux/amd64` container was not measured.
  Both use the same QEMU handler, so no difference is expected, but this is
  not verified.
