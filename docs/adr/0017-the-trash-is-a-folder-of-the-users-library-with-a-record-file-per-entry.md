# 17. The Trash is a folder of the user's library, with a record file for each entry

Status: amended by 0047 (Files reaches the whole filesystem; the Trash stays one folder, filled by moves)

Files moves what the user throws away into `/users/{user}/library/trash/items/`
and writes beside it one KDL v2 file, `records/<entry name>.kdl`, holding the
entry's origin. The library is the user's own data that the user never
browses (it is a hidden entry of the home folder), the hierarchy standard
has no legacy folders such as `~/.local/share/Trash`, and a file per entry
means a damaged or missing record costs only that entry's Put Back, while
moving an entry and its record touches no shared file.

## Considered options

- The freedesktop.org Trash (`files/` and `info/<name>.trashinfo` under
  `~/.local/share/Trash`): its folder breaks the hierarchy standard, and its
  INI records would bring a second parser where the project has KDL.
- One index file of every record: a single bad write loses every origin,
  and each move rewrites the whole file.
- The origin in an extended attribute of the entry: it depends on the
  filesystem, and is lost by any copy that drops attributes.
- A Trash on each filesystem: Files shows only the home folder, which is on
  one.

## Consequences

- An entry is moved, never copied, so trashing one on another filesystem
  below the home folder fails with its error rather than copying it.
- A Trash entry's name is at most 251 bytes, so its record's name fits in
  255; a longer name is cut, and Put Back restores the origin's own name.
- A name is taken in the Trash when `items/` holds it or `records/` holds
  its record, so a record left behind is never overwritten.
- An entry whose path isn't valid UTF-8 gets no record, so it can't be put
  back; Empty Trash deletes the records of the entries it deletes only.
