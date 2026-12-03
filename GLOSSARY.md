# Glossary

Solibre is an operating system on the Linux kernel, with its own
filesystem hierarchy, display server, widget toolkit and desktop. These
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
as `files.app` or a library's `org.solibre.toolkit/0/`.
_Avoid:_ package

**Manifest:**
A bundle's `manifest.kdl`; an app's gives its id, name, entry program and
icon.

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

### Desktop

**Desktop:**
`org.solibre.desktop`, the privileged client that draws the menu bar, the
dock, open menus and About windows.
_Avoid:_ shell, panel, launcher

**Desktop window:**
A window of the desktop's own kinds (the bar, the dock, an open menu):
undecorated, at a place the desktop gives, above every app's window.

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
Quit, which the desktop provides for every app.

**Further menus:**
The menus an app declares itself, shown after its app menu.

**Item:**
One entry of a menu, which can be picked, or a separator.
_Avoid:_ menu entry, action

**Shortcut:**
A key combination with Super (the Command key on a Mac keyboard, the
Windows key on a PC's), such as Super+Q, that picks an item without
opening its menu. Ctrl is left to apps.
_Avoid:_ accelerator, hotkey

### Users

**Built-in user:**
The one user Solibre has until accounts come, named `user`, with no
login.

**Home folder:**
The built-in user's folder, `/users/user/`, shown in Files as `Home`.
_Avoid:_ home directory

### Build

**Store:**
The Docker volume `myfoss-os-store`, shared by every checkout, holding
each built thing once under its key: objects and programs, native and
target builds, and test records. An entry is written once and never
changed; trimming removes the least recently used when the store is over
its cap. It also holds every other thing checkouts share, which are not
entries: the vendor folders and clang-tidy's cache, `tidy-cache/`.
_Avoid:_ cache, object cache, ccache

**Target build:**
One vendor package built for Solibre, such as the kernel, musl or libc++,
kept whole as one store entry: its outputs, never its build tree.
_Avoid:_ package build, vendor build

**Key:**
The SHA-256 of everything that makes one store entry differ from another,
such as an object's preprocessed source, flags and compiler.
_Avoid:_ hash (for the key itself), id

**Work volume:**
A checkout's own Docker volume of build trees, `myfoss-os-build-obj$S`.
_Avoid:_ build volume, objects volume

**Vendor folder:**
The folder of the store, `vendor/<pkg>@<VERSION>-<hash>/`, holding one
vendor package's sources at one pin, shared by every checkout that pins
it, filled once and mounted read-only.
_Avoid:_ vendor volume (but for the old Docker volumes
`scripts/migrate-store` removes)

**Run volume:**
A Docker volume one run of a script makes for itself and removes when it
ends, however it ends.
_Avoid:_ scratch volume, temp volume

**Disk floor:**
The free space, 60 GB unless set, under which a build refuses to start.
