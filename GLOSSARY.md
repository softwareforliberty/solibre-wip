# Glossary

Solibre is an operating system on the Linux kernel, with its own
filesystem hierarchy, display service, widget toolkit and desktop. These
are its own terms.

## Terms

### Apps

**App:**
A program in an `.app` bundle that the desktop lists and the core starts,
known by its manifest. A process that connects to the display without
having been started for a bundle, such as the test client, is not one.
_Avoid:_ application (except in the toolkit's `Application` class), program, client

**App id:**
An app's reverse-domain id from its manifest, such as `org.solibre.files`;
it never changes when the app is renamed.
_Avoid:_ bundle name, app name

**Bundle:**
A self-contained folder holding one component and its `manifest.kdl`, such
as `files.app` or a library's `org.solibre.toolkit/0/`. Its source is
`src/<kind>/<bundle id>/`, with its tests in that folder's `tests/`.
_Avoid:_ package

**Bundle id:**
A bundle's reverse-domain name, such as `org.solibre.config`, which names
its source folder. It says what the bundle is and never its kind: no
suffix such as `-service`, `-app` or `-font`, as the kind's folder says
that. The `.app` of an installed app's folder, as in `files.app`, is the
one exception. A program inside a bundle is named by its role instead,
such as `display-core`, `display-worker` or `config-service`.
_Avoid:_ `config-service`, `files-app` or `inter-font` as a bundle id

**Kind:**
What a bundle installs as, the folder of `/system/current/` it installs
under and of `src/` its source is in: `applications`, `services`,
`commands`, `libraries`, `fonts` or `icons`. The kind is never part of a bundle id.
_Avoid:_ category, type

**Service:**
A bundle of the kind `services`, whose program runs for the whole session,
such as the display, the desktop and the config service; the other side of
a connection to one is its client.
_Avoid:_ server, daemon

**Internal code:**
Our own source under `src/internal/`, such as the KDL parser, compiled into
several of our programs at build time; nothing of it is installed. Its
folders are named like bundle ids, but aren't bundles: they hold no
manifest.
_Avoid:_ private library, shared code

**Public library:**
A library bundle whose manifest says `visibility="public"`: any bundle or
app may link it, a promise of a stable ABI.

**Private library:**
A library bundle whose manifest says `visibility="private"`: only the
bundles its manifest names as linkers may link it.
_Avoid:_ internal library

**File-operations library:**
`org.solibre.file-operations`, the public library Files, the
file-chooser library, the app framework and any app read folders and
change files
through: entry kinds, numbered names, size and date texts, New Folder,
rename, duplicate, copy and remove, and the Trash, each change giving an
undo step the app keeps. It has no toolkit.
_Avoid:_ file library, fileops

**File-chooser library:**
`org.solibre.file-chooser`, the public library over the toolkit and the
file-operations library holding Files' folder list, path bar, sidebar, Go
to Folder and the Save and Open windows; apps reach the windows through
the app framework's one call, or wire them from this library and the
file-operations library themselves.
_Avoid:_ browse library, file dialog library

**Undo library:**
`org.solibre.undo`, the public library holding the undo stack, with no UI
and no toolkit header, as Foundation holds `NSUndoManager`; the toolkit is
built over it and keeps its window, app and menu hooks.
_Avoid:_ undo manager library

**App framework:**
`org.solibre.app-framework`, the public library holding the document
layer (open documents, the `File` menu, saving, unsaved changes, each
document's undo stack and clean mark) and the Save and Open port, composing
the toolkit, the undo library, the file-chooser library and the
file-operations library.
_Avoid:_ document library, app kit

**Save and Open windows:**
The windows an app shows to choose where to save a document or which to
open; the app framework's `FileChooser` is one of them, and the
file-chooser library's are the ready-made ones.
_Avoid:_ file dialog, file picker, save panel

**Icon theme:**
A bundle of the kind `icons` holding a set of icons, such as the default
theme `org.solibre.icons` in the edition; an icon a theme lacks comes from
the default theme.
_Avoid:_ icon pack, icon set

**Stock icon:**
One of the toolkit's named icons, such as the folder or text icon, which an
app asks for by name from a typed list and the toolkit finds in the icon
theme; apps never name an icon file.
_Avoid:_ standard icon, system icon

**Manifest:**
A bundle's `manifest.kdl`; an app's gives its id, name, entry program and
icon, any rights it claims, and the document formats it opens; a library's gives its visibility and, for
a private library, its linkers.

**Found app:**
An app whose bundle the core found, with a valid manifest, when it
started; only found apps have tiles and can be launched.

**Focused app:**
The one app whose menus the menu bar shows and whose tile is green: the
app of the focused window, or the app last activated from the dock.
_Avoid:_ active app, frontmost app

**Quit:**
Ending an app as a whole, all its windows with it, at the user's request.
_Avoid:_ exit, close (closing ends one window)

**Force quit:**
Killing an app that isn't responding, removing its windows at once.
_Avoid:_ kill

**Reopen:**
The request to a running app with no windows to open one again.

**Document:**
A regular file as an app opens it, such as a text file in Text Editor,
or the unsaved content of an untitled window; Files lists every regular file
as one.
_Avoid:_ file (for what an app has open), buffer

**Document format:**
What a document holds as its name tells it, `text` or `csv`; an app's
manifest lists the formats it opens, and the core gives a document to an
app that opens its format.
_Avoid:_ kind (a bundle's), file type

**File watcher:**
The file-operations library's watch of the files an app holds, reporting
each one moved (with its new path), deleted, or changed by another
process, on one descriptor the app puts on its event loop; the app
framework's documents use it, so a document follows its file.
_Avoid:_ file monitor, observer, notifier

**Recent documents:**
An app's own list of the documents it lately opened or saved, newest
first, at most 10, shown in its `File` menu's Open Recent and kept in its
state folder; never shared with another app.
_Avoid:_ history, MRU list, Recents (a list shared by apps)

**State folder:**
An app's folder for what it alone writes about its own use, such as its
recent documents: `/users/user/library/state/editions/<edition-id>/<app id>/`,
kept across reboots, one per edition; not its settings, which the config
service keeps.
_Avoid:_ settings folder, cache, app data

**Text area:**
A multi-line editable text in a window, which the toolkit edits in the
app, holding its text, caret, selection and undo steps, and the scene
worker draws and scrolls. The toolkit's `TextArea`.
_Avoid:_ text view, text box, multi-line field

**Switch:**
An on/off control in a window; the toolkit holds its state in the app and
flips it on a click, and the scene worker draws and animates it. The
toolkit's `Switch`. For a setting
that applies at once; a checkbox is for options that apply together.
_Avoid:_ toggle

**Checkbox:**
A box and a text in a window that is off, on or mixed (a dash, for a
"select all" over a partly ticked list); the toolkit holds its state in the
app and flips it on a click on either, and the scene worker draws it. For
options in a form or dialog that apply together. The toolkit's `Checkbox`.
_Avoid:_ check box, tick box, switch (a Switch applies at once)

**Radio group:**
A group of options in a window of which exactly one is selected, the
arrow keys moving the selection within it; the toolkit holds the selection
in the app, and the scene worker draws it. The group is one widget, so
"only one" can't be broken. The toolkit's `RadioGroup`.
_Avoid:_ radio buttons (for the whole), option group

**Select:**
A button showing its chosen option, which opens a pop-up menu of the
options with the chosen one checked; picking one chooses it. The
toolkit's `Select`.
_Avoid:_ dropdown, combo box, pop-up button

**Slider:**
A control in a window that picks a number from a range by a knob dragged
along a track, horizontal or vertical; the toolkit holds its value in the
app and decides each change, and the scene worker draws it. The toolkit's
`Slider`.
_Avoid:_ scale, track bar, range input, scrubber

**Tick mark:**
One of the small lines beside a slider that mark values in its range, where
the app sets, touching neither its track nor its knob; a slider has none
unless the app turns them on, and when the app locks its knob to them, it
stops only at their values, those of marks left out for space included.
_Avoid:_ guide line, guide, notch, tick (alone: a checkbox's is a check)

**Pointer area:**
A part of a window whose presses, drags and releases of the pointer the
scene worker forwards to the app, each with its place in the area; it holds
one widget, such as an image the user draws on. The toolkit's
`PointerArea`.
_Avoid:_ canvas (an app builds one from a pointer area and images), mouse
area, touch area, region (the protocol's node)

**Sidebar list:**
The column along a window's leading side listing places or pages as rows
of an icon and a title, one selected, scrolling when it overflows; a
`SidebarList`, a class apart from `List`. Files' and the Save and Open windows' sidebars
are flat; a stack sidebar's can have headers, nested rows, footer rows,
search and a compact strip. Its entries are rows (page rows, child rows,
footer rows), never items: an Item is a menu's.
_Avoid:_ source list, navigation pane, side panel, sidebar item

**Split view:**
Two panes side by side, a sidebar pane and a content pane, with a divider
the user drags to set the sidebar's width, which the toolkit holds in the
app, the sidebar pane able to collapse; the toolkit's `SplitView`.
_Avoid:_ splitter (the divider alone), paned

**Page stack:**
A set of pages of which one is shown at a time, the others hidden but
kept; the toolkit's `PageStack`.
_Avoid:_ stacked widget, card stack, deck

**Stack sidebar:**
A sidebar the toolkit builds from a page stack's pages and keeps in step
with it, in a split view, with its modes: full, compact (an icon strip)
and hidden (behind a menu button), or auto, which picks one by width; the
toolkit's `StackSidebar`.
_Avoid:_ navigation view

**Tooltip:**
A short text an app gives a widget, which the scene worker shows in a
small box near it once the pointer has rested on it for a moment, also
while the app is busy; a widget has none unless the app sets one, and a
compact strip's rows show their titles as theirs.
_Avoid:_ hint, balloon, info tip

**Dialog:**
A short exchange with the user in a small window an app's window, or the
app, owns, kept above an owning window: a text and a row of answer
buttons, each with a role: Enter presses the default one, Escape the
cancel one, and a destructive one is drawn as dangerous. It is a prompt,
message, input or progress dialog; a progress dialog has at most a cancel
button, which asks the app to stop. The toolkit's `Dialog`. An app's alerts,
such as Text Editor's Save changes, are dialogs.
_Avoid:_ popup, modal, sheet (a Sheet is a Spreadsheet document's cells)

**Prompt dialog:**
A dialog that asks something and waits for the answer, such as Save /
Don't Save / Cancel; the toolkit's `PromptDialog`.

**Message dialog:**
A dialog that tells something, with one button to dismiss it, such as an
open's failure; the toolkit's `MessageDialog`.

**Input dialog:**
A dialog that asks for one line of text, answering with the text or none
when canceled, with an optional check of what is acceptable; the toolkit's
`InputDialog`.
_Avoid:_ text prompt, prompt dialog (which only has buttons)

**Progress dialog:**
A dialog showing how far some work has come, with a text, a progress bar
and an optional cancel button, which the app closes when the work ends. If
the app lets the user close it too, the work goes on without it. The
toolkit's `ProgressDialog`.
_Avoid:_ progress window, busy dialog

**Progress bar:**
A track with a bar showing how much of some work is done, or, with no
value, running along it by itself while the work's length isn't known; with
a percentage label beside it if the app turns one on. The toolkit's
`ProgressBar`.
_Avoid:_ progress indicator, loading bar, gauge

**Group box:**
A bordered box around controls that belong together, with an optional title
above it, disabled as one; the toolkit's `GroupBox`.
_Avoid:_ frame, fieldset, card (the card layout is a window's)

**Collapsible section:**
A header with a chevron and a title that shows or hides the content below
it, which keeps its state while hidden; the toolkit's `CollapsibleSection`.
_Avoid:_ expander, disclosure group, accordion (several of them)

**Number field:**
A field holding a number within a range, with an up and a down button that
move it by a step; the app holds the number. The toolkit's `NumberField`.
_Avoid:_ stepper, spin box, spin button, spinner (a busy mark)

**Title-bar buttons:**
The buttons an app asks for in a window's title bar: close, minimize and
zoom, the last two drawn once the OS supports them; with whether it
resizes, a window's options.
_Avoid:_ window controls, traffic lights, decorations (the whole frame)

**Panel window:**
A window floating above every normal window while its app is the focused
app and not shown while it isn't, for inspectors and palettes, closing
with its owner; the toolkit's `PanelWindow`. Always "panel window", never
"panel" alone, in prose; identifiers may shorten it, as the protocol's
window kind `panel` and `WindowKind::kPanel` do.
_Avoid:_ panel, palette, floating window, utility window

**About window:**
An app's own window telling its name, icon, id and whichever of its
version, developer, summary, copyright, links, license and credits its
manifest or the app gives, which the app menu's About opens
and which closes when the app quits; About Solibre is the desktop's.
_Avoid:_ about box, about dialog, credits

**Pop-up menu:**
A menu an app opens at a widget or a point, such as for a context menu,
answering with the item picked or none, its items able to be checkable
items; the desktop's menus are pop-up menus too.
_Avoid:_ popup, context menu (one use of it), dropdown

**Separator:**
A thin line between parts of a window or a menu, horizontal or vertical;
the toolkit's `Separator`, and how a menu's separator item is drawn.
_Avoid:_ divider, rule

**Toolbar:**
A row of buttons and controls along a window's top; the toolkit's
`Toolbar`.
_Avoid:_ tool bar, action bar

**Status bar:**
A bar at a window's bottom telling the window's state, whose content a
message can replace for a while; the toolkit's `StatusBar`. It has one of
two styles: full-width, the default, a row across the whole bottom with an
edge line, which the app fills with widgets of its choosing, as it fills a
toolbar, for document apps; or short, a small box sized to its one text
over the content's bottom leading corner, for brief information. A bar
has one of two fixed sizes, small or large, and never grows to fit what it
holds; the app can hide it with its shown setting.
_Avoid:_ status line, footer

**Linked label:**
A label the app has linked to the control it names, with `Label::SetFor`:
it dims while its control is disabled, a click on it focuses the control
(and flips a checkbox or switch), and it is the control's accessible name.
A label without a link is plain text.
_Avoid:_ buddy, mnemonic label, caption (a caption is plain text under a
control)

**Focus indicator:**
What marks the widget that has keyboard focus: the focus ring, or the
inner selection a widget draws in the ring's place, such as a grid's
selected cell outline. A screen shows at most one that looks active. An
app may turn a widget's ring off; the widget then shows focus only by what
it draws itself, such as a text area's caret.
_Avoid:_ focus outline, focus highlight

**Breadcrumb bar:**
A row of buttons, one per level of a path with separators between,
leaving out the middle ones when there are many; the toolkit's
`BreadcrumbBar`. Files' path bar is one.
_Avoid:_ path control, crumbs

**Search field:**
A text field for searching or filtering, with a clear button, which
Escape empties; the toolkit's `SearchField`. Files' filter field is one.
_Avoid:_ search box

**Tab view:**
A strip of titled tabs over the content of the one selected, a click on a
tab showing its content instead; the toolkit's `TabView`.
_Avoid:_ tab widget, tab control, notebook, tab (alone, for the whole)

**App icon:**
An image of an app's icon from its bundle, or the generic app icon when it
has none or it can't be read; the toolkit's `AppIcon`.
_Avoid:_ app image, bundle icon

**Icon tile:**
A square button holding an app icon, its fill showing a state the app
gives; the toolkit's `IconTile`. Each dock tile is one.
_Avoid:_ dock icon

**Link:**
A button drawn as underlined text in the link color, under a
pointing-hand cursor, which may carry a URL and can show whether it was
visited; it opens nothing unless the app handles it. The toolkit's `Link`.
_Avoid:_ hyperlink, link label, link button

**Undo stack:**
The undo steps of a document, a window or an app, which Undo and Redo walk,
with a clean mark at the last save; the undo library's `UndoStack`. The
toolkit's Edit menu items act on the stack of the window that last had
keyboard focus.
_Avoid:_ undo manager, history, undo buffer

**Undo step:**
One change an undo stack can undo and redo as a whole, titled by its
name in the Edit menu, such as `Undo Rename`; a field's or text
area's typing is one too.
_Avoid:_ command, action (an item is a menu's)

**Typing step:**
An undo step, named `Typing`, holding one run of a field's or text area's
edits, which the toolkit registers in an undo stack as it applies the
keys in the app, and undoes and redoes there; the scene worker keeps no
undo steps. A text field's drop from the stack when it loses keyboard
focus.
_Avoid:_ text undo

**Stand-in step:**
A keyed undo step of its own, never grouped with others, that its owner
can drop, or put back across the stack, by its key: the toolkit's Typing
steps and the app framework's Reload step. The undo library's `StandIns`.
_Avoid:_ external step, proxy step

**Memory port:**
What code allocates through when it must hear that memory ran out rather
than abort, with the small containers over it that report the same; the
memory library's `MemoryPort`.
_Avoid:_ allocator (for the port), arena

**Memory library:**
`org.solibre.memory`, the header-only public library holding the memory
port and its containers, under the toolkit and the undo library; it
installs no shared object.
_Avoid:_ base library, allocator library

**In-memory Config:**
The config library's Config when Open refused it:
it serves the defaults and the app's own edits from memory, is always
synced, has no descriptor and stores nothing, so an app needs no case of
its own for a refused open.
_Avoid:_ offline config, dummy config

**System Settings:**
The app `org.solibre.system-settings`, the one place the system's own
settings are changed, such as the variant; not an app's own `Settings…`
item.
_Avoid:_ preferences, control panel

**Spreadsheet:**
The app `org.solibre.spreadsheet`, which edits a sheet of numbers, text
and formulas, kept as a CSV document.
_Avoid:_ spreadsheet app, workbook

**Grid:**
A two-dimensional, scrolling grid of cells with column and row headers in
a window, whose one selected cell and pending edit the toolkit holds and
moves in the app, and which the scene worker draws and scrolls, drawing
only the cells it shows; the toolkit's `Grid`. It shows the text the app
gives each cell, and the text typed on a cell, and holds no values of its
own.
_Avoid:_ table, table view, data grid

**Cell editor:**
The text field a grid makes and owns, which an edit opens in over its
cell. It's styled as the cell: no frame, the cell's fill and font, and its
text where the cell's text is drawn. Earlier specs call it Spreadsheet's
edit field.
_Avoid:_ field editor, in-cell editor, overlay field

**Linked field:**
A text field an app links to a grid with `SetLinkedField`, in which an
edit of the selected cell can open as well as in the cell editor; the grid
keeps the two in step while an edit is open, and what the field shows
otherwise is the app's. Spreadsheet's formula bar is one. Earlier specs
call it the grid's formula bar.
_Avoid:_ formula bar (outside Spreadsheet), bar, buddy field

**Sheet:**
The cells of one Spreadsheet document, addressed by column letter and row
number, such as `B7`.
_Avoid:_ worksheet, tab, spreadsheet (for the document)

**Cell:**
One place in a sheet, holding its input as typed or read, and its value:
empty, a number, a text, or an error such as `#DIV/0!`.
_Avoid:_ field (a field is a text control)

**Formula:**
A cell's input starting with `=`, such as `=SUM(A1:A3)`, whose value is
recalculated whenever a cell it refers to changes.
_Avoid:_ expression, function (a function is one part of a formula)

**Theme right:**
The right to change the variant, which the display core gives only to a
built-in app whose manifest claims it with `rights="theme"`.

### Desktop

**Desktop:**
`org.solibre.desktop`, the privileged client that draws the menu bar, the
dock, open menus and About Solibre.
_Avoid:_ shell, panel, launcher

**Desktop window:**
A window of the desktop's own kinds (the bar, the dock, an open menu):
undecorated, at a place the desktop gives, above every app's window.

**Variant:**
The theme's `light` or `dark` set of colours, which the whole screen is
drawn in; shown to the user as Dark mode off or on, and kept by the
display core in the config service.
_Avoid:_ appearance, mode, theme (for the variant alone)

**Menu bar:**
The bar across the top of the screen showing the System menu and the
focused app's menus.
_Avoid:_ top bar, panel

**Dock:**
The strip along the bottom of the screen with one tile for each found app.
_Avoid:_ taskbar, launcher

**Tile:**
One app's place in the dock: its icon, on a background that shows whether
it is running or the focused app.
_Avoid:_ dock icon, item

**System menu:**
The leftmost menu, titled `Solibre`, which belongs to no app.

**App menu:**
The menu titled with the focused app's name, holding About, Settings and
Quit, which the desktop provides for every app; About opens the app's own
About window.

**Further menus:**
The menus an app declares itself, shown after its app menu.

**Item:**
One entry of a menu, which can be picked, or a separator.
_Avoid:_ menu entry, action

**Checkable item:**
An item of a menu bar's menu or a pop-up menu that can show a check mark,
left of its title, which the app sets and clears; picking it never changes
the mark by itself. Every item of a menu holding one keeps room for the
mark, so titles never move.
_Avoid:_ toggle item, check menu item, checkbox (a Checkbox is a window's control)

**Submenu:**
A menu of items and separators opened from an item of a menu bar's menu,
its submenu item, such as Open Recent; one level only, and never from a
pop-up menu.
_Avoid:_ cascade menu, flyout, child menu

**Shortcut:**
A key combination with Super (the Command key on a Mac keyboard, the
Windows key on a PC's), such as Super+Q, that picks an item without
opening its menu. Super also edits text in fields and text areas, when no
shortcut takes the key; Ctrl is left to apps.
_Avoid:_ accelerator, hotkey

### Users

**Built-in user:**
The one user Solibre has until accounts come, named `user`, with no
login.

**Home folder:**
The built-in user's folder, `/users/user/`, shown in Files as `Home`.
_Avoid:_ home directory

**Computer:**
The root folder `/`, shown as the first place of Files' sidebar and the
first button of its path bar outside the home folder.
_Avoid:_ `Root` or `File System` as the place's name

**Trash:**
Where Files moves what the user throws away, each with a record of where
it came from, so it can be put back until the Trash is emptied; shown as
the sidebar's `Trash` place.
_Avoid:_ recycle bin, wastebasket, deleted items

**Pinned folder:**
A folder the user added to Files' sidebar, below its places, kept
by the pinned-places service and shown in Files' sidebar, the Save and
Open windows showing those below the home folder.
_Avoid:_ favourite, bookmark, shortcut (a shortcut is a key combination)

**Pinned-places service:**
`org.solibre.pinned-places`, the service that alone keeps the pinned
folders, in the config service under its own app id, and sends every
change to every app connected to it; apps reach it through its client
library.
_Avoid:_ pins service, sidebar service

### Build

**Store:**
The Docker volume `softwareforliberty-solibre-os-store`, shared by every checkout, holding
each built thing once under its key: objects and programs, native and
target builds, unit records, and pass records. An entry is written once and never
changed; trimming removes the least recently used when the store is over
its cap, never a pass record, and a pass record goes once unused for 14
days. It also holds every other thing checkouts share, which are not
entries: the vendor folders, the seed trees, the amd64 root filesystems
`amd64/<h>/`, the fuzz corpora `fuzz-corpus/<harness>/` and clang-tidy's
cache, `tidy-cache/`. It is the shared instance's volume.
_Avoid:_ cache, object cache, ccache

**Unit record:**
A store entry of the `units` kind that finds a test unit's object without
preprocessing the unit: the paths inside the checkout that a traced `-E`
run of the unit read or looked for, and a digest of what they held, keyed on
the compile command, the image and the preprocessor's environment
(ADR 0012). Beside each, a unit object record names the object the unit
gives with one program's Mull key text. Both are trimmed like objects,
least recently used first, not kept as pass records are. The audit's
mutation check uses them.
_Avoid:_ manifest, direct mode

**Target build:**
One vendor package built for Solibre, such as the kernel, musl or libc++,
kept whole as one store entry: its outputs, never its build tree.
_Avoid:_ package build, vendor build

**Key:**
The SHA-256 of everything that makes one store entry differ from another,
such as an object's preprocessed source, flags and compiler.
_Avoid:_ hash (for the key itself), id

**Instance:**
One long-lived container and one volume, which every step reaches by
`docker exec`; nothing starts or stops a container per step or per run.
_Avoid:_ environment, sandbox (for the whole instance)

**Shared instance:**
The one instance every checkout shares: the container
`softwareforliberty-solibre-os-shared`, the only instance with a network, and
the store. It fetches the vendor sources and builds the seed trees.

**Checkout instance:**
A checkout's own instance, offline: the container and work volume
`softwareforliberty-solibre-os-main-<hash6>` for the main checkout, the
hash of its folder's path as `scripts/lib/checkout-suffix.sh` makes a linked
worktree's, and `softwareforliberty-solibre-os-<suffix>` for a linked
worktree, with its suffix's leading `-` dropped.

**Work volume:**
A checkout instance's volume, named as its container, holding the upper
layer of its build tree, fixed folders that each gate or audit run
empties and reuses, and the step log, in `logs/`, which no run empties.
_Avoid:_ build volume, objects volume

**Time line:**
A line `step::timed`, `step::run` and the step log print:
`[<date> <time>] start: <name>`, `ok: <name> (<n> s)` or
`==> <name> failed (<n> s)`.

**Step log:**
A checkout instance's log of its steps, hold waits and image builds, one time
line at each start and end, in its work volume's `logs/`, capped at two parts
of 4 MiB.

**Seed tree:**
A build tree in the store, `seed/<commit>/`, of one commit of `master`,
built once by the shared instance, published by `tools/store` and never
changed, that is the read-only lower layer of each checkout's build tree.
It is not an entry, and the cap doesn't count it.

**Step:**
One command a script or make target runs in an instance, inside its own
sandbox in a checkout instance, and for the seed build in the shared
instance.

**Sandbox:**
What gives one step its isolation inside an instance's container: its own
processes, `/tmp`, read-only paths, capabilities, user and limits.

**Gate copy:**
vibes' throwaway worktree of what's staged, or rules-bite's, with
`VIBES_GATE_CHECKOUT` naming its checkout; it runs in that checkout's
instance.

**Child worktree:**
An audit or slow-test worktree vibes makes in a checkout,
`.vibes/<name>/audit` or `.vibes/<name>/check-all`, which runs in that
checkout's instance, its **parent checkout**'s, and has none of its own.

**Clean result:**
What clang-tidy's cache remembers of a C++ source it found clean: an empty
file `tidy-cache/<key>` in the store, under a key of the source's inputs
(by content) and clang-tidy's settings. It is not an entry: owner lists
collect it, and the store's trim never removes one.

**Pass record:**
The store's record that a test program passed, under a key of its build, the
test data and the image's id, with the coverage file a coverage build keeps in
it.

**Full-run pass:**
The store's entry recording that `scripts/on-commit/gate.bash --all` passed every check
on a clean checkout of one tree, which lets the audit skip its `gate` step
on that tree in any checkout.
_Avoid:_ check-all pass

**Vendor folder:**
The folder of the store, `vendor/<pkg>@<VERSION>-<hash>/`, holding one
vendor package's sources at one pin, shared by every checkout that pins
it, filled once and seen read-only.
_Avoid:_ vendor volume

**Disk floor:**
The free space, 60 GB unless set, under which a build refuses to start.

**Harness:**
A libFuzzer program the audit builds to feed generated inputs to one
parser or decoder, such as `fuzz_parse` or `fuzz_icon`.
_Avoid:_ fuzzer (for one harness), fuzz target

**Seed corpus:**
A harness's committed inputs, `src/<kind>/<bundle>/tests/fuzz/corpus/<harness>/`
or, for internal code, `src/internal/<id>/tests/fuzz/corpus/<harness>/`,
written by hand or by `make update-fuzz-seeds`, never by fuzzing.

**Fuzz corpus:**
A harness's inputs found by fuzzing, the store's `fuzz-corpus/<harness>/`,
shared by every checkout, grown by each audit that explores the harness
and written only by `tools/store`. It is not an entry.
_Avoid:_ fuzz cache, stored corpus

**Engine:**
The Docker engine's Linux machine that every instance's container runs in,
whose load every container sees.
_Avoid:_ host (for the engine), VM

**Timed check:**
An audit check that runs a native program timing the code against its
specs' targets: `text area speed`, `sheet speed`, `slider speed`,
`controls speed` and `image pieces speed`.
_Avoid:_ benchmark, perf test

**Target:**
The time a spec states a figure should take, such as text-editor Q3's
100 ms first frame. A figure over it but under its failing limit is printed
as over target and passes.
_Avoid:_ budget, limit (for the target)

**Failing limit:**
A target times the one headroom factor, 1.10, above which a timed check's
figure fails (steadier-speed-checks R9).

**Settle:**
A round trip from the smoke flow, through display-core and each scene
worker, to every app with a window, answered only once the app has handled
everything sent to it before; counted in the window record's `<settled>`
(steadier-speed-checks R19).
_Avoid:_ sync (the core's frame sync)

**Image comparer:**
The one long-lived step of kind `compare`, `python -m tools.imagecmp
serve`, that a smoke run sends all its screen comparisons to, one request
a line, instead of a step for each.
_Avoid:_ compare server, comparator
