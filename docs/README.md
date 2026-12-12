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
- [The toolkit](../src/org.solibre.toolkit/docs/README.md), for app authors:
  [tutorial](../src/org.solibre.toolkit/docs/tutorial.md),
  [how-to guides](../src/org.solibre.toolkit/docs/how-to.md),
  [reference](../src/org.solibre.toolkit/docs/reference.md) and
  [explanation](../src/org.solibre.toolkit/docs/explanation.md).
- [The demo](../src/org.solibre.demo/docs/README.md), for anyone running it:
  [tutorial](../src/org.solibre.demo/docs/tutorial.md),
  [how-to guides](../src/org.solibre.demo/docs/how-to.md),
  [reference](../src/org.solibre.demo/docs/reference.md) and
  [explanation](../src/org.solibre.demo/docs/explanation.md).
- [The display](../src/org.solibre.display/docs/README.md), for theme and
  toolkit authors:
  [tutorial](../src/org.solibre.display/docs/tutorial.md),
  [how-to guides](../src/org.solibre.display/docs/how-to.md),
  [reference](../src/org.solibre.display/docs/reference.md) and
  [explanation](../src/org.solibre.display/docs/explanation.md).
- [The desktop](../src/org.solibre.desktop/docs/README.md), for users and app
  authors:
  [tutorial](../src/org.solibre.desktop/docs/tutorial.md),
  [how-to guides](../src/org.solibre.desktop/docs/how-to.md),
  [reference](../src/org.solibre.desktop/docs/reference.md) and
  [explanation](../src/org.solibre.desktop/docs/explanation.md).
- [Files](../src/org.solibre.files/docs/README.md), for its users:
  [tutorial](../src/org.solibre.files/docs/tutorial.md),
  [how-to guides](../src/org.solibre.files/docs/how-to.md),
  [reference](../src/org.solibre.files/docs/reference.md) and
  [explanation](../src/org.solibre.files/docs/explanation.md).
- [Text Editor](../src/org.solibre.text-editor/docs/README.md), for its users:
  [tutorial](../src/org.solibre.text-editor/docs/tutorial.md),
  [how-to guides](../src/org.solibre.text-editor/docs/how-to.md),
  [reference](../src/org.solibre.text-editor/docs/reference.md) and
  [explanation](../src/org.solibre.text-editor/docs/explanation.md).
- [System Settings](../src/org.solibre.system-settings/docs/README.md), for its users:
  [tutorial](../src/org.solibre.system-settings/docs/tutorial.md),
  [how-to guides](../src/org.solibre.system-settings/docs/how-to.md),
  [reference](../src/org.solibre.system-settings/docs/reference.md) and
  [explanation](../src/org.solibre.system-settings/docs/explanation.md).

## Architecture

- [The GUI](architecture/gui.md).

## Decisions

Why the system is built as it is, one record for each decision, in `adr/`:

- [0001 App connections are made by the core](adr/0001-app-connections-made-by-the-core.md)
- [0002 Icons are build-time PAM rasters](adr/0002-icons-are-build-time-pam-rasters.md)
- [0003 Names are our own and plain](adr/0003-names-are-our-own-and-plain.md)
- [0004 Built things are shared by key, never copied per checkout](adr/0004-built-things-are-shared-by-key.md) (superseded by 0006)
- [0005 A gate copy overlays its checkout's work volume](adr/0005-a-gate-copy-overlays-its-checkouts-work-volume.md) (superseded by 0008)
- [0006 Everything shared lives in one volume](adr/0006-everything-shared-lives-in-one-volume.md)
- [0007 Steps share one container per checkout, sandboxed per step](adr/0007-steps-share-one-container-sandboxed-per-step.md)
- [0008 Build trees are overlays mounted in the checkout's container](adr/0008-build-trees-are-overlays-mounted-in-the-checkouts-container.md)
- [0009 Seed trees and amd64 root filesystems live in the store, not as entries](adr/0009-seed-trees-and-amd64-root-filesystems-live-in-the-store.md)
- [0010 Fuzz corpora live in the store, replaced whole on each merge](adr/0010-fuzz-corpora-live-in-the-store-replaced-whole.md)
- [0011 A text area's text is a persistent tree of chunks, not a string](adr/0011-text-area-text-is-a-persistent-chunk-tree.md)
- [0012 Unit records key a unit's object on what its traced preprocessing read](adr/0012-unit-records-key-a-units-object-on-what-its-traced-preprocessing-read.md)
- [0013 clang-tidy's clean results key on the store's unit records](adr/0013-clean-results-key-on-unit-records.md)
- [0012 An app's rights are claimed in its manifest and honoured only for built-in bundles](adr/0012-app-rights-are-claimed-in-the-manifest-and-honoured-for-built-in-bundles.md)

## Specs

Each task's spec, and the design that follows it, are in `specs/<task>/`:

- [audit-fixes](specs/audit-fixes/)
- [blockdev-failed-path](specs/blockdev-failed-path/)
- [config-server](specs/config-server/)
- [console-shell](specs/console-shell/)
- [desktop](specs/desktop/)
- [dev-image-scan](specs/dev-image-scan/)
- [display-core](specs/display-core/)
- [fewer-audit-containers](specs/fewer-audit-containers/) (overtaken by two-instances)
- [filesystem-hierarchy](specs/filesystem-hierarchy/)
- [fuzz-explore](specs/fuzz-explore/)
- [fuzz-memory](specs/fuzz-memory/)
- [gate-speed](specs/gate-speed/)
- [gate-speed-2](specs/gate-speed-2/)
- [gate-speed-3](specs/gate-speed-3/)
- [gui-toolchain](specs/gui-toolchain/)
- [lint-test-caches](specs/lint-test-caches/)
- [mutation-build-reuse](specs/mutation-build-reuse/)
- [mutation-scope](specs/mutation-scope/)
- [mutation-scope-narrow](specs/mutation-scope-narrow/)
- [parallel-checkouts](specs/parallel-checkouts/)
- [process-identities](specs/process-identities/)
- [scene-workers](specs/scene-workers/)
- [seat-helper-split](specs/seat-helper-split/)
- [shared-store](specs/shared-store/)
- [shared-tidy-cache](specs/shared-tidy-cache/)
- [smoke-speed](specs/smoke-speed/)
- [smoke-until](specs/smoke-until/)
- [step-log](specs/step-log/)
- [system-settings](specs/system-settings/)
- [test-scaffolding](specs/test-scaffolding/)
- [text-editor](specs/text-editor/)
- [toolkit-demo](specs/toolkit-demo/)
- [two-instances](specs/two-instances/)
- [vendor-sbom](specs/vendor-sbom/)
