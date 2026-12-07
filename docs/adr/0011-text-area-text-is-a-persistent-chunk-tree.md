# 11. A text area's text is a persistent tree of chunks, not a string

A text area holds a text as large as memory allows, and every key, frame,
press and scroll must lay out only the paragraphs it shows and edits,
finding its place in the text at a cost growing at most with the
logarithm of the text's size (text-editor R2, R45, Q3). So the scene worker and the
toolkit both hold an area's text as one pure type, `scene::TextRope` in
`src/org.solibre.display/scene/`: a balanced tree of immutable UTF-8
chunks, each node summing its bytes and line breaks, where an edit makes a
new root that shares every untouched node with the old one. The toolkit's
public `AreaText` is a handle to such a root, so `TextArea::Text()` reads
it by chunks, never as one `std::string`.

## Considered options

- **One `std::string`:** an edit in the middle of a 128 MiB text moves
  64 MiB, about 10 ms, past Q3's 1.0 ms for the toolkit and against R45.
- **A gap buffer:** cheap edits at one place, but moving the gap costs the
  distance moved, so Super+Down then a key at the start costs the text's
  size.
- **A mutable piece table or rope:** edits as cheap, but each undo step, a
  pending `area-edited`'s text, the commit's copy and a save's snapshot
  then need copies; sharing makes each of them a pointer.
- **A persistent flat table of shared chunks** (the text-editor spike's):
  measured at 11 to 20 µs an edit at 128 MiB, but each edit rebuilds the
  whole table, so its cost grows with the text, about 1 ms at 8 GiB and
  more past it, against R45 at any size memory allows; and copying it
  copies the table unless it sits behind one more pointer.

## Consequences

- A `TextRope` value is a pointer to its root, so copying one, for the
  pending and committed trees, an undo step, a kept edit or the toolkit's
  `AreaText`, costs O(1).
- `AreaText` is in the toolkit's public API: an app reads a text area by
  `ForEachChunk` and `Copy`, and compares two texts with `==`, whose cost grows
  only with the parts they don't share, which is how Text Editor knows a
  document is edited.
- A set text's chunks point into its sealed memfd's mapping, which lives
  while any root holds one of them; edited chunks are the process's own.
- The tree allocates only through the allocator it is given, so failing
  allocations are tested and a text a process can't hold changes nothing.
