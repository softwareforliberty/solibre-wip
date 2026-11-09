IMAGE   := myfoss-os-dev
VOLPFX  := myfoss-os

# Every vendor package is a directory holding a get.sh. Each one's src/ is a
# Docker volume (case-sensitive ext4, and much faster than the host bind mount),
# as is build/obj/ for intermediate build trees. Only final artifacts land in
# build/ on the host, where QEMU picks them up.
VENDOR_PKGS := $(patsubst %/get.sh,%,$(wildcard vendor/*/*/get.sh))
VENDOR_VOLUMES := $(foreach p,$(VENDOR_PKGS),-v $(VOLPFX)-$(subst /,-,$(p)):/os/$(p)/src)
VOLUMES := $(VENDOR_VOLUMES) -v $(VOLPFX)-build-obj:/os/build/obj
DOCKER  := docker run --rm -v "$(CURDIR):/os" $(VOLUMES) $(IMAGE)
DOCKER_IT := docker run --rm -it -v "$(CURDIR):/os" $(VOLUMES) $(IMAGE)

# QEMU runs natively on the host. Kernel messages go to both the serial port
# (this terminal) and the framebuffer console (the window); the last console=
# is /dev/console, which is where init writes.
QEMU := qemu-system-x86_64 -machine q35 -cpu max -smp 2 -m 2G -no-reboot \
        -kernel build/bzImage -initrd build/initramfs.cpio
QEMU_APPEND := console=ttyS0 console=tty0 fbcon=font:TER16x32

# Guest display size. QEMU's cocoa window maps one guest pixel to one physical
# pixel, so on a 2x Retina screen 2560x1600 opens a 1280x800-point window.
# Override per machine, e.g. `make run QEMU_RES=1920x1200`.
QEMU_RES ?= 2560x1600
QEMU_GPU := -vga none -device virtio-gpu-pci,xres=$(word 1,$(subst x, ,$(QEMU_RES))),yres=$(word 2,$(subst x, ,$(QEMU_RES)))

.PHONY: run all build check vendor smoke-test docker-image docker-build shell
.PHONY: clean distclean _vendor _compile _test FORCE

# Build in Docker, then boot in a native QEMU window.
run: build
	$(QEMU) -append "$(QEMU_APPEND)" -serial stdio \
		$(QEMU_GPU) -display cocoa

# Everything `make run` boots.
all: build

# Compile inside the container; artifacts land in build/ via the bind mount.
build: vendor
	$(DOCKER) make -C /os _compile

# Fetch every vendor package (each get.sh is a no-op when already current).
vendor: docker-image
	$(DOCKER) make -C /os _vendor

# Boot headless and check that init comes up.
smoke-test: build
	scripts/smoke-test.sh

# The project's tests: for now, the headless boot.
check: smoke-test

docker-image:
	@docker image inspect $(IMAGE) >/dev/null 2>&1 || $(MAKE) docker-build

docker-build:
	docker build -t $(IMAGE) .

# Interactive shell inside the build container, with the vendor volumes mounted.
shell: docker-image
	$(DOCKER_IT) /bin/bash

clean:
	rm -rf build
	-docker volume rm $(VOLPFX)-build-obj

# Also drop the fetched vendor sources.
distclean: clean
	-docker volume rm $(foreach p,$(VENDOR_PKGS),$(VOLPFX)-$(subst /,-,$(p)))

# ── Internal — only called from inside the container ─────────────────────────
ARCH          := x86_64
CROSS_COMPILE := x86_64-linux-gnu-
CC            := $(CROSS_COMPILE)gcc
CFLAGS        := -std=c99 -Wall -Wextra -Wvla
JOBS          := $(shell nproc 2>/dev/null || echo 1)

KSRC := vendor/kernel/org.kernel.linux/src
KOBJ := build/obj/kernel
KMAKE := $(MAKE) -C $(KSRC) O=$(CURDIR)/$(KOBJ) ARCH=$(ARCH) \
         CROSS_COMPILE=$(CROSS_COMPILE) -j$(JOBS)

_vendor:
	@for s in $(addsuffix /get.sh,$(VENDOR_PKGS)); do sh $$s || exit 1; done

# The generator's tests under coverage. pytest exits 5 when it collects
# nothing, which passes until the first test exists. The coverage data lives
# in a temporary file so the repository stays clean.
PYBIN := /opt/solibre-python/bin
export COVERAGE_FILE := /tmp/solibre.coverage

_test:
ifneq ($(wildcard tests/pathgen),)
	@rm -f $(COVERAGE_FILE)
	@$(PYBIN)/coverage run -m pytest -p no:cacheprovider tests/pathgen \
		|| test $$? -eq 5
	@test ! -e $(COVERAGE_FILE) || $(PYBIN)/coverage report
endif

# Upstream defconfig plus our fragment; editing the fragment regenerates it.
$(KOBJ)/.config: config/kernel.config
	$(KMAKE) x86_64_defconfig kvm_guest.config
	cd $(KSRC) && ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) \
		scripts/kconfig/merge_config.sh -O $(CURDIR)/$(KOBJ) \
		$(CURDIR)/$(KOBJ)/.config $(CURDIR)/config/kernel.config

# The kernel's own make tracks what is out of date, so always defer to it.
build/bzImage: $(KOBJ)/.config FORCE
	$(KMAKE) bzImage
	cp $(KOBJ)/arch/x86/boot/bzImage $@

build/obj/init: src/org.solibre.init/init.c
	$(CC) $(CFLAGS) -static -O2 -o $@ $<

# gen_init_cpio (built with the kernel) writes the archive from a file list, so
# device nodes need no root privileges.
define INITRAMFS_LIST
dir /dev 0755 0 0
nod /dev/console 0600 0 0 c 5 1
dir /proc 0755 0 0
dir /sys 0755 0 0
file /init build/obj/init 0755 0 0
endef

build/initramfs.cpio: build/obj/init build/bzImage
	$(file >build/obj/initramfs.list,$(INITRAMFS_LIST))
	$(KOBJ)/usr/gen_init_cpio build/obj/initramfs.list > $@

_compile: build/bzImage build/initramfs.cpio

FORCE:
