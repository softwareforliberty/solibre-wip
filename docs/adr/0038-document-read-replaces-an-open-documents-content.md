# 38. `Document::Read` also replaces an open document's content

Amends 0016.

ADR 0016 makes a public library's ABI a promise: no exported name changes
meaning. `appframework::Document::Read` meant "take a file's bytes and
stage them for the `Show` that follows". Reloading a file changed by
another process (file-tracking R15) gives the new bytes to the same open
document, in its window, and its Undo gives back the content before. So
`Read` now also works on an open document: it replaces the content its
window shows, keeping the window's place, size and focus; a `Read` that
fails leaves the content as it was; it pushes no undo step; and a refusal
that comes after it returned, which only a scene worker without the
memory for a text area's text gives
([0039](0039-text-editing-lives-in-the-app.md)), is told to the framework
with the protected `Refused()`, as an open's is. A new protected,
non-virtual `Accepted()` tells the framework the window holds what was
last set. Before the first `Accepted()`, a refusal closes the window, as
an open's does; between a reload's `Read` and the next `Accepted()`, it
is the reload's, which the framework takes back; at any other time it
shows No memory and the window stays open. An app that never calls
`Accepted()` keeps today's `Refused()`. The user chose this on
2026-12-25 over keeping `Read` staging-only.

An app built against the old contract, whose `Read` only stages, still
runs unchanged: its window shows no change on Reload, Undo Reload or Redo
Reload until it meets the new one (file-tracking Q2). Text Editor and
Spreadsheet meet it in the same change.

## Considered options

- **A new virtual, such as `Reload(FileBytes)`:** adds to `Document`'s
  virtual table, breaking every app's subclass built before it.
- **Closing the window and opening a new one:** the window would lose its
  place and focus, and the undo stack would not survive for Undo Reload.
