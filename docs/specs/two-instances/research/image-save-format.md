# What does `docker image save` write on Docker 29.9.3 (Docker Desktop, containerd image store), and how can a Python 3.12 standard-library tool stream it from stdin and unpack a linux/amd64 root filesystem, applying whiteouts?

Checked: 2026-12-04, against Docker Engine 29.9.3 (client and server, containerd snapshotter `io.containerd.snapshotter.v1`, overlayfs, on an arm64 host), moby `docker-v29.9.3`, containerd v2.4.2 (moby's go.mod pin), OCI image-spec v1.1.1, and CPython v3.12.3 `Lib/tarfile.py` (the project pins `python3=3.12.3-0ubuntu2.1` in `Dockerfile`).

## Answer

`docker image save` writes an OCI image layout as an uncompressed tar: `blobs/`, `blobs/sha256/<hex>` (every manifest, config and layer, written exactly as stored, no recompression), then `index.json`, then a Docker-compatible `manifest.json` (`[{Config, RepoTags, Layers}]` with layer paths in apply order), then `oci-layout`. Entries are sorted by name, so all blobs come before `index.json` and `manifest.json`. A tool reading stdin must therefore save every blob to temporary files first, then read `manifest.json` (or index -> manifest) and apply the layers in order. Layers arrive in whatever compression the image has: gzip in every image on this machine, but the OCI media types also allow zstd and uncompressed. Python 3.12's tarfile reads gzip and uncompressed tars but not zstd. Whiteouts are the OCI ones: `.wh.<name>` (delete `<name>` from lower layers) and `<dir>/.wh..wh..opq` (hide all lower-layer children of `<dir>`). They are applied only to lower layers, and the opaque marker can come after its siblings in the same layer. `docker image save --platform linux/amd64` exists, and on this arm64 host you need it. With it, `index.json` points straight at the amd64 manifest and `manifest.json` describes amd64. It fails if the amd64 content is not in the local store.

## Findings

### The archive

- The Docker Engine on this machine is 29.9.3 and uses the containerd snapshotter. The host is arm64. [1]
- The archive contains `blobs/`, `blobs/sha256/`, `blobs/sha256/<hex>` (mode 0444, uid/gid 0, mtime 0), then `index.json`, `manifest.json` and `oci-layout` (`{"imageLayoutVersion":"1.0.0"}`), in that order. [1][3]
- `writeTar` sorts all records by `Header.Name` before writing. This is why every blob comes before `index.json` and `manifest.json`, so a single pass over stdin cannot know which blob is a layer until the end. [3]
- Blobs are streamed unchanged from the content store, and their digests are checked while they are written. No compression or decompression happens. [3]

### `manifest.json` and the index

- moby always asks containerd to write `manifest.json`, "for backwards compatibility with Docker image format". containerd picks one manifest for it, and moby prefers the host's platform. [2]
- Its shape: `[{"Config":"blobs/sha256/<hex>","RepoTags":["name:tag"],"Layers":["blobs/sha256/<hex>", ...]}]`. Layers are listed in the image manifest's order, base first. [3]
- Seen on this machine for a locally built single-platform image: 23 layers. [1]
- If exactly one `--platform` is given, the top-level `index.json` lists just that platform's image manifest (a single-level index). Otherwise it holds the full nested index, filtered by `WithPlatform` and `WithSkipMissing`. [2]
- Seen without `--platform` for `ubuntu:24.04`: `index.json` points at the original 6688-byte image index. That index still lists all six platforms, but only content that is present locally is exported. [1]
  - The amd64 manifest blob (424 bytes) was included, but its config and layers were not.
  - An attestation manifest (`application/vnd.in-toto+json` layer, annotation `io.containerd.manifest.subject`) was included.
  - So without `--platform`, walking the nested index can reach a manifest whose layers are not in the archive.

### `--platform`

- `docker image save --platform strings` exists ("Save only the given platform(s)", `os[/arch[/variant]]`). [1]
- With a single platform, both `index.json` and `manifest.json` describe that platform only. [1][2]
- On this arm64 host, `--platform linux/amd64 ubuntu:24.04` failed with `no suitable export target found: image with reference ubuntu:24.04 was found but does not provide the specified platform (linux/amd64)`. Only the arm64 layers are stored locally. So amd64 content must be pulled or built into the store first. [1]
- Without `--platform`, `manifest.json` points at the host platform (arm64 here), not amd64. The moby comment says: "When we export linux/amd64 only, manifest.json will point to linux/amd64." [1][2]
- So for a multi-platform image on this host, `--platform linux/amd64` is needed.

### Layer compression and media types

- Layer descriptors seen here are all `application/vnd.oci.image.layer.v1.tar+gzip` (gzip magic `1f 8b`). This covers both the pulled `ubuntu:24.04` and the locally built image. [1]
- The OCI spec also defines `application/vnd.oci.image.layer.v1.tar` (uncompressed), `+zstd`, and non-distributable variants. Images pulled with Docker schema2 manifests use `application/vnd.docker.image.rootfs.diff.tar.gzip`. [5]
- moby exports with `WithSkipNonDistributableBlobs()`, so non-distributable layers are left out. [2]
- Because blobs are copied as stored, a zstd image arrives as zstd. [3]
- CPython 3.12.3 `tarfile.OPEN_METH` supports only `tar`, `gz`, `bz2` and `xz`, so zstd cannot be read with the standard library. The tool should check the media type (or the magic bytes) and reject zstd. [6]

### Whiteouts (OCI image-spec v1.1.1, layer.md)

- `.wh.<basename>` is an empty regular file. It means `<basename>` in the same directory must be removed from lower layers, and the whiteout itself must not appear in the result. [5]
- Whiteouts apply only to lower or parent layers. A file in the same layer as a whiteout is not hidden by it. [5]
- `<dir>/.wh..wh..opq` hides all children of `<dir>` from lower layers, including all descendants. [5]
- The opaque marker "is applied first ... regardless of the ordering in which the whiteout file was encountered": it may appear after `a/b/...` entries in the same layer. [5]
  - Safe approach: make a first pass over the layer to collect opaque dirs and whiteouts, apply them, then extract the non-`.wh.` entries.
  - Alternative: track the paths this layer has created.
- Implementations SHOULD emit explicit whiteouts but MUST accept both kinds. [5]
- Existing path vs. entry: if both are directories, replace the directory's attributes. Otherwise unlink and recreate. A file must not be written through an existing symlink. [5]
- No `.wh.` entries were found in the ubuntu base layer or in 9 of the dev image's 23 layers that were scanned. That is expected, because cleanup there happens inside the same `RUN`. This means the whiteout path is not exercised by these images and needs its own test. [1]

### Pitfalls with tarfile on Python 3.12.3

- **Hard links**
  - The ubuntu base layer has 2 hard links (`usr/bin/perl5.38.2 -> usr/bin/perl`, `usr/bin/uncompress -> usr/bin/gunzip`). [1]
  - tarfile resolves `_link_target` against the extraction directory and calls `os.link` if the target exists there. So a link to a file from a lower layer that is already unpacked works. If the target is missing, tarfile looks for it earlier in the current archive. [6]
  - The OCI spec warns that links to files outside the layer "may fail". [5]
  - A hard link to a path that a whiteout removed in the same layer has no target.
- **Device nodes**
  - None appear in the ubuntu layer, where `dev/` is empty. [1]
  - tarfile's `makedev` calls `os.mknod`, which needs root (CAP_MKNOD). The `data` filter rejects special files with `SpecialFileError`. [6]
- **Filters**
  - The `data` filter rejects absolute symlink targets (`AbsoluteLinkError`), drops uid/gid, and masks modes. [6]
  - The `tar` filter also applies `mode & 0o755`, which strips setuid, setgid and sticky bits. Ubuntu has setuid `su`, `passwd` and `mount`, setgid `chage` (gid 42), and sticky `tmp/` and `run/lock/` (1777). [1][6]
  - So neither built-in filter keeps a faithful root filesystem. A faithful unpack needs `fully_trusted` (the 3.12 default when no filter is given, with a DeprecationWarning; the default becomes `data` in 3.14) plus the tool's own path containment checks. [6]
  - The built-in filters' containment check uses `os.path.realpath` on the host. That would follow an absolute symlink already unpacked in the root filesystem (for example `/x -> /usr`) out to the host's `/usr`.
- **Ownership**
  - `TarFile.chown` only changes owners when euid is 0. [6]
  - Unless `numeric_owner=True` is passed, it maps `uname`/`gname` through the host's passwd and group databases. The OCI spec says uname and gname "should be ignored" where uid and gid exist. [5][6]
  - Unpacking as non-root leaves every file owned by the caller, so ownership is lost.
- **xattrs**
  - The OCI spec lists xattrs as an attribute to preserve. [5]
  - CPython 3.12.3 tarfile has no xattr code: PAX `SCHILY.xattr.*` records are parsed but never applied. File capabilities (`security.capability`) are lost if any layer carries them. [6]

## Sources

1. Experiments on this machine, 2026-12-04, run read-only by piping `docker image save` into `tar t`/`tar xO`:
   - `docker version`, `docker info`, `docker image ls --tree`, `docker image save --help`.
   - `docker image save [--platform linux/arm64|linux/amd64] ubuntu:24.04` and the locally built dev image.
2. moby `daemon/containerd/image_exporter.go` at tag `docker-v29.9.3`, lines 36-110, https://raw.githubusercontent.com/moby/moby/docker-v29.9.3/daemon/containerd/image_exporter.go, read 2026-12-04. The containerd pin `github.com/containerd/containerd/v2 v2.4.2` is from that tag's `go.mod`.
3. containerd `core/images/archive/exporter.go` at v2.4.2 (`blobRecord` l.462, manifest selection l.280-330, `manifestsRecord` l.567, `writeTar` l.626), https://raw.githubusercontent.com/containerd/containerd/v2.4.2/core/images/archive/exporter.go, read 2026-12-04.
4. Project `Dockerfile`, pins `python3=3.12.3-0ubuntu2.1`, read 2026-12-04.
5. OCI image-spec v1.1.1 `layer.md` (media types, file attributes, hardlinks, changeset over existing files, whiteouts, opaque whiteout), https://raw.githubusercontent.com/opencontainers/image-spec/v1.1.1/layer.md, read 2026-12-04.
6. CPython v3.12.3 `Lib/tarfile.py` (`_get_filtered_attrs`, `tar_filter`, `data_filter`, `OPEN_METH`, `makedev`, `makelink`, `chown`, `_find_link_target`), https://raw.githubusercontent.com/python/cpython/v3.12.3/Lib/tarfile.py, read 2026-12-04.

## Not settled

- No amd64 image content is in this machine's store, so an amd64 save was not observed. Its layout comes from the code and is the same code path as the arm64 save.
- No whiteout entries were seen in any local layer. Whiteout behaviour rests on the OCI spec alone, not on observed BuildKit output.
- Whether any layer the project will publish carries xattrs or file capabilities was not checked.
- The CPython 3.12 rule that the default filter is `fully_trusted` with a DeprecationWarning comes from the 3.12 documentation and was not re-read in source here.
