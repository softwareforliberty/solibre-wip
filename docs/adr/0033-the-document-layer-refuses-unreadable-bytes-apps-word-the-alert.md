# 33. The document layer refuses unreadable bytes; apps word the alert

Amends 0022, whose layer refused bytes as not text.

ADR 0022's layer named text in what every document passes through it: the
chunks a document writes were `TextChunks`, a read's refusal was
`Refusal::kNotText`, and the layer worded its alert "isn't UTF-8 text".
Image Editor, and any later app whose documents aren't text, couldn't use
it without a refusal that says the wrong thing. So the layer is
format-neutral: a document writes `Chunks` of bytes, refuses a read as
`Refusal::kUnreadable` ("this app can't read the bytes"), and the app words
the alert with `DocumentOptions::unreadable`, which defaults to "can't be
opened because this app can't read it." Text Editor and Spreadsheet set
the old "isn't UTF-8 text" wording, so their alerts are unchanged.

## Considered options

- **A refusal per format** (`kNotText`, `kNotAnImage`, ...): each new
  format would add a value to the layer, and the layer would hold wording
  for formats it knows nothing about.
- **Keep `kNotText`, and let non-text apps reuse it:** Image Editor's
  alert would say a picture isn't UTF-8 text.

## Consequences

- 0022's consequence that a `Document` "may refuse bytes as not text ...
  and the layer shows Not text" now reads: it may refuse them as
  unreadable, checking text with the layer's `IsText` when it reads text,
  and the layer shows the app's `unreadable` wording.
- `IsText` stays in the layer, as the check text apps share; Text Editor
  uses it in its shell rather than keeping a UTF-8 check of its own.
- No alias of the old names stays: every app moves in the same change.
