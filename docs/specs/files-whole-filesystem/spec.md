# Spec: files-whole-filesystem

## Summary

Files becomes the system's file manager: it shows any folder the `app`
identity can read, from `/` down, where until now it stopped at the home
folder. Its sidebar gains a `Computer` place for `/`, its path bar starts
at `Computer` outside the home folder, Go to Folder takes any absolute
path, and Enclosing Folder (Super+Up) goes up a level. Operations that
change a folder are disabled where Files can't write, device nodes and
other special files are shown but never opened, and the one Trash takes
entries from anywhere a move into it works. The Save and Open windows keep
to the home folder. The users are the built-in user in `make run`,
and app authors through the file-chooser library's docs.

## Scope

**In scope:**

- The file-chooser library's browser, Go to Folder, path bar and sidebar;
  the file-operations library's Trash records and a query of whether a
  folder is writable; Files' sidebar, menus, keys, pins, remembered windows
  and texts.
- `Now:` lines in the earlier specs R17 names, a decision record (R18),
  the docs of R19, `docs/architecture/gui.md`'s Deferred list, the
  glossary, native tests, the smoke flow, and a line in the sandbox idea
  (R20).

**Out of scope:**

- The Save and Open windows going above the home folder, until the file
  portal decides what apps reach.
- Mounting, `/volumes` and removable media: a folder there is shown as any
  other.
- Hiding `/virtual`: it is shown as any folder, the hidden-entries setting
  hiding only dot names as today.
- A Trash on each filesystem, and copying an entry into the Trash when a
  move can't (ADR 0017).
- Opening a link row, which stays in gui.md's Deferred ("opening a link").
- Acting as another identity, or asking for rights the `app` identity
  lacks; building the sandbox.
- Everything files-app's Out of scope lists, but going above the home
  folder and the enclosing-folder key.

## Definitions

files-app, desktop, file-libraries and text-editor are the specs in
`docs/specs/<name>/spec.md`. Home folder, Trash, Pinned folder, Computer,
File-chooser library, File-operations library and Save and Open windows
are as the glossary says. Protected entry, Status message, Own refresh and
Target window are as files-app says.

- **Reach:** what a browser's windows may show. **Whole reach:** every
  folder from `/` down. **Home reach:** the home folder and below, by
  files-app R15's rules as they are today. Either comes with or without the
  Trash (file-libraries R6).
- **Readable folder:** one the `app` identity can open and list.
- **Writable folder:** one in which the `app` identity may make, rename and
  remove entries: it has write and search permission on it, and its
  filesystem isn't mounted read-only. `/system/current` (erofs) and
  `/virtual/processes` aren't; the home folder and its folders are.
- **Openable entry:** a folder or a document (a regular file). A device
  node, FIFO, socket, link or anything else isn't.
- **Enclosing folder:** of a shown folder other than `/`, the folder that
  holds it: `/system` for `/system/current`, `/` for `/system`,
  `/users` for the home folder. In the Trash, a folder below `items/` has
  the folder that holds it; `items/` itself has none.

## Requirements

### Reach

- **R1:** Files' windows have whole reach with the Trash. Every way Files
  shows a folder reaches any readable folder: opening a row (files-app
  R45), a place, a pinned folder, a path bar button, Go to Folder, Enclosing Folder,
  Back and Forward, and a remembered window. No path is refused for being
  outside the home folder. Acceptance: Go to Folder with `/system/current`
  shows it, titled `current`; the Computer place shows `/`, titled
  `Computer`.
- **R2:** An app gives the file-chooser library's browser its reach when
  it makes it. Home reach without the Trash is the Save and Open windows'
  today's behavior, unchanged: their Go to Folder still refuses a path
  outside the home folder with `Only folders in your home folder can be
  shown`, and their sidebar shows only pins below the home folder.
- **R3:** A folder at or below the home folder shows as it does today
  however it is reached, such as by `Computer › users › user`: titled as
  desktop's Files window says, its path bar buttons starting at `Home`, its Go to
  Folder text `~` or `~/p`.

### Getting there

- **R4:** Files' sidebar starts with the `Computer` place, the folder `/`,
  above Home, with the `folder` icon as every place has, and selected
  while `/` is shown, as a shown place is. A Files window showing `/` is
  titled `Computer`, and Properties of `/` (files-app R28) `Computer
  Properties`. The Save and Open windows' sidebars have no Computer
  place.
- **R5:** Outside the home folder and the Trash, the path bar's buttons are
  `Computer`, then one for each folder down to the shown one:
  `Computer › system › current`; at `/`, `Computer` alone. At or below the
  home folder they start at `Home`, and in the Trash at `Trash`, as
  files-app R14 says; eliding stays toolkit-parts R19's.
- **R6:** In Files, Go to Folder's field holds the shown folder as `~` or
  `~/p` at or below the home folder, as the Trash's forms of files-app R15
  in the Trash, and else as its absolute path (`/` for the root). Enter
  takes `~`, `~/p` or an absolute path, trailing `/` ignored but in `/`
  itself, resolves it with links followed, and shows the folder it
  resolves to; one at or below the resolved home folder is shown by its
  path below the home folder, so it stays Home (R3). Empty or relative
  text, or a path with an empty, `.` or `..` segment, gives `Type a path that
  starts with / or ~`; a path that doesn't resolve to a folder gives
  `There's no folder at <path>`. Both leave the field open; files-app
  R15's ways of closing it hold.
- **R7:** Enclosing Folder (Super+Up, files-app R41's conditions) shows the
  target window's enclosing folder, adding it to the history as a place
  does, and selects the folder it came from, scrolled to (files-app R38),
  when that is among the shown rows. It is disabled, and Super+Up does
  nothing, at `/` and at the Trash's `items/`.

### Pins and remembered windows

- **R8:** Add to Sidebar pins a folder anywhere, by files-app R19's other
  rules: disabled on a place (Computer and Home included), a pinned
  folder, the Trash and its folders, a path that isn't valid UTF-8, and
  with 16 pinned. Files' sidebar shows every pin, wherever its folder is.
- **R9:** At Files' start a remembered window (files-app R29) opens on its
  folder wherever it is; one whose path has an empty, `.` or `..` segment,
  or whose folder is gone, isn't a folder or isn't readable, opens on the
  home folder. Recording a folder is as files-app R29 and Files config say.

### Unreadable, read-only and special entries

- **R10:** A folder that isn't readable is shown as it is today: the
  window shows it, `This folder can't be opened: <strerror>` takes the
  list's place, New Folder is disabled (files-app R3), and Back leads away.
  Acceptance: Go to Folder with `/virtual/processes/1/fd` shows
  `This folder can't be opened: Permission denied`.
- **R11:** While the shown folder isn't writable, New Folder, Rename,
  Duplicate and Move to Trash are disabled, and their keys and clicks
  (Super+Shift+N, F2, Enter, the slow second click of files-app R4,
  Super+D, Super+Backspace) do nothing. Whether it is writable is read
  with each read of the folder: a change of folder, Back, Forward and an
  own refresh. In a writable folder, an operation that still fails, such
  as on another identity's entry in a sticky folder, shows its failure
  message of files-app's Messages, as today.
- **R12:** Protected entries stay as files-app defines them, wherever they
  are shown. As the folders of the Trash folder's path, `/`, `/users` and
  the home folder are protected: in `/users`, the `user` row can't be
  renamed or moved to the Trash.
- **R13:** Only openable entries open: with any other row selected, Open
  is disabled, and a click of count 2 on it, or Open, does nothing and
  sends no `open-document`. Acceptance: in `/virtual/devices`, a click of
  count 2 on `zero` opens nothing.
- **R14:** Showing a folder, counting its rows' entries (files-app R27),
  Properties and Go to Folder's lookup read only names and entries' own
  status, never an entry's content; they open nothing but folders, and no
  link is followed but by Go to Folder's lookup. Showing
  `/virtual/devices`, `/virtual/processes` or `/virtual/kernel` returns to
  the event loop with their rows.

### Trash

- **R15:** Move to Trash works on an entry in any writable folder, moving
  it into the Trash as ADR 0017 says, never copying it. Where that move
  fails, such as from another filesystem than the home folder's, it shows
  its failure message of files-app's Messages, unchanged (`Couldn't move
  to the Trash <name>: <strerror>`), and moves nothing.
- **R16:** A Trash record's origin may be any absolute path outside the
  Trash folder ([Trash records](#trash-records)), so Put Back and the undo
  of Move to Trash restore an entry outside the home folder, by files-app
  R9's rules.

### Specs, records, docs and tests

- **R17:** Each of these gains a `Now: files-whole-filesystem R<n>` line
  and a change log row: files-app Out of scope (R1, R7), R3, R4, R7 and
  R11 (R11), R14 (R5), R15 (R6), R19 (R8), R29 (R9), R41 (R7), Menus (R7,
  R11), Messages (R6) and Trash folder (R16); desktop Out of scope (R1),
  R54 (R1) and Files window (R1, R4, R5); file-libraries Out of scope (R1) and Messages (R2, R6);
  text-editor's assumption that Files shows only the home folder (R1, R2);
  and each other the design finds.
- **R18:** A decision record, numbered the next free on master, records
  that Files reaches the whole filesystem while the Trash stays one folder
  of the home folder's library, filled by moves only; ADR 0017 gains the
  line `Status: amended by <n> (Files reaches the whole filesystem; the
  Trash stays one folder, filled by moves)` under its title, its text
  unchanged.
- **R19:** Files' docs describe R1 to R16: README, the tutorial's sidebar,
  how-to's Go to Folder, reference's sidebar, titles, keys, menus and
  messages, and explanation's "Why only the home folder" replaced by why
  Files reaches everything and where the Trash can't follow. The
  file-chooser library's reference covers reach and the refusals, the
  file-operations library's the record origin rule; gui.md's Deferred
  loses "going above the home folder"; `docs/README.md` indexes this spec
  and R18's record.
- **R20:** `.vibes/ideas/sandbox-vibe.md` gains a line: Files declares the
  right to read the whole filesystem as far as its identity's permissions
  allow, while the Save and Open windows keep to the home folder.
- **R21:** Native tests cover R1 to R16 against the libraries' fakes, with
  folders that can't be read or written, and moves failing with `EXDEV`.
- **R22:** Every smoke reference showing a Files window is retaken; the
  Save and Open windows' are unchanged. A new smoke step opens Go to
  Folder in Files, types `/system/current` and Enter, waits for the window
  titled `current` and a settle (ADR 0044), does the same for
  `/virtual/devices`, titled `devices`, each within 5 seconds, then goes
  Back twice to `Home`. It matches no screen for those folders, whose rows
  change with the edition and the machine.

## Interfaces

### Sidebar

Files: `Computer`, `Home`, `Desktop`, `Documents`, `Downloads`, `Music`,
`Pictures`, `Videos`, the pinned folders, `Trash`. The Save and Open
windows: unchanged.

### Menus

Files' Go menu: `Back`, `Forward`, `Enclosing Folder`, `Go to Folder…`
(Super+Shift+G). `Enclosing Folder` shows no shortcut, its key not being a
letter or digit (files-app R41); it is enabled as R7 says. The File menu's
`New Folder`, `Rename`, `Duplicate` and `Move to Trash` are also disabled
as R11 says.

### Messages

Files loses `Files shows only folders in your home folder` and gains `Type
a path that starts with / or ~` (R6). The Save and Open windows' lines are
unchanged (R2).

### Trash records

files-app's Trash folder, but a valid record's `origin` is an absolute
path of at most 1,024 bytes, outside the Trash folder, with no empty, `.`
or `..` segment: no longer only in or below the home folder.

### The file-chooser library

Its browser's entry points let an app give a browser its reach (R2) and
tell whether the shown folder is writable (R11); the names are the
design's. The Save and Open windows' entry-point header gains neither, as
ADR 0030 says, their reach fixed at home reach without the Trash (R2).

## Quality requirements

- **Q1:** files-app Q2 holds: in `make run`, no event-loop turn of Files
  takes over 500 ms while it shows `/virtual/processes`, `/virtual/kernel`,
  `/virtual/devices` or a folder of 10,000 entries, measured by a timer
  log around each turn and recorded in the task's measurements.
- **Q2:** Each timing test this task adds measures by `speed::Repeat` and
  reports by `speed::ReportFigure`, as the steadier speed checks do.
- **Q3:** `scripts/check` and the full audit pass with no floor lowered.

## Constraints

- C++23 and Make; Bash for the smoke flow, whose steps follow ADR 0044.
- ADR 0017 (one Trash, moves only), ADR 0030 (the chooser is a library
  the file portal will serve) and ADR 0039 (state in the app) hold; the
  worker protocol is unchanged.
- ADR 0016 (public libraries promise a stable ABI) is amended by ADR 0047
  for `FolderSource::Writable`, `Reach`, `SidebarButtons` and `GoToReason`
  (`kNotPath` last); no ABI has been released.
- Files runs as `app`; Files and both libraries change only through their
  entry points.
- American spelling.

## Assumptions

- User decisions (2026-12-31), each the recommended answer: only Files
  reaches the whole filesystem, the Save and Open windows keeping home
  reach until the file portal decides what apps reach (ADR 0030; R2); the
  root place is named `Computer` (R4, R5); `/virtual` is shown as any
  folder; Enclosing Folder and Super+Up are in this task (R7); `/volumes`
  and removable media are out, shown as plain folders; Go to Folder keeps
  refusing empty, relative and `.` or `..` text, with `Type a path that
  starts with / or ~` (R6); and a folder that can't be read is shown as
  today, with its message in the list's place (R10).
- `/virtual/devices` is devtmpfs, `/virtual/processes` proc with no
  `hidepid`, `/virtual/kernel` sysfs, and `/system/current` erofs mounted
  read-only (init's `steps/early-boot-steps.c`).
- Folders are read today by names and `fstatat` without following links,
  opened with `O_DIRECTORY | O_NOFOLLOW` (`sys/folders.cc`), so R14 is
  kept rather than built.
- Today's protected entries already include `/` and `/users`, as folders
  of the Trash folder's path (`core/trash.cc`), so R12 changes nothing.
- The Computer place takes the `folder` icon, as every place does today
  (`views/stock_icons.cc`), rather than a new icon.
- Enclosing Folder selects the folder it came from, as Finder's does, so
  a second Super+Up or Enter's open is one step away.
- Writability read at each read of the folder is a snapshot: a folder made
  read-only afterwards is met by the operation's own failure (R11).
- Text Editor opens a regular file under `/virtual` as it opens any file
  `app` can read (text-editor); a file whose read blocks is outside this
  task.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-31 | R4 | Properties of `/` is titled `Computer Properties`. | Design review 1, architecture-reviewer 1: `/` had no Properties title. |
| 2027-01-01 | Constraints | ADR 0047 also amends ADR 0016 for the four ABI changes, `kNotPath` last in `GoToReason`. | Rebuild review 1, project-docs-reviewer: ADR 0016 promises a stable ABI. |
