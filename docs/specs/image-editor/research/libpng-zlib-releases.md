# What are the latest stable libpng and zlib releases, with their official download URLs, SHA-256 checksums, signing keys, CPE names and known CVEs?

Checked: 2026-12-14, against libpng 1.6.59 (libpng.org, SourceForge,
github.com/pnggroup/libpng) and zlib 1.4 (zlib.net, github.com/madler/zlib),
with NVD and the upstream GitHub security advisories as of that date.

## Answer

- **libpng 1.6.59** (released 2026-09-28; tag signed 2026-09-28):
  `https://download.sourceforge.net/libpng/libpng-1.6.59.tar.xz`,
  SHA-256 `d80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389`.
  **The release tarballs have no detached signature;** only the git tag
  `v1.6.59` is PGP-signed, by Cosmin Truta, key
  `1FED507E3236B4A6E53E922BB292C64843FF5BCF` (Ed25519), published at
  `https://github.com/ctruta.gpg`. CPE `cpe:2.3:a:libpng:libpng:1.6.59:*:*:*:*:*:*:*`.
  No known CVE affects upstream 1.6.59.
- **zlib 1.4** (released 2026-11-04):
  `https://zlib.net/zlib-1.4.tar.xz`, SHA-256
  `4f11c512053d7bab8d9e9b89bde3575add3e4c50a383b42ef6cb837035fc5a7c`,
  signature `https://zlib.net/zlib-1.4.tar.xz.asc`, signed by Mark Adler, key
  `5ED46A6721D365587791E2AA783FCD8E58BCAFBA` (DSA-1024, SHA-1 signature),
  published at `https://madler.net/madler/pgp.html`. CPE
  `cpe:2.3:a:zlib:zlib:1.4:*:*:*:*:*:*:*`. No known CVE affects 1.4.

## Findings

### libpng

- The libpng home page names 1.6.59 the current public release and gives
  SHA-256 `86a3e4b501f7f50e392c4e456ea158893e9a595b1c63eb88c7bb9f6cf8772dad`
  for `libpng-1.6.59.tar.gz` and
  `d80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389` for
  `libpng-1.6.59.tar.xz`, downloaded from
  `https://download.sourceforge.net/libpng/libpng-1.6.59.tar.{xz,gz}`. [1]
- Both hashes were recomputed from the SourceForge downloads on 2026-12-14
  and match. [2]
- The SourceForge folder `libpng16/1.6.59` holds README.md, LICENSE.md,
  AUTHORS.md, TRADEMARK.md, the .tar.xz, .tar.gz, lpng1659.7z and
  lpng1659.zip, and no .asc or .sig file;
  `libpng-1.6.59.tar.xz.asc` returns 404. The 1.6.58, 1.6.50, 1.6.43 and
  1.6.37 folders have no signatures either. The release README dates it
  September 28, 2026 and lists the same files. [2][3]
- No 1.6.x tag after v1.6.59 exists in pnggroup/libpng, and there are no
  v1.8 or v2 tags. There are v1.7.0betaNN tags, but they are not
  releases. The repository publishes no GitHub Releases. [4]
- Tag `v1.6.59` is an annotated tag (object a543b51f…) on commit
  `cd952f49f95bb27154ae77dbb103032d95f6e580`, tagged by Cosmin Truta
  2026-09-28. It carries a PGP signature that GitHub reports as verified.
  The signature's issuer fingerprint subpacket is
  `1FED507E3236B4A6E53E922BB292C64843FF5BCF` (EdDSA, SHA-512). [5]
- `https://github.com/ctruta.gpg` publishes two primary keys for
  Cosmin Truta <ctruta@gmail.com>: `F57A55036A4D45837074FD92C9E384533403C2F8`
  and `1FED507E3236B4A6E53E922BB292C64843FF5BCF`. The second is the tag
  signer. keys.openpgp.org has no key for that fingerprint. libpng.org
  publishes no signing key. [6]
- The upstream advisories list CVE-2026-46675 (medium, use-after-free in
  `png_read_end` after incomplete zTXt/iTXt/iCCP decompression), which
  affects 1.6.0 to 1.6.58 and is fixed in 1.6.59. Earlier 2026 CVEs
  (CVE-2026-34757, -33636, -33416, -25646, -22801, -22695) all have
  ranges ending at or before 1.6.56. CVE-2026-40930 affects only the
  third-party libpng-apng patch and 1.8.0 trunk; the advisory states that
  "Upstream libpng 1.6.x (without the apng patch) is not affected". [7]
- CVE-2026-46675 has no record yet in NVD or in the CVE.org API
  (`CVE_RECORD_DNE`). It is published only as GHSA-qvg3-h654-xq3j. [8]
- The NVD CPE dictionary uses vendor/product `libpng:libpng`. Its newest
  entry is 1.6.58, so it has no 1.6.59 entry. An NVD query with
  `virtualMatchString=cpe:2.3:a:libpng:libpng:1.6.59:*:…` returns 27 old
  CVEs (2004–2021). Every criterion inspected names an older exact version
  or a range ending at or before 1.6.8, for example CVE-2018-13785 (1.6.34)
  and CVE-2021-4214 (1.6.0). These are artefacts of NVD's matching, not
  findings against 1.6.59. A keyword search of NVD for CVEs published
  2026-09-01 to 2026-12-14 finds no libpng CVE, only CVEs in its users. [8]

### zlib

- zlib.net names zlib 1.4, dated November 4, 2026, as the current release
  (page last updated Nov 9, 2026). It gives SHA-256
  `02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584` for
  `https://zlib.net/zlib-1.4.tar.gz`,
  `4f11c512053d7bab8d9e9b89bde3575add3e4c50a383b42ef6cb837035fc5a7c` for
  `https://zlib.net/zlib-1.4.tar.xz`, and
  `38bc7ed1c8ac3c870a159623deacf74a46c393ae1ad23f1dca1ed8e272deb058` for
  `zlib14.zip`. Each has a "GPG signature" link at `<file>.asc`. [9]
- Both tarball hashes were recomputed from zlib.net on 2026-12-14 and
  match. [2]
- The GitHub release `v1.4` (madler/zlib, published 2026-11-05, not a
  prerelease) carries the same three archives with the same SHA-256
  digests, plus `.asc` files, at
  `https://github.com/madler/zlib/releases/download/v1.4/zlib-1.4.tar.xz`. [10]
- `zlib-1.4.tar.xz.asc` is a DSA (algorithm 17) signature with a SHA-1
  hash (algorithm 2), made 2026-11-05. Its issuer fingerprint is
  `5ED46A6721D365587791E2AA783FCD8E58BCAFBA` (key ID 783FCD8E58BCAFBA). [9]
- zlib.net links "PGP key" to `https://madler.net/madler/pgp.html`. That
  page's key block is one primary DSA key, <!-- gitleaks:allow (a public key fingerprint) -->
  `5ED46A6721D365587791E2AA783FCD8E58BCAFBA`, created 2001-09-05, for
  Mark Adler <madler@alumni.caltech.edu>, with an ElGamal subkey. This is
  the key that signed the release. [9][11]
- The 1.4 release notes list security fixes for flaws in 1.3.2 and
  earlier: CVE-2026-85091 (gzwrite overflow), CVE-2026-4738 (infback9,
  contrib only), and several CVE-less issues. NVD describes
  CVE-2026-85091 as "zlib 1.2.11 through 1.3.2", so it does not cover
  1.4. [9][10][8]
- madler/zlib has no GitHub security advisories. An NVD keyword search for
  CVEs published 2026-09-01 to 2026-12-14 finds no zlib CVE published after
  1.4's release; the others name programs that use zlib. [8]
- The NVD CPE dictionary uses `zlib:zlib`; its newest entries are 1.3.1 and
  1.3.1.2, so it has no 1.4 entry. `gnu:zlib` is an old alias (up to
  1.2.11). A `virtualMatchString` query on `zlib:zlib:1.4` returns four
  CVEs from 2003–2005. Their criteria name 1.1.4 and 1.2.0–1.2.2, so these
  too are artefacts of NVD's matching. [8]

### How the project pins these

- A `get.sh` pins VERSION, SHA256, URL and CPE. It may pin a signature URL
  and FINGERPRINT, with the key in `signing-key.asc` next to it.
  `fetch-release.sh` treats the signature as optional ("check upstream's
  signature where there is one"). harfbuzz, sheenbidi, libunibreak,
  libinput and xkbcommon are pinned without one, as libpng would have to
  be. Grype in `scripts/scan-dev-image` matches the SBOM's CPEs against
  NVD. [12]

## Sources

1. libpng home page, http://www.libpng.org/pub/png/libpng.html, read 2026-12-14.
2. Release archives fetched from download.sourceforge.net/libpng and zlib.net and hashed with `shasum -a 256`, 2026-12-14.
3. SourceForge file listings (RSS) for libpng16/1.6.59, 1.6.58, 1.6.50, 1.6.43, 1.6.37, and the release README, https://sourceforge.net/projects/libpng/files/libpng16/1.6.59/README.md, read 2026-12-14.
4. GitHub API, pnggroup/libpng refs `tags/v1.6.5*`, `v1.6.6*`, `v1.8*`, `v2*`, tag list and releases, read 2026-12-14.
5. GitHub API, pnggroup/libpng git tag object a543b51f2de2904f3436830394b1013782f7f9e6 (v1.6.59), read 2026-12-14.
6. https://github.com/ctruta.gpg (fingerprints computed from the key packets) and keys.openpgp.org lookup, read 2026-12-14.
7. GitHub security advisories, https://github.com/pnggroup/libpng/security/advisories (GHSA-qvg3-h654-xq3j, GHSA-c4v6-gxrq-6g2x and others), read 2026-12-14.
8. NVD CVE API 2.0 (cveId, virtualMatchString, keywordSearch) and CPE API 2.0 (`libpng:libpng`, `zlib:zlib`, `gnu:zlib`), https://services.nvd.nist.gov/rest/json/, and https://cveawg.mitre.org/api/cve/CVE-2026-46675, read 2026-12-14.
9. zlib home page, https://zlib.net/, and https://zlib.net/zlib-1.4.tar.xz.asc, read 2026-12-14.
10. GitHub release v1.4, https://github.com/madler/zlib/releases/tag/v1.4 (via API), read 2026-12-14.
11. Mark Adler's PGP key, https://madler.net/madler/pgp.html (fingerprint computed from the key packet), read 2026-12-14.
12. Project: vendor/libraries/*/get.sh, scripts/fetch-release.sh, scripts/scan-dev-image, tools/sbom/bom.py, read 2026-12-14.

## Not settled

- libpng's tarballs are unsigned. The only signature is on the git tag, and
  the key is published only through the signer's GitHub account, not on
  libpng.org. Fetching the GitHub tag archive instead of the SourceForge
  tarball, or pinning the tarball by SHA-256 alone (as for harfbuzz), is a
  choice for the spec, not a fact.
- The zlib signature uses DSA-1024 with SHA-1. GnuPG verifies it, but some
  stricter verifiers (for example, Sequoia's default policy) reject SHA-1
  signatures. Whether the project's verifier accepts it was not tested.
- NVD has no dictionary CPE for libpng 1.6.59 or zlib 1.4. The CPE names
  above follow the existing `libpng:libpng` and `zlib:zlib` entries.
  NVD's virtual matching on those versions returns old CVEs that do not
  apply, and how Grype treats them was not tested.
