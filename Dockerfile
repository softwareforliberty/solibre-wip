# Standardised build environment: everything needed to fetch vendor sources and
# build the kernel and userland for x86_64. QEMU runs on the host, not here.
#
# The image runs at the host's native architecture (no emulation, so kernel
# builds stay fast on Apple Silicon) and uses the x86_64-linux-gnu toolchain
# from the distro. On an arm64 host that is a cross compiler; on an amd64 host
# it is the native gcc under the same name — either way it is the same GCC.
FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN if [ "$(dpkg --print-architecture)" = amd64 ]; then \
        cross="gcc binutils libc6-dev"; \
    else \
        cross="gcc-x86-64-linux-gnu binutils-x86-64-linux-gnu libc6-dev-amd64-cross"; \
    fi && \
    apt-get update && apt-get install -y --no-install-recommends \
        $cross \
        bc \
        bison \
        build-essential \
        ca-certificates \
        cpio \
        curl \
        file \
        flex \
        kmod \
        libelf-dev \
        libssl-dev \
        python3 \
        rsync \
        xz-utils \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /os

CMD ["/bin/bash"]
