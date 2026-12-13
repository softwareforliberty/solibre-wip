# 15. Source folders mirror the installed kinds

A bundle's source is at `src/<kind>/<bundle id>/`, the kind being the
folder of `/system/current/` it installs under, with its tests in its own
`tests/`; our own code compiled into several programs, which installs
nothing, is at `src/internal/<id>/`. One list, `config/kind-map.txt`,
pairs each folder's id with its kind, and the Makefile, the gate and the
mutation scope take every bundle's folder from it. The source tree then
says what each bundle is in the words the installed system uses, and the
gate holds the two to each other (source-layout R31).

## Considered options

- A flat `src/<bundle id>/`, as before: nothing in the tree said whether a
  bundle was an app, a service or a library, and tests lived apart in a
  second tree that had to mirror it.
- A `components/` level, as the machine and user scopes have: the edition
  scope has none, so the source would mirror no installed path.
- The kind in the bundle id (`-service`, `-app`): the kind belongs to the
  folder, and an id never changes when a bundle's kind does.

## Consequences

- Moving a bundle to another kind is a `git mv`, a kind map line and its
  edition table word, with every path in the specs following.
- `src/` holds nothing but kind folders and `internal/`, so the kind map
  lives in `config/`.
