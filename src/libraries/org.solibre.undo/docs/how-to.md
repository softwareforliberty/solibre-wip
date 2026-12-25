# How-to guides

Each guide does one task. They assume the [tutorial](tutorial.md).

## Join several changes into one step

Registrations in one turn already join. To join those of several turns, or to
keep a turn's steps apart, bracket them:

```cpp
stack.BeginGroup();   // an error while a group is open: Undo, Redo, SetClean
// ... changes that register steps ...
stack.EndGroup();
```

`Pause()` and `Resume()` make registrations in between register nothing, for a
change that is itself an undo's effect.

## Keep at most N steps

```cpp
stack.SetLimit(1);   // 0 is no limit; over 1,000 is Error::kOutOfRange
```

## Keep at most N bytes

```cpp
stack.SetByteLimit(250 * 1024 * 1024);   // 0 is no limit
std::size_t held = stack.HeldBytes();
```

The limit counts everything allocated through the stack's memory, which is
`StandIns().Memory()` for a component holding data for its steps: the steps
the stack holds, undo and redo, its own room for the next step, and a block a
component allocated there for a step not yet pushed. Memory a step holds
elsewhere is not counted, so allocate a step's data through
`StandIns().Memory()` for the limit to bound it.

When a new step is placed, or a step grows by a merge, the oldest undo steps
drop, only as many as it takes to fit. The newest step is always kept, even
alone over the limit, and no redo step drops. Nothing drops as memory is
allocated or reserved, nor at an `Undo` or `Redo`, whose steps were already
held. A step dropped below the clean mark loses the mark.

## Keep the step when a reversal fails

A reversal that cannot do its work, such as one whose `Read` fails, has no way
to say so: `kNothing` drops its step. To keep the step, the reversal
registers a twin of itself through `StandIns().Register` under the same
`StepKey`, doing what it did itself, not the opposite, and returns
`kChanged`. Then, once `Undo` or `Redo` returns, call
`StandIns().Restore(key)`: it puts the step back where it was, unrun, with the
clean mark where it was. A second `Restore` returns `false`, so a caller may
call it without knowing whether another already did.

## Mark a save, and ask whether the document is clean

```cpp
stack.SetClean();            // after a save
bool unsaved = !stack.IsClean();
```

A stack is clean at the mark and again after undoing back to it.

## Show the names in a menu

`UndoName()` and `RedoName()` give the next step's name, empty for none. Run
a handler when anything the menu shows may have changed:

```cpp
stack.OnChanged([&] { UpdateMenu(); });   // once a turn at most
```

With the toolkit, `toolkit::AddUndoItems(application, menu)` adds ready-made
Undo and Redo items that do this for the active window's stack.

## Let a menu item ask the document

`OnAsked` takes the handler an item's pick runs, so an app can refuse or
change what Undo does; with none, `AskUndo` and `AskRedo` call `Undo` and
`Redo` and drop the error.

## Remove every step

```cpp
stack.RemoveAll();   // refused while a group is open; the stack is not clean after
```

## Test against a memory that fails

Give the stack a `memory::MemoryPort` that fails from the Nth allocation, and
check each failing point gives `Error::kNoMemory` and changes nothing.
