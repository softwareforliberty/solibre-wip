# Explanation

## Why a library with no toolkit

Files' work on files, its texts and its Trash were once part of Files. The Save
and Open windows of other apps, and later the file portal's service, need the
same rules without drawing anything. So the library names no toolkit header and
its shared library needs only the C++ runtime (file-libraries R2). A service may
link it; the file-chooser library links it over the toolkit; the gate refuses a
toolkit include here (a rule with a breach patch, R23).

## Why the split into ports and an edge

Every call that touches the world goes through a port in `ports.h`: the folders,
the clock, the file system and the Trash's records. The cores and their tests
never include a system header; `system.h` holds the system's implementation and
only a program's `main.cc` and tests name it. A test gives the library its fakes
and never touches a disk.

## Why the library keeps no undo history

Each operation returns the step that undoes it to the caller's `UndoPort`. Files
keeps one step in its toolkit undo stack for all its windows (ADR 0025); another
caller could keep none. A history in the library would have been one more thing
every caller had to share.

## Why the Trash stays here

The Trash is a folder of the user's library with a record file for each entry
(ADR 0017), and `renameat2`'s no-replace makes two apps' use of it safe. No
feature yet needs one place that owns the records, so it is not a service.
[ADR 0030](../../../../docs/adr/0030-the-file-chooser-is-a-library-not-part-of-the-toolkit.md)
says it moves to one when a feature such as Put Back from any app does.

## Why one definition of each text

The count text, the dash and the ellipsis were written more than once. They are
here once (R16), and the toolkit's, the display's and the pinned-places
service's own copies stay, since the toolkit cannot depend on a library above it
(ADR 0021).

## Why the watcher holds a descriptor for each file

A watch is an `O_PATH` descriptor of the file, and inotify watches that
descriptor's inode, not a name. So a rename, or a folder above the file renamed,
leaves it watched, and its path is read back from the descriptor's link in
`/proc` (R1, R7). That link reads `… (deleted)` once the file's last name is
gone, and a file may be made at that name; so the watcher gives a path only
where `lstat` finds the watched device and inode, and otherwise the last path it
gave. Deleted and Changed are decided when the watcher reads the event, from the
link count and the file at the last path then, since inotify gives no more
(R2). When the queue overflows, events are lost, so each watch keeps its last
path, modification time and size, and is checked against them (R2).

## What isn't done yet

The Trash is not a service. Showing `/` and the system folders in Files is a
later task.
