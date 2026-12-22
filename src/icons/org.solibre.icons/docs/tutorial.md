# Tutorial: show a stock icon

You will show the folder icon in an `Image` of a window, then see how a theme
holds it. It takes about five minutes.

## 1. Include the stock icons

```cpp
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/stock_icon.h>
```

## 2. Show the icon

```cpp
toolkit::Image image;
const auto shown = image.SetStockIcon(toolkit::StockIcon::kFolder, 16);
```

`16` is the side in units. The toolkit reads the rasters in your process, with no
service, and shows them again at each change of scale. Misspell the icon and the
code does not compile. If neither the theme nor the default theme has the icon,
`SetStockIcon` gives `Error::kIconUnreadable` and the image shows as an
unreadable icon does.

## 3. See what holds it

The theme's source is `src/icons/org.solibre.icons/`: `folder.svg` and the other
kind icons. The build rasterizes each to `folder-1x.pam` and `folder-2x.pam`,
16 and 32 pixels, in the theme's folder of the edition,
`/system/current/icons/org.solibre.icons/`.

## Next

- [The how-to guides](how-to.md) show how to draw an icon of your own.
- [The reference](reference.md) lists every icon.
