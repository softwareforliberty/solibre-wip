# How-to guides

Each guide does one task. The [tutorial](tutorial.md) shows the first steps.

## Show a stock icon

Call `Image::SetStockIcon(icon, size)` with a `toolkit::StockIcon` and a size of 1
to 48 units. Never name a folder or a file: a theme can then be swapped without
the app changing.

## Add a kind icon to the theme

1. Draw `<name>.svg` in `src/icons/org.solibre.icons/`, on the same grid as its
   neighbors.
2. Add `<name>:16` to `ICONS_ICONS` in the Makefile, so the build rasterizes it to
   `<name>-1x.pam` and `<name>-2x.pam` and installs both.
3. Add a value to `StockIcon` in the toolkit's `stock_icon.h` and map it to the
   name in the toolkit's core, with a test.
4. Add the icon to the [reference](reference.md).

Each raster is a regular file of at most 40 KiB; the toolkit reads no link.

## Test a lookup against a theme folder

The toolkit's native tests give the lookup a theme folder through a test seam, so
the fallback to the default theme is covered without the edition's files. Put the
rasters of the icons you want in a temporary folder and give it as the theme.

## Make another theme

A theme is a folder of rasters with a manifest, in a bundle of the kind `icons`.
For now the toolkit reads only the default theme; choosing a theme, and machine
and user themes taking effect, are later tasks.
