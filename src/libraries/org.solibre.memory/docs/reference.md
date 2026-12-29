# Reference

One header, `<solibre/memory/memory.h>`, namespace `solibre::memory`. The API
pages `make docs` builds are the complete list; this page is the short one.

## The port

| Name | What it is |
| --- | --- |
| `MemoryPort` | A source of memory. `Allocate(bytes)` gives a block aligned for any standard type, or nothing when it can't, as for no bytes, and never a null pointer. `Free(memory, bytes)` gives back a block `Allocate` gave for `bytes`. |
| `HeapMemory()` | The process's heap as a `MemoryPort`. |

## The containers

Every call that may allocate returns `bool`, false when there was no memory,
and then changes nothing. Values are moved, which can't fail, when a container
grows.

| Name | What it is |
| --- | --- |
| `FallibleVector<T>` | A growable array. `Reserve`, `PushBack`, `Append` may fail; `PushReserved`, `InsertReserved` never fail, in room `Reserve` made. `EraseIf`, `PopBack`, `Truncate`, `Clear` and `Release` never allocate. `GrowthBytes(count)` says what `Reserve(count)` would take from the port. `size`, `empty`, `data`, `view`, `items` and `operator[]` read it. |
| `FallibleText` | Bytes of text. `Assign`, `Append` and `Reserve` may fail; `Clear` and `Release` never. `GrowthBytes(added)` says what an `Append` of that many bytes would take. `view()` is the text, which stays until it changes. |
| `FallibleArray<T>` | A fixed array in one allocation. `Build(memory, size, make)` makes the values from `make(index)`, keeping the old array on failure. |

`operator[]` takes an index below the size: the debug and sanitizer builds stop
the program on one that isn't.

## Limits

- `T` of a `FallibleVector` or `FallibleArray` is nothrow move constructible and
  aligned no more than `std::max_align_t`.
- A container's port outlives it. Containers copy nothing: they move.

## Where it is used

The undo library's stack, the toolkit's rope, Spreadsheet's sheet and Text Editor's text
take a `MemoryPort &`, which a test replaces with `FailingMemory`
(`tests/support/cxx/failing_memory.h`).
