# os

An operating system built on the Linux kernel, with a userland designed for
everyday people.

## Building and running

**Prerequisites (host):** Docker and QEMU (`brew install qemu`).

```sh
make run
```

That command builds the build image (first run only), fetches vendor sources,
compiles the kernel and initramfs inside Docker, and boots the result in a
native QEMU window. Kernel messages also stream to the terminal over serial.
The guest display defaults to 2560x1600, sized for a 2x Retina screen; on
other screens, pick another size with `make run QEMU_RES=1920x1200`.

| Command | Description |
|---|---|
| `make run` | Build in Docker, boot in a QEMU window |
| `make build` | Build only; artifacts land in `build/` |
| `make smoke-test` | Build, boot headless, and check that init comes up |
| `make vendor` | Fetch vendor sources (each `get.sh` is a no-op when current) |
| `make shell` | Interactive shell in the build container, vendor sources mounted |
| `make docker-build` | Rebuild the Docker image |
| `make clean` | Remove `build/` and the intermediate build volume |
| `make distclean` | `clean`, plus delete the fetched vendor sources |

The target is x86_64. The build container runs at the host's native
architecture and uses the `x86_64-linux-gnu` toolchain, so builds aren't
emulated on Apple Silicon.

## Layout

- `src/` holds our own system components.
- `config/kernel.config` is our kernel config fragment, merged over the
  upstream x86_64 defconfig.
- `vendor/<category>/<reverse-domain-name>/` holds third-party dependencies,
  e.g. `vendor/kernel/org.kernel.linux/`. Each package has a committed `get.sh`
  that fetches a pinned, checksummed release into the package's `src/`
  directory, which is never committed.

Vendor `src/` directories and intermediate build trees live in Docker volumes,
not on the host filesystem. The kernel tree contains filenames that differ only
in case, which macOS's default case-insensitive filesystem would silently
merge. Volumes also build much faster than the host bind mount. On the host,
those `src/` directories show up empty; use `make shell` to browse them.
