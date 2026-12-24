# 26. The memory port and the owned descriptor are toolkit headers

Status: amended by 0036

Amends 0020: its rule holds, with the shared port and containers in
place of Spreadsheet's own.

Spreadsheet and the toolkit each had a memory port with containers that
report a failed allocation instead of aborting, and four programs each had
an owned file descriptor. The toolkit's public, header-only `memory.h`
(`MemoryPort`, `HeapMemory()`, `FallibleVector`, `FallibleText`,
`FallibleArray`) and `owned_fd.h` (`OwnedFd`) hold them for apps, the
toolkit's internals and its undo stack; Spreadsheet's pure core names
`memory.h` alone of the toolkit. The display, the config service and
`udev` sit below the toolkit and may not name its headers, so the one
owned descriptor below it is service-kit's internal `kit/unique_fd.h`
(ADR 0015), which `udev` now uses too.

## Considered options

- **A new public base library under the toolkit for both:** one more
  bundle, manifest and export check for two header-only files, and a
  second place app authors look (ADR 0021).
- **The toolkit's headers for services too:** the display would depend on
  a library built above it.

## Consequences

- Two owned-descriptor classes remain, one public and one internal; a
  gate rule refuses any third.
- Adding a container for apps that must hear of running out of memory is
  a change to `memory.h`.
