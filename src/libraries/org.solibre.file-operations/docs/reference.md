# Reference

Everything is in `namespace solibre::fileoperations`. The complete API pages are
built by `make docs` from the entry-point headers below.

## Entry-point headers

| Header | Holds |
| --- | --- |
| `entry_names.h` | `kMostNameBytes` (255), `kMostTrashNameBytes` (251), `NameRule`, `ShapeRule`, `NameTaken`, `NumberedName`, `TrashName` |
| `entry_texts.h` | `kEllipsis` (`…`), `kDash` (`—`), `kHiddenHomeFolder`, `EntryKind`, `EntryKindOf`, `KindText`, `CountText`, `SizeText`, `DateText`, `LongDateText`, `Printable`, `DisplayName`, `Lowered` |
| `failure.h` | `Reason` and `Failure`: a refusal or failure, typed, with what its line names |
| `operations.h` | `Operations`, `Outcome`, `FolderMove`, the steps `MadeFolder`, `Renamed`, `Trashed` and `Duplicated`, `UndoPort`, `kMostCopyBytes`, `kMostCopyEntries` |
| `path_text.h` | `Parent`, `BaseName`, `Join`, `IsPlain`, `AtOrBelow` |
| `places.h` | `kPlaces` (7), `Places`, `PlacesOf`, `PlacePath`, `TrashItems`, `TrashRecordsFolder`, `ShowsTrash`, `TrashShown` |
| `ports.h` | `Kind`, `Entry`, `Resolved`, `FolderSource`, `Clock`, `FileSystem`, `TrashRecords`, `Identity`, `Described`, `Surveyed`, `Privacy`, `kMostEntries` (10,000) |
| `trash.h` | `kMostOriginBytes` (1,024), `IsProtected`, `ValidOrigin`, `IsTrashEntry` |
| `system.h` | the system edge: `SysFolders`, `SysClock`, `SysFileSystem`, `SysTrashRecords`, `HomeFolder`, `TrashFolder`, `kMostRecordBytes` (4,096). For a program's `main.cc` and tests only |

## Operations

| Call | Does |
| --- | --- |
| `NewFolder(folder)` | makes `untitled folder`, numbered if taken, mode 0777 less the umask |
| `CheckName(folder, old, new)` | the first rule `new` breaks as the name of `old` |
| `Rename(folder, old, new)` | renames, replacing nothing |
| `MoveToTrash(path)` | moves the entry into the Trash and writes its record |
| `PutBack(name)` | moves the Trash entry back to its record's path |
| `EmptyTrash()` | deletes every Trash entry and record; the ones it cannot delete stay and are counted |
| `Duplicate(path)` | copies beside it, ` copy` added, up to 64,000,000 bytes and 1,000 entries |
| `TrashCount()`, `TrashHolds()`, `CanPutBack(name)` | what the Trash holds |

Each call that changes something gives an `Outcome` and hands the step that
undoes it to the `UndoPort`.

## Records

A Trash record is a KDL v2 file at `records/<entry name>.kdl` holding
`trashed origin="<absolute path>" date="<RFC 3339 UTC>"`, a regular file of at
most 4 KiB, written with mode 0600 and `O_EXCL`, read with no link followed.
See ADR 0017.

## Limits

| What | Limit |
| --- | --- |
| Entries a folder shows | 10,000 |
| Bytes in a name | 255 |
| Bytes in a Trash entry's name, numbering included | 251 |
| Bytes in a record's origin | 1,024 |
| Bytes in a record | 4,096 |
| Duplicate | 64,000,000 bytes, 1,000 entries |

## Dependencies

The library needs libc and the C++ runtime and names no other bundle's header.
