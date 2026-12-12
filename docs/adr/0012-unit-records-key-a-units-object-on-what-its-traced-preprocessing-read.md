# 12. Unit records key a unit's object on what its traced preprocessing read

Extends 0006.

The store finds a unit's object only after preprocessing the unit, which cost
the audit's mutation check about 1,100 s an audit spent on unchanged
programs. The `units` kind of store entry, the unit records, maps what a
unit's preprocessing read to the object it gave, so an unchanged unit is
found without preprocessing it. A record holds the paths inside the checkout
that one `-E` run of the unit opened, stat'd or listed, as the inputs recorder
traced them with `ptrace`, failed lookups included, and the digest of what
those paths held. It is keyed on the compile command, the working folder,
the checkout's root, the environment variables the preprocessor reads, and
the image's id, which stands for everything outside the checkout, such as
the compiler and the system headers. The store traces through the
recorder's one library entry point, `tools.inputtrace.library`. A unit is found
when every path it lists holds what it held then. Otherwise the next record
is looked up under a key made from the earlier key and the new digest, so
each record is written once and never changed. A second, small record maps
a unit record and a program's key text to the object key.

## Considered options

- **The compiler's header lists (`-MD`):** they name the headers a compile
  read, but not the paths it looked for and didn't find, so a header added
  earlier on the include path, or one a `__has_include` now finds, would go
  unnoticed (mutation-build-reuse R4).
- **Make's timestamps in a work folder kept between audits:** times can't
  show a file whose content changed while its time went back, and a work
  folder belongs to one checkout (mutation-build-reuse R3 and Q3).
- **Keeping the preprocessed text** so an object key needs no `-E` run:
  several megabytes a unit, for every unit of every program.

## Consequences

- Making a unit record traces the unit's preprocessing, which is several
  times slower than an untraced `-E` run. That happens only when no record
  matches, once for each state of the unit's inputs.
- A change to the image makes every unit record miss, as the image's id is
  in every root key.
- Unit records are entries like objects, so the size trim removes them,
  least recently used first. A record removed from the middle of a chain is
  traced and written again the next time it is needed.
