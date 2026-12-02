# Which scanner can match an SBOM of source-built C/C++ libraries, and how should components be identified?

Checked: 2026-12-02, against Grype v0.122.1 (released 2026-11-18, vendoring
Syft v1.57.2), Trivy v0.77.0 (2026-12-01), OSV-Scanner v2.7.1 (2026-11-09),
cve-bin-tool v3.4 (2024-09-17, latest release; the repo is now
ossf/cve-bin-tool), the OSV schema 1.9.3, the kernel's
Documentation/process/cve.rst (master), and the NVD CPE and CVE APIs
queried on that date.

## Question

Which scanner can match a CycloneDX or SPDX SBOM of C/C++ libraries built
from upstream tarballs against known vulnerabilities, and how must each
component be identified (CPE 2.3 or purl) so it matches? How do the tools
handle the Linux kernel's many CVEs?

## Answer

**Use Grype on a CycloneDX JSON SBOM, and give every component a CPE 2.3
in the component's `cpe` field.** The purl can be `pkg:generic/...`, which
is only informational. Packages without an ecosystem fall to Grype's
"stock" matcher, and that matcher matches by CPE against NVD data by
default. The CPE's vendor and product must equal NVD's, and the version
comes from the CPE (or the component version if the CPE has `*`). Leave
`target_sw` as `*`. Trivy skips `pkg:generic` components and never uses
CPEs. OSV-Scanner reads only SBOMs whose purls map to an OSV ecosystem.
cve-bin-tool reads CPEs from an SBOM, but its last release is from 2024.

Six of the eleven libraries have an NVD CPE, and so do bash, toybox and
the kernel. libunibreak, SheenBidi, mtdev, libevdev and xkeyboard-config
have none, and LLVM libc++ has only the coarse `llvm:llvm`. No
NVD-matching scanner can cover the libraries without a CPE.

For the kernel, a scanner that matches by version reports every NVD CVE
in range: 19,952 CVEs carry `cpe:2.3:o:linux:linux_kernel`. None of the
four tools filters by kernel config. The kernel CNA's records list
`programFiles`, and OE-Core has a script that drops CVEs whose files
weren't compiled. How to treat kernel CVEs is a decision for the user
(see Not settled).

## Findings

### Grype (v0.122.1)

- Grype scans SBOMs (`grype sbom:./sbom.json`, or piped in). [1]
- The `match` config has a `using-cpes` flag per matcher. By default it
  is `true` for `stock` and `jvm`, and `false` for java, dotnet, golang,
  javascript, python, ruby, rust, hex, dpkg and rpm. [2]
- The stock matcher declares no package types, so it handles packages no
  other matcher claims. It calls `MatchPackageByEcosystemAndCPEs(...,
  UseCPEs)`. [3]
- CPE matching takes the version from the CPE. If that is `*`, `-` or
  unknown, it uses the package version, and it skips packages whose
  version is unknown. [4]
- Lookups compare the CPE's vendor and product attributes. [5]
- For binary, unknown or empty package types, the target-software filter
  requires the package's and the NVD record's `target_sw` to intersect,
  or either one to be `*`. So set `target_sw` to `*`. [6]
- When decoding CycloneDX, Syft reads the component's `cpe` field and any
  extra `syft:cpe23` properties as declared CPEs. If a component has no
  type, its type is derived from the purl. [7]
- If an imported SBOM has no CPEs, Grype only generates them with
  `--add-cpes-if-none` (config `add-cpes-if-none`). [8]
- Grype's database is built by Vunnel, whose sources include NVD (the
  CVE API 2.0). [9]
- Kernel: none of the `match` config options filters by kernel config
  [2]. Grype matches a kernel component by its CPE version, like any
  other.

### Trivy (`trivy sbom`, v0.77.0)

- The SBOM decoder skips components without a purl ("Skipping a
  component without PURL"). It also skips components whose purl class is
  unknown ("Skipping a component with an unsupported type"). [10]
- `Class()` returns unknown for every purl type except
  apk/deb/rpm/bottlerocket, unless `LangType()` maps it. The map has no
  case for `generic`, so it falls to `TypeUnknown`. [11]
- The decoder never reads CPEs: a search of `decode.go` finds no
  occurrence of "cpe". [10]
- C/C++ coverage is Conan lockfiles only. The advisory source for C/C++
  is the GitLab Advisories Community, with a one-month delay. [12][13]
- Trivy uses NVD only for severity scores. It is not one of the
  advisory sources it matches against. [13]
- Verdict: Trivy matches nothing for `pkg:generic` components.

### OSV-Scanner (v2.7.1)

- It accepts SPDX and CycloneDX SBOMs that use purls. [14] OSV's defined
  ecosystems include `ConanCenter`, `vcpkg` and `Linux` ("The only
  supported `name` is `Kernel`"). There is no ecosystem for generic
  purls. `GIT` is a range type, or "pseudo-ecosystem", whose versions are
  commit hashes. [15]
- C/C++ support is documented without an experimental flag. Only
  `x`-prefixed flags are called experimental. [16][17]
- It is based on commit-level data, and the docs warn that vulnerabilities
  without commit data "could be excluded from OSV-Scanner results". [16]
- Vendored C/C++ code is identified by calling OSV's `determineversion`
  API, which estimates the version and commit from file hashes. [16]
- The extractor only looks at directories whose parent is named
  `3rdparty`, `dep`, `deps`, `thirdparty`, `third_party`, `libs`,
  `external`, `externals`, `vendor` or `vendored`. It needs a match
  score above 0.15, and reads at most 10,000 files. [18]
- So it could run over the extracted source trees if they sat under, for
  example, `third_party/<lib>/`. Each tree's file hashes are sent to
  api.osv.dev. [16][18]
- `scan source` scans git submodules and vendored directories
  automatically. Root git repositories are skipped unless you pass
  `--include-git-root`. [14]

### cve-bin-tool (v3.4)

- The latest tagged release is v3.4 (PyPI upload 2024-09-17; the only
  later tag is v3.4.1rc0). The GitHub repo redirects to ossf/cve-bin-tool,
  which is still active. [19]
- It takes SPDX, CycloneDX and SWID SBOMs. Its data comes from NVD
  (through its own mirror since 3.3), with Red Hat, OSV, the GitLab
  Advisory Database and Curl as extra sources. [20]
- The SBOM parser identifies components in this order: CPE 2.3, CPE 2.2,
  purl, then name and version. With only a name, it looks up candidate
  vendors in its NVD database, and may report a vendor of "UNKNOWN". [21]
- Its 366 binary checkers include `bash`, `harfbuzz`, `libinput` and
  `linux_kernel`. They have none for freetype, musl, toybox, libevdev,
  mtdev, libxkbcommon, libunibreak, SheenBidi or LLVM. These checkers
  matter only for binary scans; SBOM input relies on the CPE. [22]

### The Linux kernel

- The kernel CNA "is overly cautious and assign[s] CVE numbers to any
  bugfix that they identify". It says that "the applicability of any
  specific CVE is up to the user of Linux to determine", and that "large
  numbers of assigned CVEs are not relevant for their systems". It
  advises taking all stable changes rather than cherry-picking. [23]
- A kernel CNA record (CVE-2024-26581) gives `programFiles`
  (`net/netfilter/nft_set_rbtree.c`) and affected ranges of two kinds:
  `git` commit ranges and `semver` ranges. [24]
- NVD records the same CVE as `cpe:2.3:o:linux:linux_kernel` with
  `versionStartIncluding`/`versionEndExcluding` ranges, and keeps no file
  data. [25] NVD lists 19,952 CVEs against that CPE. [26]
- OE-Core's `scripts/contrib/improve_kernel_cve_report.py` uses the
  kernel vulns repo (or cvelistV5) and "the list of compiled files from
  the kernel spdx to ignore CVEs that are not affected since the files are
  not compiled". It is a Yocto script, not a general scanner. [27]

### NVD CPE vendor:product per component

Each entry was found by an NVD CPE API `keywordSearch`. The CVE count is
from a CVE API `virtualMatchString` query. [26]

| Component | NVD CPE (part:vendor:product) | CVEs in NVD |
|---|---|---|
| Linux kernel | `o:linux:linux_kernel` | 19,952 |
| GNU bash | `a:gnu:bash` | 18 |
| toybox | `a:toybox_project:toybox` | 1 |
| musl | `a:musl-libc:musl` (others found: `a:etalabs:musl` and `a:musl-libc:musl_libc`, one entry each) | 6 |
| LLVM libc++ | none for libc++. The nearest is `a:llvm:llvm`, with 8 CVEs; searches for "libc++" and "libcxx" returned nothing. | n/a |
| FreeType | `a:freetype:freetype` (`a:freetype:freetype2` exists but has 0 CVEs) | 95 |
| HarfBuzz | `a:harfbuzz_project:harfbuzz` | 8 |
| libunibreak | none found ("libunibreak" and "unibreak") | n/a |
| SheenBidi | none found | n/a |
| mtdev | none found | n/a |
| libevdev | none found ("libevdev" and "evdev") | n/a |
| libinput | `a:freedesktop:libinput` | 4 |
| xkeyboard-config | none found ("xkeyboard-config" and "xkeyboard") | n/a |
| libxkbcommon | `a:xkbcommon:libxkbcommon` | 8 |

An example of the CPE form Grype needs:
`cpe:2.3:a:freetype:freetype:2.15.0:*:*:*:*:*:*:*`. The kernel's CPE
uses part `o`. Fonts were not looked up.

## Sources

1. Grype README, https://raw.githubusercontent.com/anchore/grype/v0.122.1/README.md, read 2026-12-02.
2. Grype match config, https://raw.githubusercontent.com/anchore/grype/v0.122.1/cmd/grype/cli/options/match.go, read 2026-12-02.
3. Grype stock matcher, https://raw.githubusercontent.com/anchore/grype/v0.122.1/grype/matcher/stock/matcher.go, read 2026-12-02.
4. Grype CPE matching, https://raw.githubusercontent.com/anchore/grype/v0.122.1/grype/matcher/internal/cpe.go, read 2026-12-02.
5. Grype CPE search criteria, https://raw.githubusercontent.com/anchore/grype/v0.122.1/grype/search/cpe.go, read 2026-12-02.
6. Grype target-software filter, https://raw.githubusercontent.com/anchore/grype/v0.122.1/grype/matcher/internal/only_vulnerable_targets.go, read 2026-12-02.
7. Syft v1.57.2 CycloneDX helpers (Grype's go.mod pins this version), https://raw.githubusercontent.com/anchore/syft/v1.57.2/syft/format/internal/cyclonedxutil/helpers/cpe.go and .../component.go, read 2026-12-02.
8. Grype options, https://raw.githubusercontent.com/anchore/grype/v0.122.1/cmd/grype/cli/options/grype.go, read 2026-12-02.
9. Vunnel README (data sources), https://raw.githubusercontent.com/anchore/vunnel/main/README.md, read 2026-12-02.
10. Trivy SBOM decoder, https://raw.githubusercontent.com/aquasecurity/trivy/v0.77.0/pkg/sbom/io/decode.go, read 2026-12-02.
11. Trivy purl mapping, https://raw.githubusercontent.com/aquasecurity/trivy/v0.77.0/pkg/purl/purl.go, read 2026-12-02.
12. Trivy C/C++ coverage, https://raw.githubusercontent.com/aquasecurity/trivy/v0.77.0/docs/guide/coverage/language/c.md, read 2026-12-02.
13. Trivy vulnerability scanner docs, https://raw.githubusercontent.com/aquasecurity/trivy/v0.77.0/docs/guide/scanner/vulnerability.md, read 2026-12-02.
14. OSV-Scanner scan-source docs, https://raw.githubusercontent.com/google/osv-scanner/v2.7.1/docs/scan-source.md, read 2026-12-02.
15. OSV schema 1.9.3, https://ossf.github.io/osv-schema/, read 2026-12-02.
16. OSV-Scanner supported languages (C/C++ scanning), https://raw.githubusercontent.com/google/osv-scanner/v2.7.1/docs/supported_languages_and_lockfiles.md, read 2026-12-02.
17. OSV-Scanner experimental features, https://raw.githubusercontent.com/google/osv-scanner/v2.7.1/docs/experimental.md, read 2026-12-02.
18. OSV-Scanner vendored extractor, https://raw.githubusercontent.com/google/osv-scanner/v2.7.1/internal/scalibrextract/filesystem/vendored/vendored.go, read 2026-12-02.
19. cve-bin-tool release data: https://pypi.org/pypi/cve-bin-tool/json and https://api.github.com/repositories/165313961 (ossf/cve-bin-tool) with its tags, read 2026-12-02.
20. cve-bin-tool README, https://github.com/intel/cve-bin-tool (redirects to ossf/cve-bin-tool), read 2026-12-02.
21. cve-bin-tool SBOM parser, https://raw.githubusercontent.com/ossf/cve-bin-tool/v3.4/cve_bin_tool/sbom_manager/parse.py, read 2026-12-02.
22. cve-bin-tool checkers directory at v3.4, https://api.github.com/repos/ossf/cve-bin-tool/contents/cve_bin_tool/checkers?ref=v3.4, read 2026-12-02.
23. Linux kernel CVE process, https://raw.githubusercontent.com/torvalds/linux/master/Documentation/process/cve.rst (rendered at https://docs.kernel.org/process/cve.html), read 2026-12-02.
24. CVE record CVE-2024-26581 (kernel CNA), https://cveawg.mitre.org/api/cve/CVE-2024-26581, read 2026-12-02.
25. NVD record CVE-2024-26581, https://services.nvd.nist.gov/rest/json/cves/2.0?cveId=CVE-2024-26581, read 2026-12-02.
26. NVD CPE API (https://services.nvd.nist.gov/rest/json/cpes/2.0?keywordSearch=...) and CVE API (https://services.nvd.nist.gov/rest/json/cves/2.0?virtualMatchString=...), queried 2026-12-02.
27. OE-Core improve_kernel_cve_report.py, https://raw.githubusercontent.com/openembedded/openembedded-core/master/scripts/contrib/improve_kernel_cve_report.py, read 2026-12-02.

## Not settled

- **Kernel handling is a decision for the user:** accept every in-range
  CVE, filter on `programFiles` against the files the build compiles (as
  OE-Core does), or leave the kernel out of the weekly scan. No tool
  reviewed does this filtering for a non-Yocto build.
- **Version comparison:** the version format Grype uses for
  unknown-type packages (and so how it compares, say, "1.13.2" against
  NVD ranges) wasn't traced past `pkg.VersionFormat`.
- **Real end-to-end matching:** no scanner was run. The findings come from
  source and documentation only.
- **The kernel vulns repo README** (git.kernel.org) was blocked by a bot
  check and wasn't read.
- **NVD on the kernel CNA:** no NVD statement specific to the kernel CNA
  was found.
- **Other databases:** whether OSV.dev's `GIT`-range data, or the
  ConanCenter and vcpkg advisories, cover libraries with no NVD CPE
  (libunibreak, SheenBidi, mtdev, libevdev) wasn't checked.
- **Fonts** were not looked up in NVD.
