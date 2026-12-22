# Text Editor

For its users. Text Editor edits plain UTF-8 text: a window of many lines that
wraps, scrolls and takes the keys of a Mac text field. It starts from its tile
in the dock with an empty `Untitled` window, and it opens any text file you
double click in Files.

It keeps one document to a window, saves a file whole so a failed save never
leaves it half written, and has no clipboard, no find and no menus beyond
`File` yet.

## The pages

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | write a note, save it, close and open it again, step by step |
| [How-to guides](how-to.md) | open a file from Files, save as another name, answer an alert, undo, open many windows, quit with edits |
| [Reference](reference.md) | look up the windows, the menu, the keys, the alerts and the limits |
| [Explanation](explanation.md) | understand how it holds a huge text, why a save writes a new file, and what it leaves out |

## Also

- [The spec](../../../../docs/specs/text-editor/spec.md) says exactly what Text
  Editor does, and [the design](../../../../docs/specs/text-editor/design.md) how it
  is built; [the decision record](../../../../docs/adr/0011-text-area-text-is-a-persistent-chunk-tree.md)
  says why a text area's text is a tree of chunks.
- [The file-chooser library's docs](../../../libraries/org.solibre.file-chooser/docs/README.md)
  cover the list its Save and Open windows show, and [the toolkit's](../../../libraries/org.solibre.toolkit/docs/README.md)
  the `TextArea` it is built on.
- [The docs index](../../../../docs/README.md) links the docs of every component.
