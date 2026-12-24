# 21. UI parts apps could share go in the toolkit

Status: amended by 0035

Text Editor built its Save and Open windows, alerts and document flow
inside the app, and the next document app then needed them too. Any
widget or UI behavior that more than one app could use goes in the
toolkit, `org.solibre.toolkit`, not in an app and not in a private
library made for two apps. When it is unclear whether something is
toolkit material, the stock parts of macOS's AppKit, Windows, Qt and
SerenityOS's LibGUI decide: what they ship as stock, the toolkit offers;
what each of them leaves to apps, such as a spreadsheet's formula bar,
stays in the app. Parts are grouped by what they do, after AppKit where
it has the part.

## Considered options

- **Each app keeps its own:** copies drift, as Text Editor's dialogs
  already would in Spreadsheet.
- **A private library per shared need** (ADR 0016), such as the
  `org.solibre.documents` Spreadsheet's design first chose: another
  bundle, export list and gate rules for what every platform's toolkit
  ships, and a second place app authors must look.

## Consequences

- A private library needs a reason the toolkit can't hold the code, such
  as a dependency above it (Files' folder list) or a service's internals.
- The toolkit can't depend on Files or any library above it; where a
  toolkit part needs one, it takes a port the app fills, as the document
  layer's `FileChoosers` does (ADR 0022).
- Apps that predate the rule, such as Text Editor, move onto the
  toolkit's parts in runs of their own.
