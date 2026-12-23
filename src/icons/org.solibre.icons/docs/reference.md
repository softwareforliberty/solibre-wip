# Reference

## Where a theme is found

A theme is a bundle of the kind `icons`, with its source in `src/icons/<bundle>/`
(ADR 0015). Installed, it is at:

| Scope | Folder |
| --- | --- |
| Edition | `/system/current/icons/<bundle>/` |
| Machine | `/components/icons/<bundle>/` |
| User | `/users/<user>/components/icons/<bundle>/` |

A theme is looked up user first, then machine, then edition. For now the toolkit
reads only the edition's default theme, `org.solibre.icons`.

## The icons

Each icon is a source `<name>.svg` and two rasters, `<name>-1x.pam` and
`<name>-2x.pam`, at 16 units (16 and 32 pixels), in the theme's folder.

| `StockIcon` | Name | Files | For |
| --- | --- | --- | --- |
| `kFolder` | `folder` | `folder.svg`, `folder-1x.pam`, `folder-2x.pam` | a folder |
| `kDocument` | `document` | `document.svg`, `document-1x.pam`, `document-2x.pam` | a document of no known kind |
| `kText` | `text` | `text.svg`, `text-1x.pam`, `text-2x.pam` | a text document |
| `kImage` | `image` | `image.svg`, `image-1x.pam`, `image-2x.pam` | an image |
| `kPdf` | `pdf` | `pdf.svg`, `pdf-1x.pam`, `pdf-2x.pam` | a PDF |
| `kAudio` | `audio` | `audio.svg`, `audio-1x.pam`, `audio-2x.pam` | audio |
| `kVideo` | `video` | `video.svg`, `video-1x.pam`, `video-2x.pam` | video |
| `kArchive` | `archive` | `archive.svg`, `archive-1x.pam`, `archive-2x.pam` | an archive |
| `kTrash` | `trash` | `trash.svg`, `trash-1x.pam`, `trash-2x.pam` | the Trash |
| `kSidebar` | `sidebar` | `sidebar.svg`, `sidebar-1x.pam`, `sidebar-2x.pam` | a stack sidebar's mode button |
| `kMenu` | `menu` | `menu.svg`, `menu-1x.pam`, `menu-2x.pam` | a stack sidebar's menu button |
| `kSearch` | `search` | `search.svg`, `search-1x.pam`, `search-2x.pam` | a stack sidebar's search button |
| `kChevronRight` | `chevron-right` | `chevron-right.svg`, `chevron-right-1x.pam`, `chevron-right-2x.pam` | a collapsed row's arrow |
| `kChevronDown` | `chevron-down` | `chevron-down.svg`, `chevron-down-1x.pam`, `chevron-down-2x.pam` | an expanded row's arrow |

The bundle also has `manifest.kdl`.

## Limits

A raster is a regular file of at most 40 KiB, read with no link followed and no
wait. A size is 1 to 48 units.

## Errors

`Image::SetStockIcon` gives `Error::kIconUnreadable` when the size is out of
range, or when neither the theme nor the default theme has both rasters.
