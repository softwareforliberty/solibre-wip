# Docs

The index of the docs. Each bundle keeps its usage docs in its own
`src/<bundle-id>/docs/` folder, as a README and the four kinds (a tutorial,
how-to guides, a reference and an explanation); the specs and the architecture,
which span bundles, stay here.

## Component docs

- [The config library](../src/org.solibre.config/docs/README.md), for app and
  component authors: [tutorial](../src/org.solibre.config/docs/tutorial.md),
  [how-to guides](../src/org.solibre.config/docs/how-to.md),
  [reference](../src/org.solibre.config/docs/reference.md) and
  [explanation](../src/org.solibre.config/docs/explanation.md).

## Architecture

- [The GUI](architecture/gui.md).

## Specs

Each task's spec, and the design that follows it, are in `specs/<task>/`:

- [blockdev-failed-path](specs/blockdev-failed-path/)
- [config-server](specs/config-server/)
- [console-shell](specs/console-shell/)
- [display-core](specs/display-core/)
- [filesystem-hierarchy](specs/filesystem-hierarchy/)
- [gui-toolchain](specs/gui-toolchain/)
- [parallel-checkouts](specs/parallel-checkouts/)
- [process-identities](specs/process-identities/)
- [test-scaffolding](specs/test-scaffolding/)
