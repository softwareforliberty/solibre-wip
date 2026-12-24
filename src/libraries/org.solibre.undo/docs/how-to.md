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
