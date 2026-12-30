# 16. Library visibility is a manifest property, not a folder

Status: amended by 0038, 0040 and 0043

Some libraries are for any app, a promise of a stable ABI, and some only
for the bundles that use them today, such as FreeType for the display. Each
library's manifest says `library visibility="public"` or
`visibility="private"` with its `linkers`, and the gate refuses a link the
manifest doesn't allow. Every library stays in `libraries/`, in source and
installed, so making one public is a one-line reviewed change, with no
move and no path that changes for anything linking it.

## Considered options

- A `libraries-private/` folder in source and install: it needs a
  filesystem-hierarchy change, and going public moves the bundle and
  changes its installed path.
- Each private library inside the bundle that uses it: gui-check and the
  display already share the input libraries, so there is no one owner.

## Consequences

- Visibility is checked at build time only; nothing reads it at run time.
- A new link to a private library edits that library's manifest, so its
  review sees who else depends on it.
