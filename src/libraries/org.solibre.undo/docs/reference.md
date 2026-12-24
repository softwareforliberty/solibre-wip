# Reference

Every declaration is in the headers under `include/solibre/undo/`; `make docs`
builds the full API pages. Namespace `solibre::undo`.

## Headers

| Header | Holds |
| --- | --- |
| `undo_stack.h` | `UndoStack`, `UndoResult` |
| `stand_ins.h` | `StandIns`, `StepKey`: the stack's hooks for a component that keeps steps of its own |
| `error.h` | `Error` |
| `export.h` | the export macro; not for apps |

## `UndoStack`

| Call | Gives |
| --- | --- |
| `UndoStack(memory::MemoryPort & = heap)` | a stack taking its memory from the port |
| `Register([name,] reversal)` | `expected<void, Error>`; the reversal returns `UndoResult` |
| `BeginGroup()`, `EndGroup()` | `expected<void, Error>` |
| `Pause()`, `Resume()` | `Resume` gives `expected<void, Error>` |
| `SetLimit(n)` | `kOutOfRange` over 1,000 |
| `Undo()`, `Redo()` | `kOutOfRange` while a group is open |
| `RemoveAll()`, `SetClean()`, `IsClean()` | the clean mark |
| `CanUndo()`, `CanRedo()`, `UndoName()`, `RedoName()` | what a menu shows |
| `EndTurn()` | joins the turn's registrations; runs `OnChanged` once if anything shown changed |
| `OnChanged(f)`, `OnAsked(f)` | handlers |
| `AskUndo()`, `AskRedo()` | run `OnAsked`, else `Undo` or `Redo` |
| `StandIns()` | the stack's one `StandIns` |

A stack is not copyable or movable.

## `Error`

| Value | Meaning |
| --- | --- |
| `kOutOfRange` | a name not 1 to 59 bytes of display text, a limit over 1,000, a group or pause not open, or a call not allowed now |
| `kNoMemory` | the stack cannot hold the step; nothing changed |

## `UndoResult`

`kChanged` when the reversal changed something, `kNothing` when it did not.

## ABI

The shared library is `libsolibre-undo.so.0`, with the version node
`SOLIBRE_UNDO_0`. Nothing but the entry-point headers' names is exported.
