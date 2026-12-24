# 30. The file chooser is a library, not part of the toolkit

Status: amended by 0035

ADR 0021 puts every UI part more than one app could use in the toolkit, and
macOS's AppKit, Qt and SerenityOS's LibGUI all ship a file chooser as stock.
Solibre's Save and Open windows are headed elsewhere: the file portal will
show them from a trusted service, so that a sandboxed app sees only the file
the user chose, never the folders. So the folder list, path bar, sidebar, Go
to Folder and the ready-made Save and Open windows are the private library
`org.solibre.file-chooser`, which Files, the apps that save documents and,
later, the portal's service link; an app reaches the windows only through
the toolkit's `FileChoosers` port (ADR 0022), which the portal can answer in
their place without the app changing. This is the "reason the toolkit can't
hold the code" that ADR 0021's consequences ask for: the code must be able to
leave the app's process, and the toolkit is what stays in it.

The Trash stays in the file-operations library, `org.solibre.file-operations`,
beside the other file operations, and is not a service, until a feature such
as Put Back from any app needs one place that owns the Trash's records.

## Considered options

- **In the toolkit, as other platforms do:** every app would link the
  chooser's views and its reading of folders, and the port's other side
  would be the app's own process, which the portal must not trust.
- **One library holding the chooser and the file operations:** an app that
  only moves a file to the Trash would link the toolkit's views through it,
  and a service could not use the operations without a toolkit.
- **A Trash service now:** no feature needs one yet; the records' format
  (ADR 0017) and `renameat2`'s no-replace already make two apps' use safe.

## Consequences

- No call of the windows' entry-point header reads or sets their folder,
  rows or selection: the portal could not answer such a call.
- The pins port and the folder source are handed in by the app, so the
  library depends on neither the config library nor the pinned-places
  client.
