# Explanation

## Why the kind icons are not in an app

The icons of the entry kinds are the same in Files' window and in every app's
Save and Open windows. They once lived in Files' bundle, so every other app
depended on it. They are now a theme, so no app holds them and no app names a
folder or a file for them.

## The lookup

The toolkit finds a stock icon in its own process, with no service. It reads
`<theme>/<name>-1x.pam` and `-2x.pam` of the theme in use; when the theme lacks
either raster and is not the default theme, it reads the default theme's. With
neither, the image shows as an unreadable icon does. For now the theme in use is
the default one; no machine or user theme is read and none can be chosen (spec
R32). Its native tests give a theme folder through a seam, which covers the
fallback.

## The fallback

A theme may hold only some icons. A theme that draws only a folder and a
document still gives every other kind its default icon, so a third-party theme
is never broken by a kind it forgot.

## Why a kind of its own

A theme is data many components read, chosen by the user, with no code and no ABI.
As fonts are, it is a kind of its own, found in the three scopes' `icons/` folders
and not under `libraries/` or in the file-chooser library's bundle, where a second
theme could not replace it
([ADR 0031](../../../../docs/adr/0031-icon-themes-are-a-kind-of-their-own.md)).
Linux's `/usr/share/icons/<theme>/` is not used: Solibre's hierarchy has no
`/usr`, but the grouping of icons into named themes is kept.

## What isn't done yet

Choosing a theme in System Settings, machine and user themes taking effect,
apps declaring icons for their own document formats, whether icon themes join
the display's KDL theme, and cursors are later tasks.
