# 31. Icon themes are a kind of their own

Files' bundle held the icons of entry kinds (folder, text, image and so on)
that the Save and Open windows of every app show too. Those icons now live
in an icon theme: a bundle of the new kind `icons`, found at
`/system/current/icons/{bundle}/`, `/components/icons/{bundle}/` and
`/users/{user}/components/icons/{bundle}/`, with its source in
`src/icons/{bundle}/` (ADR 0015). Apps ask the toolkit for a stock icon by a
typed name and never name a folder or file, so a theme can be swapped
without any app changing. A kind of its own, as fonts are, because a theme
is data many components read, chosen by the user, with no code and no ABI.

## Considered options

- **In the file-chooser library's bundle:** Files' window and every other
  app's icons would depend on one library's folder, and a second theme
  could not replace them.
- **Under `libraries/` or the toolkit's bundle:** a theme is not a library,
  and a user theme could then only be installed as one.
- **Linux's `/usr/share/icons/<theme>/`:** Solibre's hierarchy has no
  `/usr`; its scopes hold bundles by kind. Linux's grouping of icons into
  named themes is kept.

## Consequences

- For now the toolkit reads only the edition's default theme,
  `org.solibre.icons`; choosing a theme, and machine and user themes taking
  effect, come later. An icon a theme lacks comes from the default theme.
