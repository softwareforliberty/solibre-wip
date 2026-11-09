# syntax=docker/dockerfile:1.28.0@sha256:bb22d9815c728170f72750f4e5b0d672e06176142e1d602c7e66c050100b7e5b
# check=error=true

# Standardised build environment: everything needed to fetch vendor sources and
# build the kernel and userland for x86_64, plus the linters that
# scripts/check and scripts/audit run. QEMU runs on the host, not here.
#
# The image runs at the host's native architecture (no emulation, so kernel
# builds stay fast on Apple Silicon) and uses the x86_64-linux-gnu toolchain
# from the distro. On an arm64 host that is a cross compiler; on an amd64 host
# it is the native gcc under the same name — either way it is the same GCC.

# jscpd is published on npm, so install it with Node's own image.
FROM node:22-bookworm-slim@sha256:5ec23b7c622b00547753bc6ffd78085dd868a68aeb41c8e0a1418f033e13d96d AS jscpd
RUN npm install --global --no-fund --no-audit jscpd@5.4.2

FROM ubuntu:24.04@sha256:fe81560990fae86dc4743202b2cb4d3df98d0bcf949173cecef15ce1127ef852 AS dev
ENV DEBIAN_FRONTEND=noninteractive
# Every package is pinned, the cross toolchain's inside ${cross}.
# hadolint ignore=DL3008
RUN <<EOT
set -eu
if [ "$(dpkg --print-architecture)" = amd64 ]; then
    cross="gcc=4:13.2.0-7ubuntu1 binutils=2.42-4ubuntu2.10"
    cross="${cross} libc6-dev=2.39-0ubuntu8.9"
else
    cross="gcc-x86-64-linux-gnu=4:13.2.0-7ubuntu1"
    cross="${cross} binutils-x86-64-linux-gnu=2.42-4ubuntu2.10"
    cross="${cross} libc6-dev-amd64-cross=2.39-0ubuntu8cross1"
fi
apt-get update
# shellcheck disable=SC2086 # ${cross} is a list of packages, one word each.
apt-get install -y --no-install-recommends \
    ${cross} \
    bats=1.10.0-1 \
    bc=1.07.1-3ubuntu4 \
    bison=2:3.8.2+dfsg-1ubuntu0.24.04.1 \
    build-essential=12.10ubuntu1 \
    ca-certificates=20260816ubuntu0.24.04.2 \
    cppcheck=2.13.0-2ubuntu3 \
    cpio=2.15+dfsg-1ubuntu2.1 \
    curl=8.5.0-2ubuntu10.16 \
    file=1:5.45-3build1 \
    flawfinder=2.0.19-1.1 \
    flex=2.6.4-8.2build1 \
    gcovr=7.0-1 \
    git=1:2.43.0-1ubuntu7.4 \
    kmod=31+20240202-2ubuntu7.2 \
    libelf-dev=0.190-1.1ubuntu0.1 \
    libssl-dev=3.0.13-0ubuntu3.16 \
    python3=3.12.3-0ubuntu2.1 \
    python3-venv=3.12.3-0ubuntu2.1 \
    rsync=3.2.7-1ubuntu1.5 \
    xz-utils=5.6.1+really5.4.5-1ubuntu0.4 \
    yamllint=1.33.0-1
rm -rf /var/lib/apt/lists/*
EOT

# Opengrep and checkmake publish release binaries but no images, so each is
# downloaded for this architecture and checked against its release checksum.
RUN <<EOT
set -eu
if [ "$(dpkg --print-architecture)" = amd64 ]; then
    og=x86:46e8133cc490f9f50518061590ce2f6be5a08afaeda034471c0ceda4b3899808
    cm=amd64:e2effb876913f3ee2caef0ba35f6202c5e8a3cd55a077d8d2b9ce2034257b6af
else
    og=aarch64:d1433f63a90b8bc0b6ad4b498a13b372b856ce9a754a43484ba4920fe2d76dcf
    cm=arm64:409167c4abb99407bd232c3bbd351b8a39df57997feafde5a08bddffb0f2dcb4
fi
gh=https://github.com
curl -fsSLo /usr/local/bin/opengrep \
    "${gh}/opengrep/opengrep/releases/download/v1.33.1/opengrep_manylinux_${og%%:*}"
curl -fsSLo /usr/local/bin/checkmake \
    "${gh}/checkmake/checkmake/releases/download/v0.3.2/checkmake-v0.3.2.linux.${cm%%:*}"
sha256sum -c - <<SUMS
${og#*:}  /usr/local/bin/opengrep
${cm#*:}  /usr/local/bin/checkmake
SUMS
chmod 0755 /usr/local/bin/opengrep /usr/local/bin/checkmake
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

# The tools that build the disk image. Ubuntu's arm64 systemd-boot-efi ships
# only aa64 binaries, so on both architectures the x86_64 systemd-boot and
# UKI stub come from the amd64 package.
# hadolint ignore=DL3008
RUN <<EOT
set -eu
apt-get update
apt-get install -y --no-install-recommends \
    btrfs-progs=6.6.3-1.1build2 \
    dosfstools=4.2-1.1build1 \
    erofs-utils=1.7.1-1build2 \
    fdisk=2.39.3-9ubuntu6.6 \
    mtools=4.0.43-1build1 \
    python3-pefile=2023.2.7-3 \
    systemd-ukify=255.4-1ubuntu8.18
rm -rf /var/lib/apt/lists/*
deb=systemd-boot-efi_255.4-1ubuntu8.18_amd64.deb
base=https://archive.ubuntu.com/ubuntu/pool/universe/s/systemd
curl -fsSLo "/tmp/${deb}" "${base}/${deb}"
sha256sum -c - <<SUM
9c6da000e56ac2945b8c5b37147921b9c9ee058c1192246c89efcd189b0ff49b  /tmp/${deb}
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
/opt/lizard/bin/pip install --no-cache-dir lizard==1.25.1
ln -s /opt/lizard/bin/lizard /usr/local/bin/lizard
EOT

COPY --from=koalaman/shellcheck:v0.11.0@sha256:61862eba1fcf09a484ebcc6feea46f1782532571a34ed51fedf90dd25f925a8d \
    /bin/shellcheck /usr/local/bin/shellcheck
COPY --from=mvdan/shfmt:v3.14.1@sha256:8c06884a35683d8763fba6c0d9484d11a61a96da65f8d497d6f625825a6043f2 \
    /bin/shfmt /usr/local/bin/shfmt
COPY --from=hadolint/hadolint:v2.15.1@sha256:32dac94127fd60b7b7e3fbfc65e1383b9b5e25c9bfd7b8536de7a539fe68a12d \
    /bin/hadolint /usr/local/bin/hadolint
COPY --from=ghcr.io/reteps/dockerfmt:v0.5.4@sha256:f7ccef07090dee3318f3521a91b12956a5655bd347f5c6749a3e5a1da5293626 \
    /ko-app/dockerfmt /usr/local/bin/dockerfmt
COPY --from=aquasec/trivy:0.76.2@sha256:8f6bb947dbc528902e11f2f5be52f7b519f6a39d5d148f41166f2040499768fb \
    /usr/local/bin/trivy /usr/local/bin/trivy
COPY --from=ghcr.io/gitleaks/gitleaks:v8.30.1@sha256:c00b6bd0aeb3071cbcb79009cb16a60dd9e0a7c60e2be9ab65d25e6bc8abbb7f \
    /usr/bin/gitleaks /usr/local/bin/gitleaks
COPY --from=jscpd /usr/local/bin/node /usr/local/bin/node
COPY --from=jscpd \
    /usr/local/lib/node_modules/jscpd /usr/local/lib/node_modules/jscpd

# The repository is bind-mounted from the host with the host user's
# ownership, which git refuses to read as root without this.
RUN <<EOT
set -eu
ln -s ../lib/node_modules/jscpd/run-jscpd.js /usr/local/bin/jscpd
git config --system --add safe.directory /os
EOT

WORKDIR /os

# A build environment, not a service: there is nothing to health-check.
HEALTHCHECK NONE

CMD ["/bin/bash"]

ARG VERSION=0.0.0-dev
ARG REVISION=unknown
LABEL org.opencontainers.image.title="myfoss-os-dev" \
    org.opencontainers.image.description="Solibre build environment" \
    org.opencontainers.image.version="${VERSION}" \
    org.opencontainers.image.revision="${REVISION}"
