# 20. A sheet allocates through a port and stages each change

Status: amended by 0025 (each undo step keeps what its change displaced) and 0026 (the port and containers are the toolkit's) and 0036 (the port and containers are the memory library's)

A commit, clear, undo or redo Spreadsheet can't hold must leave every
cell, value and undo step as it was (spreadsheet R49), and the code is
built with `-fno-exceptions`, where a `std::` container that can't
allocate aborts. So every allocation of a sheet goes through a
`SheetMemory` port into Spreadsheet's own small containers, which report
failure, and each change builds its new cells and recalculated values
aside before swapping them in, as `scene::TextRope` does through its
allocator.

## Considered options

- **`std::` containers:** an allocation failure aborts the app, losing
  every unsaved document.
- **`std::pmr` allocators:** they report failure by throwing, which
  `-fno-exceptions` turns into an abort as well.

## Consequences

- Spreadsheet's core uses no `std::` container for sheet data; tests fail
  each allocation in turn and check nothing changed.
- A change costs its staging memory on top of the sheet's until it is
  swapped in.
- Since 0025, each undo step keeps the cells and values its change
  displaced for as long as it stays on the stack (up to 100 per
  document), so Undo and Redo swap them back with no allocation.
