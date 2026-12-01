# 3. Names are our own and plain: namespaces, not prefixes

Every name Solibre gives its code, components and screens is its own, in
plain words. C++ code lives in `solibre::<component>`, such as
`solibre::toolkit::Button`, and inside the project is written relative to
it, as `toolkit::Button`. Types are plain nouns with no prefix, because
the namespace already says whose they are. No name copies another
project's naming scheme or names another vendor's product.

## Rules

- C++: one namespace per component under `solibre`, all lowercase
  (`solibre::display`, `solibre::files`). Types are `PascalCase` nouns
  with no prefix. Code inside `solibre` writes `toolkit::Button`, not
  `solibre::toolkit::Button`, and uses no `using namespace`. Code outside
  may alias it, as `namespace tk = solibre::toolkit;`.
- C: functions start with their module's name (`owners_ensure_folder`).
- Components are reverse-DNS on our own domain: `org.solibre.<name>`.
  Vendored sources keep their owner's name (`org.freetype`), which says
  where they came from.
- Protocol messages and fields are lowercase, hyphenated words
  (`set-surface`, `quit-app`).
- What users see uses common, descriptive words that many systems share:
  Files, menu bar, dock, Settings…, Quit, Force Quit. Never another
  vendor's product or feature name.

## Considered options

- A short type prefix (`SLButton`): only languages without namespaces
  need one, and C++ namespaces do the job.
- Writing the full `solibre::` everywhere: longer, and it adds nothing
  inside the project.

## Consequences

- A new component picks its namespace and `org.solibre.` name at the
  start, in its spec.
- The project docs reviewer checks every change against this record, so
  a borrowed prefix or product name is reported in review.
