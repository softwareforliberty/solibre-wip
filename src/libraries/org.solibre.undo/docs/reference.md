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
| `SetByteLimit(bytes)` | at most `bytes` held through the stack's memory, `0` for none; drops at once |
| `HeldBytes()` | the bytes held through the stack's memory: undo steps, redo steps, its room for the next step, and what a component allocated through `StandIns().Memory()` and still holds |
| `Undo()`, `Redo()` | `kOutOfRange` while a group is open |
| `RemoveAll()`, `SetClean()`, `IsClean()` | the clean mark |
| `CanUndo()`, `CanRedo()`, `UndoName()`, `RedoName()` | what a menu shows |
| `EndTurn()` | joins the turn's registrations; runs `OnChanged` once if anything shown changed |
| `OnChanged(f)`, `OnAsked(f)` | handlers |
| `AskUndo()`, `AskRedo()` | run `OnAsked`, else `Undo` or `Redo` |
| `StandIns()` | the stack's one `StandIns` |

A stack is not copyable or movable.

## `StandIns`

| Call | Gives |
| --- | --- |
| `Register(name, reversal, key)` | a stand-in step: keyed, never grouped or paused |
| `DropIf(match)` | drops each step whose key `match` accepts, unrun |
| `Restore(key)` | `true` after putting the step `key` names back across the stack, unrun; `false`, changing nothing, unless it is the latest step undone or redone and not put back already, and while a reversal runs |
| `MarkDirty()`, `LoseClean()` | the clean mark's two rules for a change with no step |
| `OnBreak(f)` | runs after each step the app registers |
| `Memory()` | the memory the stack's steps are in: a port that counts over the one the stack was given, so what is allocated through it counts toward `HeldBytes` and the byte limit |
| `Fits(bytes)` | whether `bytes` more allocated through `Memory()` keep the held bytes within the byte limit; always, with none set. For a step that grows, as a typing run does |
| `Reset()` | drops every keyed step and the `OnBreak` handler |

A `StepKey` is an owner and a detail; owner 0 is no owner and is never
matched. The owner ranges are named: `kAppFrameworkOwner` (1) for the app
framework, `kFirstAppOwner` (2) to `kLastAppOwner` (2^32 - 1) for an app's own
stand-ins, and `kFirstToolkitOwner` (2^32) and above for the toolkit.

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
