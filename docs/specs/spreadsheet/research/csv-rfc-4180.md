# Do R28 and R30 of the spreadsheet draft spec match RFC 4180?

Checked: 2026-12-14, against RFC 4180 (October 2005), section 2 (rules
1 to 7 and ABNF) and section 3 (text/csv registration), and the draft spec
`.vibes/spreadsheet/draft/spec.md` R28 to R30 as of today.

## Answer

Yes. R30's writer produces RFC 4180 CSV, apart from the RFC's ASCII-only
TEXTDATA (see below). R28's reader accepts all RFC 4180 CSV and reads it as
the RFC means. R28 also accepts more than the RFC allows: lone LF or CR as
record ends, a `"` inside an unquoted field, text after a closing quote, an
unclosed quote, and a leading U+FEFF. These are deliberate extensions, not
conflicts. Two points are only implied and could be stated outright: spaces
around a field are part of it, and a zero-byte file has no records. The
second differs from the RFC's grammar.

## Findings

Line ends:
- RFC: records are delimited by CRLF (rule 1), and the last record "may or
  may not have an ending line break" (rule 2). The ABNF says the same:
  `file = [header CRLF] record *(CRLF record) [CRLF]`. [1]
- RFC section 3 says the type uses CRLF, but "implementors should be aware
  that some implementations may use other values". [1]
- R28 ends records at CR LF, as the RFC does, and also at a lone LF or CR.
  The RFC doesn't allow these, but section 3's warning covers them. R28 adds
  no record after a final record end, which matches the optional last CRLF.
- R30 ends every record in CR LF, the last included. Rule 2 allows this.

Quoting and doubled quotes:
- RFC: any field may be quoted (rule 5). Fields holding line breaks, `"` or
  `,` "should" be quoted (rule 6). Inside a quoted field, a `"` is written as
  `""` (rule 7). The ABNF is
  `escaped = DQUOTE *(TEXTDATA / COMMA / CR / LF / 2DQUOTE) DQUOTE`, so a
  quoted field may hold a lone CR or LF too. [1]
- R28: a field starting with `"` is quoted, `""` inside it reads as one
  `"`, and it may hold `,`, CR and LF. This matches the RFC.
- R30 quotes a field when it holds `,`, `"`, CR or LF, and doubles each
  `"`. This matches rules 6 and 7. Quoting a lone CR or LF is required,
  because the ABNF's `non-escaped = *TEXTDATA` excludes CR and LF. R30 never
  quotes a field that doesn't need it, which rule 5 allows.
- R28's lenient cases are outside the RFC. The RFC forbids a `"` in an
  unquoted field (rule 5, and TEXTDATA excludes %x22). It has no grammar for
  text after a closing quote or for an unclosed quote. R28 gives these
  inputs a meaning where the RFC gives them none. It changes the meaning of
  no input that is valid RFC 4180.

Spaces:
- RFC rule 4: "Spaces are considered part of a field and should not be
  ignored." TEXTDATA includes %x20. [1]
- R28 doesn't say this outright. It follows from "each field's text is its
  cell's input" together with R2's "never trims". One consequence: by R28, a
  field such as ` "a"` (space before the quote) doesn't start with `"`, so
  it is unquoted and keeps the space and both quotes. That agrees with the
  RFC, which makes such a field invalid, and with common readers. R30
  writes spaces as they are, which the RFC allows.

Where R28/R30 differ from the RFC:
1. Lone LF or CR as a record end (R28): an extension, flagged by RFC
   section 3.
2. The lenient quote cases and the dropped leading U+FEFF (R28): the RFC
   doesn't define them. They are extensions.
3. A zero-byte file (R28): R28 reads it as no records. In the RFC's ABNF,
   `record = field *(COMMA field)` and `non-escaped = *TEXTDATA` may be
   empty, so an empty file is one record with one empty field. The two
   readings give the same sheet (all cells empty), so this changes nothing
   the user sees.
4. Character set (R30): the RFC's `TEXTDATA = %x20-21 / %x23-2B / %x2D-7E`
   is printable ASCII only. R30 writes UTF-8, tab and other bytes unquoted.
   The RFC registers an optional `charset` parameter, so non-ASCII text is
   expected, but its ABNF doesn't cover it. This is common practice, and
   readers accept it.
5. The header line (rule 3) is optional, and its presence is signalled by
   the MIME `header` parameter. R28 treats record 1 as row 1, which is
   allowed.

## Sources

1. RFC 4180, "Common Format and MIME Type for Comma-Separated Values (CSV)
   Files", https://www.rfc-editor.org/rfc/rfc4180.txt, read 2026-12-14.
2. Draft spec R2 and R28 to R30,
   /Users/reecefowell/Projects/my-foss/os/.claude/worktrees/spreadsheet-app/.vibes/spreadsheet/draft/spec.md,
   read 2026-12-14.

## Not settled

None against the RFC. One finding is about the spec's own consistency, not
the RFC. R28 drops a leading U+FEFF, but R30 writes A1 unquoted when its
input starts with U+FEFF. That cell would then not read back byte for byte,
which R30's last sentence promises. R30 could quote a field starting with
U+FEFF, or the spec could accept the loss. That is a choice for the spec's
author.
