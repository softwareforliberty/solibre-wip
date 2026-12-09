# 12. An app's rights are claimed in its manifest and honoured only for built-in bundles

Some apps need a power others mustn't have, first System Settings' theme
right. A manifest claims a right with `rights`, and the display core gives
it to a connection it made for a start of a found app whose bundle is in
`/system/current/applications/`, keying on no app id. The edition's image
is the one place an app can't be dropped by a user, so a right follows
where the bundle lives and how its connection was made (ADR 0001), never
what the app says over it or which id it bears.

## Considered options

- A list of app ids in the core: any bundle under `/applications/` can
  take a built-in app's id (desktop R6), and every new right means
  editing the core.
- Honouring the claim wherever the bundle is: any app a user copies in
  could switch the variant for every other app.

## Consequences

- A bundle under `/applications/` that replaces a built-in app by its id
  starts as usual but loses the right, printing nothing.
- A new right is a new `rights` value and a check in the core, with no
  change to where rights are honoured. Since `rights` holds one value
  today, the second right also makes it a list, changing the manifest's
  grammar, `Manifest`, `FoundApp` and the manifest fuzz seeds.
