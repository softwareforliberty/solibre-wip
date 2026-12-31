# 47. Files reaches the whole filesystem; the Trash stays one folder, filled by moves

Amends 0017.

Files is the system's file manager, so its windows show any folder the
`app` identity can read, from `/` down, where they stopped at the home
folder (files-whole-filesystem R1). The Trash doesn't follow: it stays the
one folder of the home folder's library that 0017 describes, and an entry
reaches it only by a move, never a copy. Moving an entry into the Trash
from anywhere a rename into `items/` works, the home folder's filesystem,
and failing with the move's error elsewhere, such as `EXDEV` from another
filesystem, keeps one Trash to look in, one Empty Trash, and no copy that
could fail halfway or fill the home folder (R15, R16). A record's origin may
now be any absolute path outside the Trash folder.

The Save and Open windows keep home reach, until the file portal decides
what apps reach (0030).

## Considered options

- **A Trash on each filesystem,** as freedesktop.org's `.Trash-<uid>` at
  each mount's top: one Trash per mount to list, empty and put back from,
  and on this system most of what lies outside the home folder is
  read-only (`/system/current`) or virtual (`/virtual`), so no such Trash
  could be made there.
- **Copying into the Trash, then removing the original, when a move
  fails:** a large tree copied for each Move to Trash, partial copies to
  clean up after a failure, and the home folder's filesystem filling with
  data from another.
- **Deleting at once where the Trash can't take an entry:** Files has no
  operation that deletes without the Trash, and adding one is a separate
  decision.
