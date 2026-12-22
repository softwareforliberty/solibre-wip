# The default icon theme

For app and theme authors. `org.solibre.icons` is the edition's default icon
theme: the icons of the entry kinds, a folder, a document, a text file, an image,
a PDF, audio, video, an archive and the Trash. It is a bundle of the kind `icons`,
which holds data only: no code, no library and no ABI.

An app never names the theme, a folder or an icon file. It asks the toolkit for a
stock icon by a typed value, `toolkit::StockIcon::kFolder`, and shows it with
`Image::SetStockIcon(icon, size)`.

## The pages

The docs are in four kinds. Pick the one that matches what you need now.

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | learn the theme by showing a stock icon and then adding one to a theme |
| [How-to guides](how-to.md) | do one task: show an icon, draw a new one, test a lookup against a theme folder |
| [Reference](reference.md) | look up every icon and its files, and where a theme is found |
| [Explanation](explanation.md) | understand the lookup, the fallback and why a theme is a kind of its own |

## Also

- [The spec](../../../../docs/specs/file-libraries/spec.md) (R29 to R32) says what
  the theme and the stock icons do.
- [The design](../../../../docs/specs/file-libraries/design.md) gives the
  theme's place in the build.
- [ADR 0031](../../../../docs/adr/0031-icon-themes-are-a-kind-of-their-own.md)
  records why icon themes are a kind of their own.
- [The toolkit's docs](../../../libraries/org.solibre.toolkit/docs/README.md)
  describe `StockIcon` and `Image::SetStockIcon`.
- [The docs index](../../../../docs/README.md) links the docs of every component.
