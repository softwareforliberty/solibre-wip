# Explanation

## Why documents left the toolkit

The toolkit holds widgets. A document (a file, a save, a close that asks) is
not a widget, and a toolkit that knew documents also had to know where they
come from. The document layer and the Save and Open port now live here
(app-framework R8, R10), so the toolkit stays small and every app that opens
documents shares one implementation.

## The controller watches its windows by their own events

`DocumentController` hears a window close by `Window::OnClosed` and closes a
window by `Window::Close`, both public toolkit calls. It names no private
toolkit header, so the toolkit can change inside without moving the framework
(app-framework R32).

## Settle

A document is settled before it is saved or closed: pending edits are applied
and a done callback says whether it may go on. The controller never writes
bytes the document has not settled.

## Why a reload is a step, and who says the window held it

A file that changed under an open document is read into the window the user
is looking at, so the document keeps its place and focus; the user decided to
discard the window's version, and the reload is one undo step so the decision
can be taken back (R15). The window may still refuse the new content after
`Read` returned, as a text area does when its worker has no memory. Until the
app says the window holds what `Read` gave (`Accepted()`), a refusal is the
reload's and the framework takes the step and clean mark back (ADR 0038);
after it, the content is the window's and a refusal only shows No memory.

## The bridge to the file-chooser library

The Save and Open windows are the file-chooser library's. The framework's
`FileChoosers` is a small interface of its own types; `MakeFileChoosers` bridges
it to the library's `FolderChooser`, converting the library's answers into the
framework's. An app therefore links the framework alone, and the library
behind the bridge can change without an app noticing. A third-party app that
wants the file-chooser or the file operations directly may link them itself:
both are public (app-framework R17, R18).

## Stable ABI

Entry headers are a stable ABI, exported by the version node
`SOLIBRE_APP_FRAMEWORK_0`; the pure core and the system edge stay hidden.
