# How-to guides

Each guide does one task. The [tutorial](tutorial.md) shows the first steps.

## Keep an undo history

The operations hand each undo step to the `UndoPort` you give them and keep none.
Implement `UndoPort` over whatever history the app has: Files keeps one step in
its toolkit undo stack for all its windows. The steps are `MadeFolder`, `Renamed`,
`Trashed` and `Duplicated`; undoing one is `Operations`' reversal, which refuses
when the file system no longer is as the operation left it.

## Test an app against the fakes

`tests/support/fakes.h` of this bundle has a `FileSystem` over a map, a
`FolderSource`, `TrashRecords`, a one-step `UndoPort` and a `Clock` whose time a
test sets, and `world.h` has a whole world of them. An app's tests include them
by path and never the library's private files. They are the
only part of the bundle's tests another bundle may include.

## Show an entry the way Files does

`EntryKindOf(entry)` gives the kind, `KindText(kind)` its text, `CountText`,
`SizeText` and `DateText` the other columns, and `DisplayName(name)` a name cut
at 125 bytes with `kEllipsis`. A size or date that cannot be read shows
`kDash`. These are the one definition of each text (file-libraries R16): do not
write another.

## Follow open files with the watcher

Open a `SysFileWatcher` once, in the app's `main.cc`, and hand the toolkit its
descriptor, so the app's event loop wakes when a report waits (R4):

```cpp
auto watcher = solibre::fileoperations::SysFileWatcher::Open();
auto watch = app.Watch(watcher.value()->Descriptor(), [&] {
  for (const auto &report : watcher.value()->TakeReports()) {
    // report.key says which file; report.kind is kMoved, kDeleted or kChanged.
  }
});
```

Watch a file with `Watch(path, identity, key)`, giving the identity you read
(`Described`'s device and inode): `kChanged` says another file is at the path
and is the one watched now. After the app's own safe save swaps a new file in,
call `Follow(key, path)`, which reports nothing for the swap. `Path(key)` gives
where the file is now, also after a folder above it was renamed. This needs no
app framework; the tests of an app's core use `FakeFileWatcher` from
`tests/support/fake_watcher.h` and queue the reports themselves.

## Check a name before an operation

`ShapeRule(name)` gives the first rule a name breaks on its own (the rules of `NameRule`, in
the order Messages gives them). Whether the name is taken depends on the folder,
so `Operations::CheckName(folder, old_name, new_name)` also asks the file system.
`NumberedName` and `TrashName` make the `name 2` and `name 3` names.

## Work with paths

`Parent`, `BaseName`, `Join`, `IsPlain` and `AtOrBelow` in `path_text.h` are the
only path rules; nothing reads the file system. `AtOrBelow` compares whole
segments, so `/a/bc` is not below `/a/b`.

## Show or hide the Trash

`ShowsTrash(places, path)` says whether a path shows the Trash, and `TrashShown`
the folder that holds what the Trash shows. `IsProtected` and `ValidOrigin` in
`trash.h` are the rules for what Rename and Move to Trash leave alone and where
Put Back may put an entry.
