# 35. Widgets go in the toolkit; shared non-UI parts in public libraries

Amends 0021 and 0030.

Status: amended by 0045 (the toolkit's public `CutAtCharacter` is one
exception to it).

0021's rule now covers widgets and UI parts apps share; what apps share
that isn't UI goes in the app framework or a library of its own, such as
the undo, memory and file-operations libraries (ADR 0034). The
file-chooser and file-operations libraries are public (user, 2026-12-24):
an app using them reads and changes only what it could anyway, and a
sandboxed app is held by its sandbox, not by a library's visibility. An
app reaches the Save and Open windows either through the app framework's
`MakeFileChoosers`, over the framework's `FileChoosers` port, or through
the file-chooser and file-operations libraries themselves.

0030's portal reason holds for the port path: a sandboxed app on the port
sees only the file the user chose, and the file portal can answer in the
windows' place with the app unchanged. An app on the direct path lists
folders in its own process, so it reads only what its sandbox lets it,
and the portal doesn't serve it. 0030's consequences hold. The
file-chooser library's `FolderChooser` answers types of its own, which
the app framework adapts to the port, so the library names nothing above
it. ADR 0023 holds for every public library's API, not only the
toolkit's: `MakeFileChoosers` and `FolderChooser` take their pinned
folders as an optional reference. One existing call is a known
exception, left for a later task: `FolderView::OpenField` in the
file-chooser library's `folder_view.h` keeps its nullable `TextField *`
(user, 2026-12-24).

## Considered options

- **The file-operations library private, reached through the app
  framework:** the brief's first plan, which the user replaced.
- **`FolderChooser` implementing the app framework's port:** the
  file-chooser library would link the framework above it, and so would
  every app on the direct path.
