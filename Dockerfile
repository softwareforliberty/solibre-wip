# syntax=docker/dockerfile:1.28.0@sha256:bb22d9815c728170f72750f4e5b0d672e06176142e1d602c7e66c050100b7e5b
# check=error=true

# Standardised build environment: everything needed to fetch vendor sources and
# build the kernel and userland for x86_64, plus the linters that
# the gate and the audit run. QEMU runs on the host, not here.
#
# The image runs at the host's native architecture (no emulation, so kernel
# builds stay fast on Apple Silicon) and uses the x86_64-linux-gnu toolchain
# from the distro. On an arm64 host that is a cross compiler; on an amd64 host
# it is the native gcc under the same name — either way it is the same GCC.

# jscpd is published on npm, so install it with Node's own image.
FROM node:22-bookworm-slim@sha256:5ec23b7c622b00547753bc6ffd78085dd868a68aeb41c8e0a1418f033e13d96d AS jscpd
RUN npm install --global --no-fund --no-audit jscpd@5.4.2

# The Go tools publish no release built with a patched Go toolchain or with
# patched dependencies, so each is built from its pinned tag with a current
# toolchain, and the dependencies with a fixed release are raised to it. Every
# module is fetched through the Go checksum database. Go cross-compiles
# without cgo, so the stage runs at the builder's own architecture, never
# emulated, and builds for the image's.
FROM --platform=$BUILDPLATFORM golang:1.27.3-bookworm@sha256:dc0963f32053e4bc451d24d87e3892d42d01021b61f093e98eb95c0352bb84b0 AS gotools
ARG TARGETOS
ARG TARGETARCH
ENV CGO_ENABLED=0 GOOS=${TARGETOS} GOARCH=${TARGETARCH}
# Every module is pinned in the build calls, which hadolint can't see into.
# hadolint ignore=DL3062
RUN <<EOT
set -eu
# build <binary> <package>@<version> [<module>@<version>...]
build() {
    out=$1 pkg=$2
    shift 2
    mkdir "/tmp/${out}"
    go -C "/tmp/${out}" mod init "build/${out}"
    go -C "/tmp/${out}" get "${pkg}" "$@"
    go -C "/tmp/${out}" build -trimpath -o "/out/${out}" "${pkg%@*}"
}
x=golang.org/x
build checkmake github.com/checkmake/checkmake/cmd/checkmake@v0.3.2 \
    ${x}/sys@v0.49.0
build dockerfmt github.com/reteps/dockerfmt@v0.5.4 \
    github.com/moby/buildkit@v0.31.1 ${x}/mod@v0.40.0
build gitleaks github.com/zricethezav/gitleaks/v8@v8.30.1 \
    github.com/klauspost/compress@v1.18.7 github.com/mholt/archives@v0.1.5 \
    github.com/nwaples/rardecode/v2@v2.2.0 \
    github.com/ulikunitz/xz@v0.5.15 \
    ${x}/crypto@v0.58.0 \
    ${x}/sys@v0.49.0 ${x}/text@v0.43.0
build shfmt mvdan.cc/sh/v3/cmd/shfmt@v3.14.1
EOT

FROM ubuntu:24.04@sha256:2198e4c65076e9cb0b3d695219df667c0e3b0072da64ca3c2648aca17dcecaf5 AS dev
ENV DEBIAN_FRONTEND=noninteractive
# Every package of the archive the image takes is pinned, in this one layer,
# the cross toolchain's inside ${cross}. apt's package lists and downloads sit
# in build cache mounts, not in the layer, so a layer made again for a changed
# pin downloads only what changed. Ubuntu's image deletes each download after
# it is installed; that setting goes first. Among them: Clang 18 and the
# sanitizer runtimes the tests link, for Mull's plugin below; the tools that
# build the disk image; the rasteriser of the icons (desktop R44), librsvg
# 2.58.0; and the step sandbox's bubblewrap, with setpriv of util-linux to set
# a step's capabilities and user (record 0007).
# hadolint ignore=DL3008
RUN --mount=type=cache,id=solibre-apt-archives,target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=solibre-apt-lists,target=/var/lib/apt/lists,sharing=locked \
    <<EOT
set -eu
rm -f /etc/apt/apt.conf.d/docker-clean
echo 'Binary::apt::APT::Keep-Downloaded-Packages "true";' \
    >/etc/apt/apt.conf.d/keep-downloads
if [ "$(dpkg --print-architecture)" = amd64 ]; then
    cross="gcc=4:13.2.0-7ubuntu1 binutils=2.42-4ubuntu2.12"
    cross="${cross} libc6-dev=2.39-0ubuntu8.14"
else
    cross="gcc-x86-64-linux-gnu=4:13.2.0-7ubuntu1"
    cross="${cross} binutils-x86-64-linux-gnu=2.42-4ubuntu2.12"
    cross="${cross} libc6-dev-amd64-cross=2.39-0ubuntu8cross1"
fi
apt-get update
# shellcheck disable=SC2086 # ${cross} is a list of packages, one word each.
apt-get install -y --no-install-recommends \
    ${cross} \
    apt=2.8.4ubuntu0.1 \
    bc=1.07.1-3ubuntu4 \
    bison=2:3.8.2+dfsg-1ubuntu0.24.04.1 \
    btrfs-progs=6.6.3-1.1build2 \
    bubblewrap=0.9.0-1ubuntu0.3 \
    build-essential=12.10ubuntu1 \
    ca-certificates=20261130ubuntu0.24.04.1 \
    clang-18=1:18.1.3-1ubuntu1 \
    clang-format-18=1:18.1.3-1ubuntu1 \
    cmake=3.28.3-1build7 \
    cpio=2.15+dfsg-1ubuntu2.1 \
    cppcheck=2.13.0-2ubuntu3 \
    curl=8.5.0-2ubuntu10.18 \
    dosfstools=4.2-1.1build1 \
    doxygen=1.9.8+ds-2ubuntu0.1 \
    erofs-utils=1.7.1-1build2 \
    fdisk=2.39.3-9ubuntu6.7 \
    file=1:5.45-3build1 \
    flawfinder=2.0.19-1.1 \
    flex=2.6.4-8.2build1 \
    gcovr=7.0-1 \
    git=1:2.43.0-1ubuntu7.5 \
    gpg=2.4.4-2ubuntu17.7 \
    gpg-agent=2.4.4-2ubuntu17.7 \
    gpgv=2.4.4-2ubuntu17.7 \
    libclang-rt-18-dev=1:18.1.3-1ubuntu1 \
    libelf-dev=0.190-1.1ubuntu0.2 \
    libpcre2-8-0=10.42-4ubuntu2.2 \
    librsvg2-bin=2.58.0+dfsg-1ubuntu0.1 \
    libssl-dev=3.0.13-0ubuntu3.18 \
    llvm-18=1:18.1.3-1ubuntu1 \
    mtools=4.0.43-1build1 \
    ninja-build=1.11.1-2 \
    pkgconf=1.8.1-2build1 \
    python3=3.12.3-0ubuntu2.1 \
    python3-pefile=2023.2.7-3 \
    python3-venv=3.12.3-0ubuntu2.1 \
    rsync=3.2.8-0ubuntu0.24.04.2 \
    systemd-ukify=255.4-1ubuntu8.19 \
    unzip=6.0-28ubuntu4.1 \
    util-linux=2.39.3-9ubuntu6.7 \
    xz-utils=5.6.1+really5.4.5-1ubuntu0.4 \
    yamllint=1.33.0-1
EOT

# Mull publishes a core .deb and a plugin .deb per architecture, checked against
# their release checksums. It is a plugin for Clang 18, installed above; apt
# installs the two against the cached package lists.
# hadolint ignore=DL3008
RUN --mount=type=cache,id=solibre-apt-lists,target=/var/lib/apt/lists,sharing=locked \
    <<EOT
set -eu
if [ "$(dpkg --print-architecture)" = amd64 ]; then
    arch=amd64
    mu=dab4e04a1342cb4fdc034bf80d9282a458d31a82d8ba01494cb1f6de9d6d102b
    base=d8c804720ca494d03d5b25dce4cb898a26089c9745831df161c140739a74d856
else
    arch=aarch64
    mu=00df5acbb1e1fe303d67282338177930927f74162f60c93cb9da9732cee85923
    base=1251108b619a39c5724b6c5c7efdea58ed42588f0ce983b6fc8f6687968db84e
fi
rel=https://github.com/mull-project/mull/releases/download/0.37.0
plugin="Mull-18-0.37.0-LLVM-18.1.3-ubuntu-${arch}-24.04.deb"
core="Mull-0.37.0-ubuntu-${arch}-24.04.deb"
curl -fsSLo "/tmp/${plugin}" "${rel}/${plugin}"
curl -fsSLo "/tmp/${core}" "${rel}/${core}"
sha256sum -c - <<SUM
${mu}  /tmp/${plugin}
${base}  /tmp/${core}
SUM
apt-get update
apt-get install -y --no-install-recommends "/tmp/${core}" "/tmp/${plugin}"
rm -f "/tmp/${plugin}" "/tmp/${core}"
EOT

# clang-tidy 23 lints the C++, though Clang 18 compiles it: clang-tidy 18 ran
# every check over the system headers in each source, libc++'s among them,
# then threw away what they found, and 23 skips them, which took 58% off the
# lint of 19 sample sources (record 0042). Ubuntu 24.04 has no clang-tidy past
# 18, so the script installs it from apt.llvm.org's .debs, each checked
# against its checksum, and apt takes the rest from Ubuntu against the cached
# lists. The script is mounted, not copied, so it adds no layer of its own.
RUN --mount=type=cache,id=solibre-apt-lists,target=/var/lib/apt/lists,sharing=locked \
    --mount=type=bind,source=docker/clang-tidy/install-clang-tidy,target=/tmp/install-clang-tidy \
    sh /tmp/install-clang-tidy

# Opengrep publishes release binaries but no images, so it is downloaded for
# this architecture and checked against its release checksum.
RUN <<EOT
set -eu
if [ "$(dpkg --print-architecture)" = amd64 ]; then
    og=x86:46e8133cc490f9f50518061590ce2f6be5a08afaeda034471c0ceda4b3899808
else
    og=aarch64:d1433f63a90b8bc0b6ad4b498a13b372b856ce9a754a43484ba4920fe2d76dcf
fi
gh=https://github.com
curl -fsSLo /usr/local/bin/opengrep \
    "${gh}/opengrep/opengrep/releases/download/v1.33.1/opengrep_manylinux_${og%%:*}"
sha256sum -c - <<SUMS
${og#*:}  /usr/local/bin/opengrep
SUMS
chmod 0755 /usr/local/bin/opengrep
EOT

# Taplo publishes a gzipped release binary per architecture, checked against
# its checksum.
RUN <<EOT
set -eu
if [ "$(dpkg --print-architecture)" = amd64 ]; then
    tp=x86_64:8fe196b894ccf9072f98d4e1013a180306e17d244830b03986ee5e8eabeb6156
else
    tp=aarch64:033681d01eec8376c3fd38fa3703c79316f5e14bb013d859943b60a07bccdcc3
fi
curl -fsSLo /tmp/taplo.gz \
    "https://github.com/tamasfe/taplo/releases/download/0.10.0/taplo-linux-${tp%%:*}.gz"
sha256sum -c - <<SUM
${tp#*:}  /tmp/taplo.gz
SUM
gzip -dc /tmp/taplo.gz >/usr/local/bin/taplo
chmod 0755 /usr/local/bin/taplo
rm /tmp/taplo.gz
EOT

# The disk image's boot loader. Ubuntu's arm64 systemd-boot-efi ships only aa64
# binaries, so on both architectures the x86_64 systemd-boot and UKI stub come
# from the amd64 package.
RUN <<EOT
set -eu
deb=systemd-boot-efi_255.4-1ubuntu8.19_amd64.deb
base=https://archive.ubuntu.com/ubuntu/pool/universe/s/systemd
curl -fsSLo "/tmp/${deb}" "${base}/${deb}"
sha256sum -c - <<SUM
bf0b34686502dc217f4978d23c4e5e6bbaab2086ae6e47d3a472b923a3899391  /tmp/${deb}
SUM
dpkg-deb -x "/tmp/${deb}" /tmp/systemd-boot
mkdir -p /opt/systemd-boot-x64
efi=/tmp/systemd-boot/usr/lib/systemd/boot/efi
cp "${efi}/systemd-bootx64.efi" "${efi}/linuxx64.efi.stub" /opt/systemd-boot-x64/
rm -rf "/tmp/${deb}" /tmp/systemd-boot
EOT

# The generator's KDL parser and the Python gate tools, with hashes pinned.
# The list is bind-mounted, so no layer keeps it.
RUN --mount=type=bind,source=docker/requirements.txt,target=/tmp/requirements.txt \
    <<EOT
set -eu
python3 -m venv /opt/solibre-python
/opt/solibre-python/bin/pip install --no-cache-dir --require-hashes \
    -r /tmp/requirements.txt
EOT

# lizard is published on PyPI.
RUN <<EOT
set -eu
python3 -m venv /opt/lizard
/opt/lizard/bin/pip install --no-cache-dir pip==26.3 lizard==1.25.1
# pip vendors an old setuptools and has no use once lizard is installed.
/opt/lizard/bin/pip uninstall --yes pip
ln -s /opt/lizard/bin/lizard /usr/local/bin/lizard
EOT

COPY --from=koalaman/shellcheck:v0.11.0@sha256:61862eba1fcf09a484ebcc6feea46f1782532571a34ed51fedf90dd25f925a8d \
    /bin/shellcheck /usr/local/bin/shellcheck
COPY --from=gotools /out/shfmt /usr/local/bin/shfmt
COPY --from=hadolint/hadolint:v2.15.1@sha256:32dac94127fd60b7b7e3fbfc65e1383b9b5e25c9bfd7b8536de7a539fe68a12d \
    /bin/hadolint /usr/local/bin/hadolint
COPY --from=gotools /out/dockerfmt /usr/local/bin/dockerfmt
COPY --from=gotools /out/checkmake /usr/local/bin/checkmake
COPY --from=aquasec/trivy:0.76.2@sha256:8f6bb947dbc528902e11f2f5be52f7b519f6a39d5d148f41166f2040499768fb \
    /usr/local/bin/trivy /usr/local/bin/trivy
# Grype scans the parts list of what ships (vendor-sbom R3).
COPY --from=anchore/grype:v0.122.1@sha256:661583704a253c0448ed63998b5ea2cd9d5a76ee71eedc4aed439b8ce3e93a1c \
    /grype /usr/local/bin/grype
COPY --from=gotools /out/gitleaks /usr/local/bin/gitleaks
COPY --from=jscpd /usr/local/bin/node /usr/local/bin/node
COPY --from=jscpd \
    /usr/local/lib/node_modules/jscpd /usr/local/lib/node_modules/jscpd

# The repository is bind-mounted from the host with the host user's
# ownership, which git refuses to read as root without this.
RUN <<EOT
set -eu
ln -s ../lib/node_modules/jscpd/run-jscpd.js /usr/local/bin/jscpd
ln -s /usr/bin/clang-format-18 /usr/local/bin/clang-format
git config --system --add safe.directory /os
EOT

# The step sandbox's code and the instance's profile and capabilities are
# image files, so they take part in the image's hash.
COPY docker/step-sandbox/step-sandbox /usr/local/libexec/solibre/step-sandbox
COPY docker/instance/ /usr/local/share/solibre/instance/

WORKDIR /os

# A build environment, not a service: there is nothing to health-check.
HEALTHCHECK NONE

CMD ["/bin/bash"]

ARG VERSION=0.0.0-dev
ARG REVISION=unknown
LABEL org.opencontainers.image.title="softwareforliberty-solibre-os-dev" \
    org.opencontainers.image.description="Solibre build environment" \
    org.opencontainers.image.version="${VERSION}" \
    org.opencontainers.image.revision="${REVISION}"
