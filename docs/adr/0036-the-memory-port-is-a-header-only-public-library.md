# 36. The memory port is a header-only public library

Amends 0026: the owned descriptor stays a toolkit header.

The undo library takes its memory through the memory port and may name no
toolkit header (ADR 0034), so `memory.h` (`MemoryPort`, `HeapMemory()`,
`FallibleVector`, `FallibleText`, `FallibleArray`) leaves the toolkit for
the public library `org.solibre.memory`, as `<solibre/memory/memory.h>` in
`solibre::memory`, otherwise unchanged and with no alias left. It is
header-only: its bundle installs its manifest alone, so no program's
`NEEDED` list grows. The toolkit, the undo library, the app framework and
apps name it.

## Considered options

- **In the undo library:** Spreadsheet's sheet and the toolkit's text
  would allocate through `undo::` names, a misnomer kept by a stable ABI.
- **A second port in the undo library:** two ports of one shape, and an
  adapter wherever one memory feeds both a sheet and its document.
- **A shared object holding `HeapMemory`:** every toolkit program would
  gain a `NEEDED` entry.

## Consequences

- 0026's objection to a library under the toolkit, one more bundle for a
  header, gives way: two public libraries below the apps now need the port.
