# Builds the Solibre OS: the kernel, the init programs, the initramfs, the
# edition image and the UEFI disk image, all inside the build container, and
# boots the result in QEMU on the host. The host half needs GNU Make 3.81 or
# later; the part that runs in the container needs GNU Make 4.3 or later, for
# grouped targets (`&:`).

.DELETE_ON_ERROR:
.SUFFIXES:
SHELL := /bin/sh
.SHELLFLAGS := -eu -c

# The folder of the checkout's test programs, which the gate, test-one and
# the goals that rewrite references and seeds all build in (shared-store
# R25): the same in every checkout, the main one included, so the coverage
# objects, which name their folder, can come from the compiler cache another
# checkout filled (gate-speed R10, two-instances R44). scripts/on-commit/gate.bash and
# scripts/on-audit/audit.bash name it too.
GATE_FOLDER := build/obj/tests/gate

# Every vendor package is a directory holding a get.sh. Each one's src/ is a
# folder of the store's volume (case-sensitive ext4, and much faster than the
# host bind mount), one per pin, shared by every checkout (shared-store R10)
# and seen read-only by every step (two-instances R11), as build/obj/ is an
# overlay on the work volume. Only final artifacts land in build/ on the host,
# where QEMU picks them up. Only the store's tool writes a vendor folder, in a
# stage it renames into place.
# Where the shared instance and every step see the store.
STORE ?= /store
# Every make recipe step is one `docker exec` into the checkout's instance,
# sandboxed as a step of kind make (two-instances R5): no network (R24), the
# vendor folders read-only (R11), nothing named here.
DOCKER    = scripts/instance step make --
DOCKER_IT = scripts/instance step make --tty --

# The job count of the build: `make build JOBS=4`, or JOBS=4 in the
# environment. Empty means a job for each processor of the container.
JOBS ?=

# Set to anything, even 0, to make prune-checkouts only list what it would
# remove.
DRY_RUN ?=

# QEMU runs natively on the host, started by scripts/during-make/run-boot-qemu.sh. The guest
# display size is QEMU's cocoa window, which maps one guest pixel to one
# physical pixel, so on a 2x Retina screen 2560x1600 opens a 1280x800-point
# window. Override per machine, e.g. `make run QEMU_RES=1920x1200`.
QEMU_RES ?= 2560x1600
export QEMU_RES

# The QEMU window's title and process name, so that checkouts running at the
# same time can be told apart.
WINDOW_TITLE := Solibre - $(shell basename "$(CURDIR)")
# The title inside single quotes: each single quote in it is closed, escaped
# and reopened.
WINDOW_TITLE_Q := $(subst ','\'',$(WINDOW_TITLE))

# Build in Docker, then boot the disk image under UEFI in a native QEMU window.
.PHONY: run
run: build
	scripts/during-make/run-boot-qemu.sh uefi "$(CURDIR)/build/solibre.img" \
		--vars "$(CURDIR)/build/edk2-vars.fd" --title '$(WINDOW_TITLE_Q)'

# Boot the kernel and initramfs directly, skipping the firmware and the boot
# loader, for kernel work.
.PHONY: run-direct
run-direct: build
	scripts/during-make/run-boot-qemu.sh direct "$(CURDIR)/build/solibre.img" \
		--kernel "$(CURDIR)/build/bzImage" \
		--initrd "$(CURDIR)/build/initramfs.cpio" \
		--cmdline-file config/boot.cmdline --title '$(WINDOW_TITLE_Q)'

# The text of $(1) with a backslash before each extended regular expression
# metacharacter, so that it matches itself. Deferred (=) because it takes an
# argument. A single quote in the text is closed, escaped and reopened.
ere_quote = $(shell printf '%s' '$(subst ','\'',$(1))' \
	| sed 's/[][\.*^$$(){}+?|]/\\&/g')

# The disk as run-boot-qemu.sh hands it to QEMU, with each comma doubled, as an
# extended regular expression that matches it literally.
COMMA := ,
STOP_PATH := $(subst $(COMMA),$(COMMA)$(COMMA),$(CURDIR))/build/solibre.img
STOP_DISK := $(subst ','\'',$(call ere_quote,$(STOP_PATH)))

# End this checkout's QEMU, the one whose disk is its build/solibre.img, and no
# other checkout's or a smoke test's. pkill exits 1 when none is running.
.PHONY: stop
stop:
	pkill -f '^([^ ]*/)?qemu-system-x86_64 .*file=$(STOP_DISK),' || [ $$? -eq 1 ]

# Everything `make run` boots.
.PHONY: all
all: build

# Compile inside the container; artifacts land in build/ via the bind mount.
.PHONY: build
build: docker-image
	$(DOCKER) sh -c 'exec make -C /os -j$(or $(JOBS),"$$(sh /os/scripts/lib/jobs-by-memory.sh compile)") _compile'

# Fetch the vendor packages whose folder the store lacks; with every folder in
# the store, as when another checkout has fetched the same pins, nothing is
# downloaded or written (R11). A target whose container mounts the folders
# needs no `vendor` first: its step fills them as it opens, once a run (R47),
# and a second step would only open the instance and ask the store again.
.PHONY: vendor
vendor: docker-image
	sh scripts/during-make/vendor-fill-missing-folders.sh

# Boot headless and check that init comes up.
.PHONY: smoke-test
smoke-test: build
	scripts/on-audit/boot-smoke-test-qemu.sh

# Rewrite the renderer's reference images from the renderer as it is now, and
# the smoke test's boxes from the windows' layouts (R42). Run it when a
# change to the drawing is meant, and read the images it writes in git before
# committing them. Neither the gate nor the audit runs it.
.PHONY: update-references
update-references: build
	$(DOCKER) sh -c 'exec make -C /os _update-references TEST_OBJ=$(GATE_FOLDER)'

# Rewrite the fuzzers' seed corpora from the codecs' tests: one real message
# for each id of each generated decoder (scene-workers Q2). Run it when a schema
# changes, and read what it wrote in git before committing it. Neither the gate
# nor the audit runs it.
.PHONY: update-fuzz-seeds
update-fuzz-seeds: build
	$(DOCKER) sh -c 'exec make -C /os _update-fuzz-seeds TEST_OBJ=$(GATE_FOLDER)'

# Builds the API pages of every bundle that has a docs/Doxyfile, with Doxygen,
# into build/docs/<bundle-id>/html/. It fails on a public declaration that has
# no doc comment (config-service R77).
.PHONY: docs
docs: docker-image
	$(DOCKER) sh -c 'cd /os && exec sh scripts/during-make/docs-build-api-pages-doxygen.sh'

# The project's tests: for now, the headless boot.
.PHONY: check
check: smoke-test

# Rebuilds the image when the Dockerfile changed (R11): a second when the cache
# is warm. Every target that runs the container depends on it.
.PHONY: docker-image
docker-image:
	sh scripts/during-make/any-refuse-when-disk-nearly-full.sh
	sh scripts/image-build/build-dev-image.sh --quiet >/dev/null

.PHONY: docker-build
docker-build:
	sh scripts/during-make/any-refuse-when-disk-nearly-full.sh
	sh scripts/image-build/build-dev-image.sh >/dev/null

# Interactive shell inside the build container, with the vendor folders mounted
# read-only.
.PHONY: shell
shell: docker-image
	$(DOCKER_IT) /bin/bash

# Removes the checkout's instance, its container and work volume, then build/;
# in a child worktree it empties the folder in its parent's work volume and
# removes nothing on Docker (two-instances R30). The instance goes first, so
# its refusal (R2) leaves build/ as it is. Images are named by their inputs and
# shared (R6), so no checkout removes one.
.PHONY: clean
clean:
	scripts/instance remove
	rm -rf build

# Removes the images and volumes of worktrees that no longer exist, listing
# each first. `make prune-checkouts DRY_RUN=1` only lists them. An instance
# whose labelled folder is a live checkout of any clone is kept, with that
# checkout's vendor pins and clang-tidy cache list (two-instances R31). It
# also removes the scratch folders under $TMPDIR of runs a KILL ended.
.PHONY: prune-checkouts
prune-checkouts:
	DRY_RUN='$(DRY_RUN)' sh scripts/by-hand/prune-gone-checkout-instances.sh

# Trims the store to its cap now (R33, R34) and prints its size. It opens only
# the shared instance (two-instances flow 14), so it makes no checkout instance,
# and needs neither the vendor folders nor the floor (R3), so space can always
# be freed. SOLIBRE_STORE_CAP_GB, in the environment or as a make variable, sets
# the cap in whole GB.
.PHONY: trim-store
trim-store:
	scripts/instance shared tools -- env $(if $(filter undefined,$(origin SOLIBRE_STORE_CAP_GB)),,SOLIBRE_STORE_CAP_GB='$(SOLIBRE_STORE_CAP_GB)') sh -c '/opt/solibre-python/bin/python -m tools.store --store $(STORE) trim && /opt/solibre-python/bin/python -m tools.store --store $(STORE) size'

# What clean removes. The store, with its vendor folders, is shared with every
# checkout, so distclean never removes it; prune-checkouts removes a vendor
# folder once no live checkout pins it (R14).
.PHONY: distclean
distclean: clean

# ── Internal — only called from inside the container ──────────────────────────
# Make 3.81 on the host can't parse the grouped targets below, so the host
# skips the section. The hierarchy paths come from the generated fragment,
# which only the internal goals read, so the host never needs Python either.
ifneq ($(filter _%,$(MAKECMDGOALS)),)
    ARCH          := x86_64
    CROSS_COMPILE := x86_64-linux-gnu-
    CC            := $(CROSS_COMPILE)gcc
    CFLAGS        := -std=c99 -Wall -Wextra -Wvla

    KSRC := vendor/kernel/org.kernel.linux/src
    KOBJ := build/obj/kernel
    # The kernel's build tree is in the store's stage, never in a work volume
    # (R42), so what the work volume holds of it is the link to the entry,
    # which holds bzImage, gen_init_cpio and config. The build counter and
    # timestamp are fixed, so relinking the kernel from the same inputs gives
    # the same bzImage and the disk image is left alone (R20).
    KERNEL_PREFIX = $(CURDIR)/$(KOBJ)/prefix
    KMAKE := $(MAKE) -C $(KSRC) ARCH=$(ARCH) \
             CROSS_COMPILE=$(CROSS_COMPILE) \
             KBUILD_BUILD_TIMESTAMP='Thu Jan  1 00:00:00 UTC 1970' \
             KBUILD_BUILD_USER=solibre KBUILD_BUILD_HOST=solibre \
             KBUILD_BUILD_VERSION=1

    PYBIN       := /opt/solibre-python/bin
    OBJ         := build/obj
    PATHS_H     := $(OBJ)/include/solibre/paths.h
    PATHS_MK    := $(OBJ)/paths.mk
    KDLNODES_SRC := $(wildcard tools/kdlnodes/*.py)
    PATHGEN_SRC := $(wildcard tools/pathgen/*.py) $(KDLNODES_SRC)
    PATHS_INPUTS := config/paths.kdl $(PATHGEN_SRC)
    IDENTITIES_H := $(OBJ)/include/solibre/identities.h
    IDENTGEN_SRC := $(wildcard tools/identgen/*.py) $(KDLNODES_SRC)
    IDENTITIES_INPUTS := config/identities.kdl $(IDENTGEN_SRC)
    # Where the tests keep their scratch files; the gate passes a fresh one.
    TESTDIR     ?= /tmp/solibre-test
    # Where the test programs write their coverage counters, a folder of the
    # run's own (shared-store R23): never the store nor a work volume.
    COUNTERS    ?= $(TESTDIR)/counters
    # Where the test programs are built. It persists between runs, so only
    # what changed recompiles; the gate and the audit's Mull builds each pass
    # their own, as they differ in compiler.
    TEST_OBJ    ?= $(OBJ)/tests/gate
    export COVERAGE_FILE := $(TESTDIR)/coverage

    # Where each bundle's source folder is. The kind map lists a `<kind>/<id>`
    # line for each folder under src/ (ADR 0015), and src_dir gives an id's
    # folder or stops make for an id the map lacks. No other line spells a
    # bundle's folder (source-layout R8).
    KIND_MAP_FILE := config/kind-map.txt
    KIND_MAP      := $(shell cat $(KIND_MAP_FILE))
    src_dir        = src/$(or $(filter %/$(1),$(KIND_MAP)),$(error $(1) is not in $(KIND_MAP_FILE)))
    # Source globs leave out the tests in a bundle's tests/ folder, so no test
    # code is compiled into a shipped program (R10).
    src_wildcard   = $(foreach f,$(wildcard $(1)),$(if $(findstring /tests/,$(f)),,$(f)))

    # Build-wide constants. They reach the init's C as -D macros and the build
    # scripts as arguments, so nothing else spells them.
    BOOT_CMDLINE  := $(shell cat config/boot.cmdline)
    EDITION       := $(patsubst solibre.edition=%,%, \
        $(lastword $(filter solibre.edition=%,$(BOOT_CMDLINE))))
    INIT_BUNDLE   := org.solibre.init
    INIT_SRC_DIR  := $(call src_dir,$(INIT_BUNDLE))
    INIT_COMMAND  := init
    INIT_FILES    := $(INIT_COMMAND):0755 manifest.kdl:0644
    MAIN_PARTNAME := solibre-main
    BOOT_PARTNAME := solibre-boot

    # The console shell's bundles (the folder names under src/), the files the
    # shell is started from, and the bundles on its PATH, in order.
    MUSL_BUNDLE        := org.libc.musl
    BASH_BUNDLE        := org.gnu.bash
    TOYBOX_BUNDLE      := net.landley.toybox
    MUSL_SRC_DIR       := $(call src_dir,$(MUSL_BUNDLE))
    BASH_SRC_DIR       := $(call src_dir,$(BASH_BUNDLE))
    TOYBOX_SRC_DIR     := $(call src_dir,$(TOYBOX_BUNDLE))
    BASH_COMMAND       := bash
    BASH_PROFILE       := profile
    BASH_TERMCAP       := termcap
    SHELL_PATH_BUNDLES := $(BASH_BUNDLE) $(TOYBOX_BUNDLE)

    # The sandbox helper's bundle and its sources.
    SANDBOX_BUNDLE        := org.solibre.sandbox
    SANDBOX_SRC_DIR       := $(call src_dir,$(SANDBOX_BUNDLE))
    SANDBOX_CHECK_COMMAND := sandbox-check
    SANDBOX_FILES         := $(SANDBOX_CHECK_COMMAND):0755 manifest.kdl:0644

    # The GUI toolchain's bundles (gui-toolchain): the C++ runtime and the
    # vendored text and input libraries.
    LIBCXX_BUNDLE     := org.llvm.libcxx
    FREETYPE_BUNDLE   := org.freetype
    HARFBUZZ_BUNDLE   := io.github.harfbuzz
    LIBEVDEV_BUNDLE   := org.freedesktop.libevdev
    MTDEV_BUNDLE      := org.bitmath.mtdev
    LIBUNIBREAK_BUNDLE := io.github.adah1972.libunibreak
    SHEENBIDI_BUNDLE  := io.github.tehreer.sheenbidi
    XKBCOMMON_BUNDLE  := org.xkbcommon
    LIBINPUT_BUNDLE   := org.freedesktop.libinput
    XKBDATA_PACKAGE   := org.freedesktop.xkeyboard-config
    UDEV_BUNDLE       := org.solibre.udev
    GUICHECK_BUNDLE   := org.solibre.gui-check
    KDL_BUNDLE        := org.solibre.kdl
    DISPLAY_BUNDLE    := org.solibre.display
    TOOLKIT_BUNDLE    := org.solibre.toolkit
    FILE_OPERATIONS_BUNDLE := org.solibre.file-operations
    FILE_CHOOSER_BUNDLE := org.solibre.file-chooser
    MEMORY_BUNDLE     := org.solibre.memory
    UNDO_BUNDLE       := org.solibre.undo
    APP_FRAMEWORK_BUNDLE := org.solibre.app-framework
    ICONS_BUNDLE := org.solibre.icons
    DEMO_BUNDLE       := org.solibre.demo
    DESKTOP_BUNDLE    := org.solibre.desktop
    FILES_BUNDLE      := org.solibre.files
    TEXT_EDITOR_BUNDLE := org.solibre.text-editor
    SPREADSHEET_BUNDLE := org.solibre.spreadsheet
    SYSTEM_SETTINGS_BUNDLE := org.solibre.system-settings
    SERVICE_KIT_BUNDLE := org.solibre.service-kit
    CONFIG_BUNDLE     := org.solibre.config
    PINNED_PLACES_BUNDLE := org.solibre.pinned-places
    # The fonts' bundles, which the font fragments' lists belong to.
    INTER_FONT_BUNDLE    := me.rsms.inter
    NOTOSANS_FONT_BUNDLE := io.github.notofonts.noto-sans
    EMOJI_FONT_BUNDLE    := com.google.noto-color-emoji
    MONO_FONT_BUNDLE     := com.jetbrains.mono
    # Each bundle's folder, which every path into a bundle starts from.
    LIBCXX_SRC_DIR     := $(call src_dir,$(LIBCXX_BUNDLE))
    FREETYPE_SRC_DIR   := $(call src_dir,$(FREETYPE_BUNDLE))
    HARFBUZZ_SRC_DIR   := $(call src_dir,$(HARFBUZZ_BUNDLE))
    LIBEVDEV_SRC_DIR   := $(call src_dir,$(LIBEVDEV_BUNDLE))
    MTDEV_SRC_DIR      := $(call src_dir,$(MTDEV_BUNDLE))
    LIBUNIBREAK_SRC_DIR := $(call src_dir,$(LIBUNIBREAK_BUNDLE))
    SHEENBIDI_SRC_DIR  := $(call src_dir,$(SHEENBIDI_BUNDLE))
    XKBCOMMON_SRC_DIR  := $(call src_dir,$(XKBCOMMON_BUNDLE))
    LIBINPUT_SRC_DIR   := $(call src_dir,$(LIBINPUT_BUNDLE))
    UDEV_SRC_DIR       := $(call src_dir,$(UDEV_BUNDLE))
    GUICHECK_SRC_DIR   := $(call src_dir,$(GUICHECK_BUNDLE))
    KDL_SRC_DIR        := $(call src_dir,$(KDL_BUNDLE))
    DISPLAY_SRC_DIR    := $(call src_dir,$(DISPLAY_BUNDLE))
    TOOLKIT_SRC_DIR    := $(call src_dir,$(TOOLKIT_BUNDLE))
    FILE_OPERATIONS_SRC_DIR := $(call src_dir,$(FILE_OPERATIONS_BUNDLE))
    FILE_CHOOSER_SRC_DIR := $(call src_dir,$(FILE_CHOOSER_BUNDLE))
    MEMORY_SRC_DIR     := $(call src_dir,$(MEMORY_BUNDLE))
    UNDO_SRC_DIR       := $(call src_dir,$(UNDO_BUNDLE))
    APP_FRAMEWORK_SRC_DIR := $(call src_dir,$(APP_FRAMEWORK_BUNDLE))
    # What every bundle that names a library's entry points compiles with: the
    # entry-point headers alone (file-libraries R21).
    FILE_OPERATIONS_INCLUDES := -I$(FILE_OPERATIONS_SRC_DIR)/include
    FILE_CHOOSER_INCLUDES := -I$(FILE_CHOOSER_SRC_DIR)/include
    # The memory library is header-only: its entry headers are all of it
    # (app-framework R31).
    MEMORY_INCLUDES := -I$(MEMORY_SRC_DIR)/include
    # The undo library's entry headers, which name the memory library's: a
    # bundle that names the one adds both (app-framework R1, R3).
    UNDO_INCLUDES := -I$(UNDO_SRC_DIR)/include
    # The app framework's entry headers, which name the toolkit's, undo's,
    # memory's and the file libraries': a bundle that names it adds those too
    # (app-framework R7).
    APP_FRAMEWORK_INCLUDES := -I$(APP_FRAMEWORK_SRC_DIR)/include
    ICONS_SRC_DIR := $(call src_dir,$(ICONS_BUNDLE))
    DEMO_SRC_DIR       := $(call src_dir,$(DEMO_BUNDLE))
    DESKTOP_SRC_DIR    := $(call src_dir,$(DESKTOP_BUNDLE))
    FILES_SRC_DIR      := $(call src_dir,$(FILES_BUNDLE))
    TEXT_EDITOR_SRC_DIR := $(call src_dir,$(TEXT_EDITOR_BUNDLE))
    SPREADSHEET_SRC_DIR := $(call src_dir,$(SPREADSHEET_BUNDLE))
    SYSTEM_SETTINGS_SRC_DIR := $(call src_dir,$(SYSTEM_SETTINGS_BUNDLE))
    SERVICE_KIT_SRC_DIR := $(call src_dir,$(SERVICE_KIT_BUNDLE))
    CONFIG_SRC_DIR     := $(call src_dir,$(CONFIG_BUNDLE))
    PINNED_PLACES_SRC_DIR := $(call src_dir,$(PINNED_PLACES_BUNDLE))
    # The include folders of Files' program and of every test kind of Files,
    # in the one order (file-libraries R19): Files' own first, then the
    # toolkit's and the two libraries' entry points, then what its edge names.
    FILES_INCLUDES := -I$(FILES_SRC_DIR) -I$(TOOLKIT_SRC_DIR)/include \
        $(MEMORY_INCLUDES) $(FILE_OPERATIONS_INCLUDES) \
        $(FILE_CHOOSER_INCLUDES) \
        -I$(CONFIG_SRC_DIR) -I$(SERVICE_KIT_SRC_DIR) -I$(KDL_SRC_DIR) \
        -I$(PINNED_PLACES_SRC_DIR) $(UNDO_INCLUDES)
    INTER_FONT_SRC_DIR    := $(call src_dir,$(INTER_FONT_BUNDLE))
    NOTOSANS_FONT_SRC_DIR := $(call src_dir,$(NOTOSANS_FONT_BUNDLE))
    EMOJI_FONT_SRC_DIR    := $(call src_dir,$(EMOJI_FONT_BUNDLE))
    MONO_FONT_SRC_DIR     := $(call src_dir,$(MONO_FONT_BUNDLE))
    # The built-in user's name (desktop R3), which init and Files are built with.
    BUILT_IN_USER     := user
    # The protocol codecs (scene-workers R2): one stamp per schema, and the
    # header and source it makes, in the folder the programs include them from.
    PROTOGEN_SRC := $(wildcard tools/protogen/*.py) $(KDLNODES_SRC)
    PROTOGEN_OUT := $(OBJ)/protogen
    PROTOGEN_DIR := $(PROTOGEN_OUT)/protocol
    PROTOCOLS    := $(patsubst $(DISPLAY_SRC_DIR)/protocol/%.kdl,%,\
        $(wildcard $(DISPLAY_SRC_DIR)/protocol/*.kdl))
    # The pinned-places service's schema, whose codec goes in its own namespace
    # (pinned-folders R18).
    PINNED_PLACES_PROTOCOLS := $(patsubst $(PINNED_PLACES_SRC_DIR)/protocol/%.kdl,%,\
        $(wildcard $(PINNED_PLACES_SRC_DIR)/protocol/*.kdl))
    PROTOGEN_HEADERS := $(addprefix $(PROTOGEN_DIR)/,$(addsuffix .h,$(PROTOCOLS) \
        $(PINNED_PLACES_PROTOCOLS)))
    PROTOGEN_TEST_SCHEMA := $(DISPLAY_SRC_DIR)/tests/protocol/all-types.kdl
    PROTOGEN_TEST_HEADER := $(PROTOGEN_DIR)/all_types.h
    CONFIG_SERVICE_COMMAND := config-service
    CONFIG_PROBE_COMMAND := config-probe
    PINNED_PLACES_SERVICE_COMMAND := pinned-places-service
    PINNED_PLACES_PROBE_COMMAND := pinned-places-probe
    ACCOUNTS_BUNDLE   := org.solibre.accounts
    DEVICE_HELPER_COMMAND := device-helper
    PROCESS_HELPER_COMMAND := process-helper
    DISPLAY_CORE_COMMAND := display-core
    DISPLAY_WORKER_COMMAND := display-worker
    TEST_CLIENT_COMMAND := test-client

    # What compiling the init needs besides its warnings: the generated header
    # and the build-wide constants.
    # Deferred: the shell's PATH list needs the paths fragment, included below.
    INIT_CPPFLAGS = -D_DEFAULT_SOURCE -I$(OBJ)/include \
                     -DSOLIBRE_INIT_BUNDLE='"$(INIT_BUNDLE)"' \
                     -DSOLIBRE_INIT_COMMAND='"$(INIT_COMMAND)"' \
                     -DSOLIBRE_MAIN_PARTNAME='"$(MAIN_PARTNAME)"' \
                     -DSOLIBRE_BOOT_PARTNAME='"$(BOOT_PARTNAME)"' \
                     -DSOLIBRE_BASH_BUNDLE='"$(BASH_BUNDLE)"' \
                     -DSOLIBRE_BASH_COMMAND='"$(BASH_COMMAND)"' \
                     -DSOLIBRE_BASH_PROFILE='"$(BASH_PROFILE)"' \
                     -DSOLIBRE_DISPLAY_BUNDLE='"$(DISPLAY_BUNDLE)"' \
                     -DSOLIBRE_DEVICE_HELPER_COMMAND='"$(DEVICE_HELPER_COMMAND)"' \
                     -DSOLIBRE_PROCESS_HELPER_COMMAND='"$(PROCESS_HELPER_COMMAND)"' \
                     -DSOLIBRE_DISPLAY_CORE_COMMAND='"$(DISPLAY_CORE_COMMAND)"' \
                     -DSOLIBRE_BUILT_IN_USER='"$(BUILT_IN_USER)"' \
                     -DSOLIBRE_CONFIG_BUNDLE='"$(CONFIG_BUNDLE)"' \
                     -DSOLIBRE_CONFIG_SERVICE_COMMAND='"$(CONFIG_SERVICE_COMMAND)"' \
                     -DSOLIBRE_PINNED_PLACES_BUNDLE='"$(PINNED_PLACES_BUNDLE)"' \
                     -DSOLIBRE_PINNED_PLACES_SERVICE_COMMAND='"$(PINNED_PLACES_SERVICE_COMMAND)"' \
                     -DSOLIBRE_SHELL_PATH_BUNDLES='$(SHELL_PATH_INIT_LIST)'

    # The flags in a file, so that editing a constant recompiles every object
    # (the -D macros are not dependencies make can see).
    INIT_FLAGS_FILE := $(OBJ)/init-flags

    $(INIT_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(INIT_CPPFLAGS))
	$(INSTALL_NEW)

    # The init is cross-compiled to static x86_64 programs.
    INIT_CC = $(CC) $(CFLAGS) -O2 $(INIT_CPPFLAGS)

    # The init's C tests are built natively under the sanitizers. The core is
    # portable C with no I/O, so each module has its own binary, from
    # core/test_<module>.c and the core. The steps are tested against
    # fake sys/ edges, one binary per test file.
    INIT_TESTS     := $(INIT_SRC_DIR)/tests
    CORE_TEST_SRCS := $(wildcard $(INIT_TESTS)/core/test_*.c)
    CORE_TESTS     := $(patsubst $(INIT_TESTS)/core/test_%.c,%,$(CORE_TEST_SRCS))
    STEP_TESTS     := $(patsubst $(INIT_TESTS)/steps/test_%.c,%, \
        $(wildcard $(INIT_TESTS)/steps/test_*.c))
    SYS_TESTS      := $(patsubst $(INIT_TESTS)/sys/test_%.c,%, \
        $(wildcard $(INIT_TESTS)/sys/test_*.c))
    SANDBOX_TESTS  := $(SANDBOX_SRC_DIR)/tests
    SANDBOX_TEST_PROGRAMS := $(patsubst $(SANDBOX_TESTS)/%.c,sandbox-%, \
        $(wildcard $(SANDBOX_TESTS)/*/test_*.c))
    SUPPORT_HEADERS := $(wildcard tests/support/*.h)
    INIT_HEADERS   := $(call src_wildcard,$(INIT_SRC_DIR)/*/*.h) \
        $(wildcard $(INIT_TESTS)/*.h $(INIT_TESTS)/*/*.h) $(SUPPORT_HEADERS)
    # The helper's headers and its tests' are a list of their own, so a change
    # to one bundle's recompiles none of the other's tests.
    SANDBOX_HEADERS := $(wildcard $(SANDBOX_SRC_DIR)/*.h) \
        $(call src_wildcard,$(SANDBOX_SRC_DIR)/*/*.h) \
        $(wildcard $(SANDBOX_TESTS)/*.h $(SANDBOX_TESTS)/*/*.h)
    TEST_CFLAGS    := -std=c99 -Wall -Wextra -Werror -g --coverage \
                      -fsanitize=address,undefined -fno-sanitize-recover=undefined

    # Our libudev's, gui-check's and the KDL parser's C++ test programs (R46). A program of kind
    # <bundle>-<layer> is <bundle>/tests/<layer>/test_<name>.cc, linked with
    # the .cc files of that layer and of the layers below it, so a layer's
    # tests never see the layers above it.
    CXX_LAYERS_udev-core      := core
    CXX_LAYERS_udev-sys       := core sys
    CXX_LAYERS_udev-device    := core sys device
    CXX_LAYERS_udev-api       := core sys device api
    CXX_LAYERS_gui-check-core := core
    CXX_LAYERS_kdl-core       := core
    CXX_LAYERS_kit            := kit
    CXX_LAYERS_config-core    := core
    CXX_LAYERS_config-file    := core file
    CXX_LAYERS_config-sys     := core sys
    CXX_LAYERS_config-probe   := core file probe/core
    CXX_LAYERS_config-service-core := core file service/core
    CXX_LAYERS_config-service-sys := core file service/core service/sys
    CXX_LAYERS_config-integration := core file sys service/core service/sys \
        probe/core probe/sys integration
    CXX_LAYERS_pinned-places-core := core
    CXX_LAYERS_pinned-places-sys := core sys
    # The file-chooser adapter over the library, tested from
    # <bundle>/tests/file_chooser/ (file-libraries R11).
    CXX_LAYERS_pinned-places-file-chooser := core sys file_chooser
    CXX_LAYERS_pinned-places-service-core := core service/core
    CXX_LAYERS_pinned-places-probe := core probe/core
    CXX_LAYERS_pinned-places-integration := core sys service/core service/sys \
        integration
    # The service's sandbox rules entered for real in a child (R20), so a build
    # without the sanitizers, as the device helper's sandboxed kind: the
    # rules' file and the service kit's are linked alongside, and no layer of
    # the service is.
    CXX_LAYERS_pinned-places-sandboxed := sandboxed
    CXX_TESTS_pinned-places-sandboxed := $(PINNED_PLACES_SRC_DIR)/tests/sandboxed
    CXX_LAYERS_display-shared := shared
    CXX_LAYERS_display-protocol := shared protocol
    # The code both helpers run the same way (seat-helper-split): its tests link
    # no helper's own layers, and take the bundle's folder alone.
    CXX_LAYERS_helper-common-core := shared helper-common/core
    CXX_LAYERS_helper-common-sys  := shared helper-common/core helper-common/sys
    # The device helper's own layers sit above helper-common's, which they name
    # as helper-common/<layer>/<file>.h from the bundle's folder, and its core
    # names its own files as core/<file>.h from the helper's folder.
    CXX_LAYERS_device-helper-core := shared helper-common/core device-helper/core
    CXX_LAYERS_device-helper-sys  := shared helper-common/core helper-common/sys \
        device-helper/core device-helper/sys
    # Its folder test makes the runtime folder with the table's own owners, as
    # uid 0 (the audit's `device folder tests` step holds only CAP_CHOWN), so it
    # sits apart from the sys tests that the layer names.
    CXX_LAYERS_device-helper-folder := $(CXX_LAYERS_device-helper-sys)
    CXX_TESTS_device-helper-folder := $(DISPLAY_SRC_DIR)/tests/device-helper/folder
    # Its sandboxed session: the same layers, with tests of their own that enter
    # the real sandbox, so a build without the sanitizers (their runtimes make
    # calls the list does not hold).
    CXX_LAYERS_device-helper-sandboxed := $(CXX_LAYERS_device-helper-sys)
    CXX_TESTS_device-helper-sandboxed := $(DISPLAY_SRC_DIR)/tests/device-helper/sandboxed
    # The process helper's own layers, as the device helper's: its core names
    # its files as core/<file>.h from the helper's folder.
    CXX_LAYERS_process-helper-core := shared helper-common/core process-helper/core
    CXX_LAYERS_process-helper-sys  := shared helper-common/core helper-common/sys \
        process-helper/core process-helper/sys
    # Its programs start real processes, so they sit apart from the sys tests
    # that the layer names: the audit runs them as an unprivileged user.
    CXX_LAYERS_process-helper-process := $(CXX_LAYERS_process-helper-sys)
    CXX_TESTS_process-helper-process := $(DISPLAY_SRC_DIR)/tests/process-helper/process
    # The drawing, text and render layers are the bundle's, shared by the
    # programs; the display core's own layers sit above them. Its renderer test
    # draws the card, so it also links the core's pure layer, listed first so
    # that the render folder is the one the test is named for.
    CXX_LAYERS_display-drawing := drawing
    CXX_LAYERS_display-core   := drawing display-core/core
    CXX_LAYERS_display-text   := drawing text
    CXX_LAYERS_display-sys    := drawing display-core/core display-core/sys
    CXX_LAYERS_display-render := display-core/core drawing text render
    # The speed programs' shared header has a test of its own, in
    # <bundle>/tests/speed/ beside the programs, which have no layers
    # (steadier-speed-checks R8). The programs' *_speed.cc names are not
    # test_*.cc, so they stay out of the test programs.
    CXX_LAYERS_display-speed  :=
    CXX_TESTS_display-speed   := $(DISPLAY_SRC_DIR)/tests/speed
    # The worker's pure layer, which reads the generated codecs of its two
    # interfaces and the drawing types.
    CXX_LAYERS_worker-core    := shared drawing scene display-worker/core
    # The worker's drawing against reference images: its core, the renderer and
    # the text layer, and the test client's pure layer, which makes the window.
    # display-worker/render is the folder its tests are in and holds no source.
    CXX_LAYERS_worker-render  := shared drawing scene text render test-client/core \
        display-worker/core display-worker/render
    # The worker's system layer: the allow-list, the sandbox and the edges. It
    # includes the sandbox bundle's header.
    CXX_LAYERS_worker-sys     := shared drawing scene text render display-worker/core \
        display-worker/sys
    # The test client's pure layer reads only the app interface's codec.
    # The worker's sandboxed session: the same layers, with tests of their own
    # that enter the real allow-list, so a build without the sanitizers (their
    # runtimes make calls the list does not hold).
    CXX_LAYERS_worker-sandboxed := $(CXX_LAYERS_worker-sys)
    # The Unicode edge over the native libunibreak and SheenBidi, with
    # HarfBuzz to check the scripts it gives.
    CXX_LAYERS_worker-text    := $(CXX_LAYERS_worker-sys)
    CXX_TESTS_worker-text     := $(DISPLAY_SRC_DIR)/tests/display-worker/text
    CXX_TESTS_worker-sandboxed := $(DISPLAY_SRC_DIR)/tests/display-worker/sandboxed
    CXX_UNSANITIZED_KINDS := worker-sandboxed device-helper-sandboxed pinned-places-sandboxed
    CXX_LAYERS_test-client-core := shared test-client/core
    # The scene's pure rules, which read the app interface's generated codec.
    CXX_LAYERS_scene-rules    := shared scene
    # The toolkit's pure layer and its edge. Both read the scene's rules, the
    # shared transport and sealed memory and the app codec, which are the
    # display bundle's, so each kind links them as files of another bundle.
    CXX_LAYERS_toolkit-core   := core
    CXX_LAYERS_toolkit-sys    := core sys
    # The public classes are tested over the whole of the library's sources.
    CXX_LAYERS_toolkit-api    := core sys api
    # Its tests with the worker's real code beside it (toolkit-parts): the one
    # place a test names both the toolkit's and the worker's own headers.
    CXX_LAYERS_toolkit-worker := integration
    CXX_TESTS_toolkit-worker  := $(TOOLKIT_SRC_DIR)/tests/integration
    # The demo's pure layer, and its window over the toolkit's own sources and a
    # fake platform.
    CXX_LAYERS_demo-core      := core
    CXX_LAYERS_demo-render    := core
    CXX_TESTS_demo-render     := $(DEMO_SRC_DIR)/tests/render
    # The desktop's pure layer: its state and the models its views draw.
    CXX_LAYERS_desktop-core   := core
    # Its views over the toolkit and the whole worker, as the demo's window.
    CXX_LAYERS_desktop-render := core
    # Files' pure layer.
    CXX_LAYERS_files-core     := core
    # The file-operations library's pure layer, and its system edge over it,
    # tested from <bundle>/tests/core/ and tests/sys/ (file-libraries R28).
    CXX_LAYERS_file-operations-core := core
    CXX_LAYERS_file-operations-sys  := sys core
    CXX_TESTS_file-operations-sys   := $(FILE_OPERATIONS_SRC_DIR)/tests/sys
    # The file-chooser library's pure layer, tested from <bundle>/tests/core/.
    CXX_LAYERS_file-chooser-core    := core
    # The memory library has no layers: it is header-only, and its test sits in
    # <bundle>/tests/ (app-framework R31).
    CXX_LAYERS_memory               :=
    CXX_TESTS_memory                := $(MEMORY_SRC_DIR)/tests
    CXX_INCLUDES_memory             := $(MEMORY_INCLUDES)
    # The undo library's pure core, and its public classes over it, tested from
    # <bundle>/tests/core/ and tests/api/ (app-framework R2, R28).
    CXX_LAYERS_undo-core            := core
    CXX_LAYERS_undo-api             := core api
    CXX_INCLUDES_undo-core          := -I$(UNDO_SRC_DIR) $(UNDO_INCLUDES) \
        $(MEMORY_INCLUDES)
    CXX_INCLUDES_undo-api           := $(CXX_INCLUDES_undo-core)
    # The app framework's pure core, its system edge over it, and its public
    # classes over both, tested from <bundle>/tests/core/, tests/sys/ and
    # tests/api/ (app-framework R8, R28). Their includes and files come with
    # the render kinds', below.
    CXX_LAYERS_app-framework-core   := core
    CXX_LAYERS_app-framework-sys    := core sys
    CXX_LAYERS_app-framework-api    := core sys api
    # Its views over the toolkit and the whole worker, as Files' (core and
    # views, tested from <bundle>/tests/render/).
    CXX_LAYERS_file-chooser-render  := core views
    CXX_TESTS_file-chooser-render   := $(FILE_CHOOSER_SRC_DIR)/tests/render
    # Files' system layer, over its pure layer: its file system, its Trash's
    # records and its remembered windows, tested from <bundle>/tests/sys/.
    CXX_LAYERS_files-sys      := sys core
    CXX_TESTS_files-sys       := $(FILES_SRC_DIR)/tests/sys
    # Its views over the toolkit and the whole worker, as the desktop's.
    CXX_LAYERS_files-render   := core
    # Text Editor's pure layer: its documents' text and line endings.
    CXX_LAYERS_text-editor-core := core
    # Spreadsheet's pure core: the sheet, formulas and CSV.
    CXX_LAYERS_spreadsheet-core := core
    CXX_INCLUDES_spreadsheet-core := -I$(TOOLKIT_SRC_DIR)/include \
        $(MEMORY_INCLUDES)
    # Its views over the toolkit and the whole worker, as Text Editor's, and
    # the one test that runs the worker's grid against its session.
    CXX_LAYERS_spreadsheet-render := core
    CXX_LAYERS_spreadsheet-grid-loop := core
    CXX_TESTS_spreadsheet-render := $(SPREADSHEET_SRC_DIR)/tests/render
    CXX_TESTS_spreadsheet-grid-loop := $(SPREADSHEET_SRC_DIR)/tests/grid-loop
    CXX_TESTS_desktop-render  := $(DESKTOP_SRC_DIR)/tests/render
    CXX_TESTS_files-render    := $(FILES_SRC_DIR)/tests/render
    # Its system layer: the connection to the worker and the console.
    CXX_LAYERS_test-client-sys  := shared test-client/core test-client/sys
    CXX_BUNDLE_udev-core      := $(UDEV_BUNDLE)
    CXX_BUNDLE_udev-sys       := $(UDEV_BUNDLE)
    CXX_BUNDLE_udev-device    := $(UDEV_BUNDLE)
    CXX_BUNDLE_udev-api       := $(UDEV_BUNDLE)
    CXX_BUNDLE_gui-check-core := $(GUICHECK_BUNDLE)
    CXX_BUNDLE_kdl-core       := $(KDL_BUNDLE)
    CXX_BUNDLE_kit            := $(SERVICE_KIT_BUNDLE)
    CXX_BUNDLE_config-core    := $(CONFIG_BUNDLE)
    CXX_BUNDLE_config-file    := $(CONFIG_BUNDLE)
    CXX_BUNDLE_config-sys     := $(CONFIG_BUNDLE)
    CXX_BUNDLE_config-probe   := $(CONFIG_BUNDLE)
    CXX_BUNDLE_config-service-core := $(CONFIG_BUNDLE)
    CXX_BUNDLE_config-service-sys := $(CONFIG_BUNDLE)
    CXX_BUNDLE_config-integration := $(CONFIG_BUNDLE)
    CXX_BUNDLE_pinned-places-core := $(PINNED_PLACES_BUNDLE)
    CXX_BUNDLE_pinned-places-sys := $(PINNED_PLACES_BUNDLE)
    CXX_BUNDLE_pinned-places-file-chooser := $(PINNED_PLACES_BUNDLE)
    CXX_BUNDLE_pinned-places-service-core := $(PINNED_PLACES_BUNDLE)
    CXX_BUNDLE_pinned-places-probe := $(PINNED_PLACES_BUNDLE)
    CXX_BUNDLE_pinned-places-integration := $(PINNED_PLACES_BUNDLE)
    CXX_BUNDLE_pinned-places-sandboxed := $(PINNED_PLACES_BUNDLE)
    CXX_BUNDLE_display-shared := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_display-protocol := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_helper-common-core := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_helper-common-sys  := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_device-helper-core := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_device-helper-sys  := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_device-helper-folder := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_device-helper-sandboxed := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_process-helper-core := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_process-helper-sys  := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_process-helper-process := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_display-drawing := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_display-core   := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_display-text   := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_display-sys    := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_display-render := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_display-speed  := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_worker-core    := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_scene-rules    := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_toolkit-core   := $(TOOLKIT_BUNDLE)
    CXX_BUNDLE_toolkit-worker := $(TOOLKIT_BUNDLE)
    CXX_BUNDLE_toolkit-sys    := $(TOOLKIT_BUNDLE)
    CXX_BUNDLE_toolkit-api    := $(TOOLKIT_BUNDLE)
    CXX_BUNDLE_demo-core      := $(DEMO_BUNDLE)
    CXX_BUNDLE_demo-render    := $(DEMO_BUNDLE)
    CXX_BUNDLE_desktop-core   := $(DESKTOP_BUNDLE)
    CXX_BUNDLE_desktop-render := $(DESKTOP_BUNDLE)
    CXX_BUNDLE_file-operations-core := $(FILE_OPERATIONS_BUNDLE)
    CXX_BUNDLE_file-operations-sys := $(FILE_OPERATIONS_BUNDLE)
    CXX_BUNDLE_file-chooser-core := $(FILE_CHOOSER_BUNDLE)
    CXX_BUNDLE_file-chooser-render := $(FILE_CHOOSER_BUNDLE)
    CXX_BUNDLE_memory := $(MEMORY_BUNDLE)
    CXX_BUNDLE_undo-core := $(UNDO_BUNDLE)
    CXX_BUNDLE_undo-api := $(UNDO_BUNDLE)
    CXX_BUNDLE_app-framework-core := $(APP_FRAMEWORK_BUNDLE)
    CXX_BUNDLE_app-framework-sys := $(APP_FRAMEWORK_BUNDLE)
    CXX_BUNDLE_app-framework-api := $(APP_FRAMEWORK_BUNDLE)
    CXX_BUNDLE_files-core     := $(FILES_BUNDLE)
    CXX_BUNDLE_files-sys      := $(FILES_BUNDLE)
    CXX_BUNDLE_files-render   := $(FILES_BUNDLE)
    CXX_BUNDLE_text-editor-core := $(TEXT_EDITOR_BUNDLE)
    CXX_BUNDLE_text-editor-render := $(TEXT_EDITOR_BUNDLE)
    CXX_BUNDLE_spreadsheet-core := $(SPREADSHEET_BUNDLE)
    CXX_BUNDLE_spreadsheet-render := $(SPREADSHEET_BUNDLE)
    CXX_BUNDLE_spreadsheet-grid-loop := $(SPREADSHEET_BUNDLE)
    CXX_BUNDLE_system-settings := $(SYSTEM_SETTINGS_BUNDLE)
    CXX_BUNDLE_system-settings-render := $(SYSTEM_SETTINGS_BUNDLE)
    CXX_BUNDLE_worker-render  := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_worker-sys     := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_worker-sandboxed := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_worker-text    := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_test-client-core := $(DISPLAY_BUNDLE)
    CXX_BUNDLE_test-client-sys  := $(DISPLAY_BUNDLE)
    CXX_TEST_KINDS := udev-core udev-sys udev-device udev-api gui-check-core \
        kdl-core kit config-core config-file config-sys config-probe config-service-core config-service-sys config-integration display-shared display-protocol helper-common-core \
        helper-common-sys device-helper-core device-helper-sys \
        device-helper-folder device-helper-sandboxed process-helper-core \
        process-helper-sys process-helper-process \
        display-drawing display-core display-text display-sys display-render display-speed \
        worker-core worker-render worker-sys worker-text worker-sandboxed test-client-core \
        test-client-sys scene-rules toolkit-core toolkit-sys toolkit-api toolkit-worker \
        demo-core demo-render desktop-core desktop-render \
        file-operations-core file-operations-sys file-chooser-core \
        file-chooser-render memory undo-core undo-api \
        app-framework-core app-framework-sys app-framework-api \
        files-core files-sys files-render
    CXX_TEST_KINDS += pinned-places-core pinned-places-sys pinned-places-file-chooser \
        pinned-places-service-core \
        pinned-places-probe pinned-places-integration pinned-places-sandboxed
    CXX_TEST_KINDS += text-editor-core text-editor-render \
        spreadsheet-core spreadsheet-render spreadsheet-grid-loop \
        system-settings system-settings-render
    # A kind whose sources name their layers as <layer>/<file>.h also takes the
    # folder of its program, which those includes start from.
    CXX_INCLUDES_config-file  := -I$(KDL_SRC_DIR)
    # Files' system layer names its pure layer's files from Files' folder; it
    # opens the config library for the remembered windows.
    CXX_INCLUDES_files-sys    := $(FILES_INCLUDES) \
        -DSOLIBRE_CONFIG_BUNDLE='"$(CONFIG_BUNDLE)"'
    CXX_LIBS_files-sys        = $(FILE_CHOOSER_NATIVE_LIBS)
    CXX_DEPS_files-sys        = $(FILE_CHOOSER_NATIVE_DEPS)
    # The library's own kinds name its entry points and its private headers
    # from its folder; its edge also reads KDL and names the built-in user.
    CXX_INCLUDES_file-operations-core := -I$(FILE_OPERATIONS_SRC_DIR) \
        $(FILE_OPERATIONS_INCLUDES)
    CXX_INCLUDES_file-operations-sys := $(CXX_INCLUDES_file-operations-core) \
        -I$(KDL_SRC_DIR) -DSOLIBRE_BUILT_IN_USER='"$(BUILT_IN_USER)"'
    # The file-chooser's pure layer names file-operations' entry points and the
    # toolkit's modifiers header (adoption R4), and links its native archive.
    CXX_INCLUDES_file-chooser-core := -I$(FILE_CHOOSER_SRC_DIR) \
        $(FILE_CHOOSER_INCLUDES) $(FILE_OPERATIONS_INCLUDES) \
        -I$(TOOLKIT_SRC_DIR)/include $(MEMORY_INCLUDES)
    CXX_LIBS_file-chooser-core = $(FILE_OPERATIONS_NATIVE_LIBS)
    CXX_DEPS_file-chooser-core = $(FILE_OPERATIONS_NATIVE_STAMP)
    # Files' pure layer names the file-chooser library's entry headers, and
    # links its native archive.
    # Udev's sys layer holds its descriptors in the service kit's owned one.
    CXX_INCLUDES_udev-sys     := -I$(SERVICE_KIT_SRC_DIR)
    CXX_INCLUDES_udev-device  := $(CXX_INCLUDES_udev-sys)
    CXX_INCLUDES_udev-api     := $(CXX_INCLUDES_udev-sys)
    CXX_INCLUDES_files-core   := $(FILES_INCLUDES)
    CXX_LIBS_files-core       = $(FILE_CHOOSER_NATIVE_LIBS)
    CXX_DEPS_files-core       = $(FILE_CHOOSER_NATIVE_DEPS)
    # The library's sys layer names its service's socket from the bundle id, so
    # this variable holds a preprocessor define as well as include flags.
    CXX_INCLUDES_config-sys   := -I$(SERVICE_KIT_SRC_DIR) \
        -DSOLIBRE_CONFIG_BUNDLE='"$(CONFIG_BUNDLE)"'
    CXX_INCLUDES_device-helper-core := -I$(DISPLAY_SRC_DIR)/device-helper
    # They include the sandbox bundle's header, and link its archive. These
    # assignments are recursive (=) because SANDBOX_* is set further down.
    CXX_INCLUDES_device-helper-sys  = -I$(DISPLAY_SRC_DIR)/device-helper \
        -I$(SANDBOX_SRC_DIR)
    CXX_INCLUDES_device-helper-folder = $(CXX_INCLUDES_device-helper-sys)
    CXX_INCLUDES_device-helper-sandboxed = $(CXX_INCLUDES_device-helper-sys)
    CXX_INCLUDES_process-helper-core := -I$(DISPLAY_SRC_DIR)/process-helper
    CXX_INCLUDES_process-helper-sys  := -I$(DISPLAY_SRC_DIR)/process-helper
    CXX_INCLUDES_process-helper-process := -I$(DISPLAY_SRC_DIR)/process-helper
    CXX_INCLUDES_config-probe := -I$(KDL_SRC_DIR)
    CXX_INCLUDES_config-service-core := -I$(KDL_SRC_DIR)
    CXX_INCLUDES_config-service-sys := -I$(KDL_SRC_DIR) \
        -I$(SERVICE_KIT_SRC_DIR)
    CXX_INCLUDES_config-integration := $(CXX_INCLUDES_config-service-sys) \
        -DSOLIBRE_CONFIG_BUNDLE='"$(CONFIG_BUNDLE)"'
    CXX_INCLUDES_display-core := -I$(DISPLAY_SRC_DIR)/display-core \
        -I$(KDL_SRC_DIR) -I$(SERVICE_KIT_SRC_DIR)
    # The text and render kinds also read the native FreeType and HarfBuzz
    # (R56): their headers when they compile, their libraries and a runpath
    # to them when they link, and their stamps first. The libraries' folders
    # come from their own fragments, so these are read when a recipe runs.
    NATIVE_TEXT_INCLUDES = -isystem $(FREETYPE_NATIVE_PREFIX)/include/freetype2 \
        -isystem $(HARFBUZZ_NATIVE_PREFIX)/include/harfbuzz
    # The Unicode edge's native libraries, libunibreak and SheenBidi (R7): their
    # headers from the pinned sources, their archives and their stamps.
    NATIVE_UNICODE_INCLUDES = -isystem $(CURDIR)/$(LIBUNIBREAK_SRC)/src \
        -isystem $(CURDIR)/$(SHEENBIDI_SRC)/Headers
    NATIVE_UNICODE_LIBS = $(LIBUNIBREAK_NATIVE_LIB) $(SHEENBIDI_NATIVE_LIB)
    NATIVE_UNICODE_PINS = $(call pin_of,$(LIBUNIBREAK_SRC)) $(call pin_of,$(SHEENBIDI_SRC))
    CXX_DEPS_unicode = $(call stamped,libunibreak-native) $(call stamped,sheenbidi-native)
    NATIVE_TEXT_LIBS = -L$(FREETYPE_NATIVE_PREFIX)/lib -L$(HARFBUZZ_NATIVE_PREFIX)/lib \
        -lfreetype -lharfbuzz -Wl,-rpath,$(FREETYPE_NATIVE_PREFIX)/lib \
        -Wl,-rpath,$(HARFBUZZ_NATIVE_PREFIX)/lib
    # The core's edge on the config library, which it links (system-settings
    # R2): the library's folder, and its sys layer's socket name.
    CXX_INCLUDES_display-sys    := $(CXX_INCLUDES_display-core) \
        -I$(CONFIG_SRC_DIR) -DSOLIBRE_CONFIG_BUNDLE='"$(CONFIG_BUNDLE)"'
    CXX_INCLUDES_display-drawing := -I$(KDL_SRC_DIR)
    CXX_INCLUDES_worker-core    := -I$(DISPLAY_SRC_DIR)/display-worker \
        -I$(KDL_SRC_DIR)
    CXX_INCLUDES_worker-sys     = -I$(DISPLAY_SRC_DIR)/display-worker \
        -I$(KDL_SRC_DIR) -I$(SANDBOX_SRC_DIR) $(NATIVE_TEXT_INCLUDES) \
        $(NATIVE_UNICODE_INCLUDES)
    CXX_INCLUDES_worker-sandboxed = $(CXX_INCLUDES_worker-sys)
    CXX_INCLUDES_test-client-core := -I$(DISPLAY_SRC_DIR)/test-client
    CXX_INCLUDES_test-client-sys  := -I$(DISPLAY_SRC_DIR)/test-client
    # The text layer holds the Unicode edge, so each kind that compiles it names
    # libunibreak's and SheenBidi's headers and archives too.
    CXX_INCLUDES_worker-render  = -I$(DISPLAY_SRC_DIR)/display-worker \
        -I$(KDL_SRC_DIR) $(NATIVE_TEXT_INCLUDES) $(NATIVE_UNICODE_INCLUDES)
    CXX_INCLUDES_display-text   = -I$(KDL_SRC_DIR) $(NATIVE_TEXT_INCLUDES) \
        $(NATIVE_UNICODE_INCLUDES)
    CXX_INCLUDES_display-render = -I$(KDL_SRC_DIR) $(NATIVE_TEXT_INCLUDES) \
        $(NATIVE_UNICODE_INCLUDES)
    CXX_LIBS_display-text       = $(NATIVE_TEXT_LIBS) $(NATIVE_UNICODE_LIBS)
    CXX_LIBS_worker-render      = $(NATIVE_TEXT_LIBS) $(NATIVE_UNICODE_LIBS)
    CXX_LIBS_display-render     = $(NATIVE_TEXT_LIBS) $(NATIVE_UNICODE_LIBS)
    CXX_DEPS_display-text       = $(call stamped,freetype-native) $(call stamped,harfbuzz-native) \
        $(CXX_DEPS_unicode)
    CXX_DEPS_display-render     = $(CXX_DEPS_display-text)
    CXX_DEPS_worker-render      = $(CXX_DEPS_display-text)
    # Files of another bundle that a kind's programs link as well: the core
    # reads its files with the KDL parser.
    CXX_ALSO_KDL              := $(wildcard $(KDL_SRC_DIR)/core/*.cc)
    CXX_ALSO_config-file      := $(CXX_ALSO_KDL)
    CXX_ALSO_config-sys       := $(wildcard $(SERVICE_KIT_SRC_DIR)/kit/*.cc)
    CXX_ALSO_config-probe     := $(CXX_ALSO_KDL)
    CXX_ALSO_config-service-core := $(CXX_ALSO_KDL)
    CXX_ALSO_config-service-sys := $(CXX_ALSO_KDL) \
        $(wildcard $(SERVICE_KIT_SRC_DIR)/kit/*.cc)
    CXX_ALSO_config-integration := $(CXX_ALSO_config-service-sys)
    # The core's model checks a worker's `hello` with the generated worker
    # codec, which the shared transport comes with.
    CXX_ALSO_display-core     := $(CXX_ALSO_KDL) \
        $(wildcard $(DISPLAY_SRC_DIR)/shared/*.cc) $(PROTOGEN_DIR)/worker.cc \
        $(DISPLAY_SRC_DIR)/scene/menus.cc \
        $(DISPLAY_SRC_DIR)/scene/item_list.cc \
        $(DISPLAY_SRC_DIR)/scene/kept_messages.cc
    CXX_ALSO_display-protocol = $(PROTOGEN_DIR)/all_types.cc \
        $(addprefix $(PROTOGEN_DIR)/,$(addsuffix .cc,$(PROTOCOLS)))
    # The helper's tests and the core's system tests link the generated
    # codecs; the shared transport comes with each kind's shared layer.
    CXX_ALSO_pinned-places-core = $(PROTOGEN_DIR)/pins.cc
    # The library's edge names its service's socket from the bundle id, and
    # links the service kit's files and the generated codec.
    CXX_INCLUDES_pinned-places-sys := \
        -DSOLIBRE_PINNED_PLACES_BUNDLE='"$(PINNED_PLACES_BUNDLE)"'
    CXX_ALSO_pinned-places-sys = $(PROTOGEN_DIR)/pins.cc \
        $(wildcard $(SERVICE_KIT_SRC_DIR)/kit/*.cc)
    # The adapter implements the file-chooser library's pin port.
    CXX_INCLUDES_pinned-places-file-chooser := \
        $(CXX_INCLUDES_pinned-places-sys) $(FILE_CHOOSER_INCLUDES)
    CXX_ALSO_pinned-places-file-chooser = $(CXX_ALSO_pinned-places-sys)
    CXX_ALSO_pinned-places-service-core = $(PROTOGEN_DIR)/pins.cc
    CXX_ALSO_pinned-places-probe = $(PROTOGEN_DIR)/pins.cc
    # The service's loop runs against a stored list the test controls, so the
    # config library's files are not linked; its socket's folder comes from the
    # bundle id.
    CXX_INCLUDES_pinned-places-integration := \
        -DSOLIBRE_PINNED_PLACES_BUNDLE='"$(PINNED_PLACES_BUNDLE)"'
    # The sandbox rules name the config service's folder, and link the sandbox's
    # native archive, bound at the start so that no symbol is resolved after
    # the sandbox is entered.
    CXX_INCLUDES_pinned-places-sandboxed = -I$(SANDBOX_SRC_DIR) \
        -DSOLIBRE_PINNED_PLACES_BUNDLE='"$(PINNED_PLACES_BUNDLE)"' \
        -DSOLIBRE_CONFIG_BUNDLE='"$(CONFIG_BUNDLE)"'
    CXX_ALSO_pinned-places-sandboxed = \
        $(PINNED_PLACES_SRC_DIR)/service/sandbox_rules.cc \
        $(wildcard $(SERVICE_KIT_SRC_DIR)/kit/*.cc)
    CXX_LIBS_pinned-places-sandboxed = $(SANDBOX_NATIVE_LIB) -Wl,-z,now
    CXX_DEPS_pinned-places-sandboxed = $(SANDBOX_NATIVE_STAMP)
    CXX_ALSO_pinned-places-integration = $(PROTOGEN_DIR)/pins.cc \
        $(wildcard $(SERVICE_KIT_SRC_DIR)/kit/*.cc)
    CXX_ALSO_device-helper-core = $(PROTOGEN_DIR)/devices.cc
    CXX_ALSO_device-helper-sys  = $(PROTOGEN_DIR)/devices.cc
    CXX_ALSO_device-helper-folder = $(PROTOGEN_DIR)/devices.cc
    CXX_ALSO_device-helper-sandboxed = $(PROTOGEN_DIR)/devices.cc
    CXX_LIBS_device-helper-sys  = $(SANDBOX_NATIVE_LIB)
    CXX_LIBS_device-helper-folder = $(SANDBOX_NATIVE_LIB)
    # The sandboxed session binds every symbol at the start, so that nothing is
    # resolved after the sandbox is entered.
    CXX_LIBS_device-helper-sandboxed = $(SANDBOX_NATIVE_LIB) -Wl,-z,now
    CXX_DEPS_device-helper-sys  = $(SANDBOX_NATIVE_STAMP)
    CXX_DEPS_device-helper-folder = $(SANDBOX_NATIVE_STAMP)
    CXX_DEPS_device-helper-sandboxed = $(SANDBOX_NATIVE_STAMP)
    CXX_ALSO_process-helper-core = $(PROTOGEN_DIR)/processes.cc
    CXX_ALSO_process-helper-sys  = $(PROTOGEN_DIR)/processes.cc
    CXX_ALSO_process-helper-process = $(PROTOGEN_DIR)/processes.cc
    CXX_ALSO_display-sys      = $(CXX_ALSO_display-core) \
        $(PROTOGEN_DIR)/devices.cc $(PROTOGEN_DIR)/processes.cc \
        $(wildcard $(SERVICE_KIT_SRC_DIR)/kit/*.cc) \
        $(wildcard $(CONFIG_SRC_DIR)/core/*.cc $(CONFIG_SRC_DIR)/sys/*.cc)
    CXX_ALSO_file-operations-sys := $(CXX_ALSO_KDL)
    CXX_ALSO_files-sys        := $(CXX_ALSO_KDL) $(wildcard $(SERVICE_KIT_SRC_DIR)/kit/*.cc) \
        $(wildcard $(CONFIG_SRC_DIR)/core/*.cc $(CONFIG_SRC_DIR)/sys/*.cc)
    CXX_ALSO_display-drawing  := $(CXX_ALSO_KDL)
    CXX_ALSO_worker-core      = $(CXX_ALSO_KDL) \
        $(PROTOGEN_DIR)/app.cc $(PROTOGEN_DIR)/worker.cc
    CXX_ALSO_test-client-core = $(PROTOGEN_DIR)/app.cc
    CXX_ALSO_scene-rules      = $(PROTOGEN_DIR)/app.cc \
        $(DISPLAY_SRC_DIR)/drawing/geometry.cc
    # The toolkit's files name the display's headers as scene/<file>.h and
    # shared/<file>.h, from the display's folder, and its own as core/<file>.h
    # and solibre/toolkit/<file>.h, from its folder and its include/.
    CXX_INCLUDES_toolkit-core := -I$(DISPLAY_SRC_DIR) \
        -I$(TOOLKIT_SRC_DIR)/include $(MEMORY_INCLUDES) $(UNDO_INCLUDES)
    # The kinds that compile the toolkit's sys layer also compile the worker's
    # text layer, which `sys/text_fonts` makes its layout's fonts with
    # (file-tracking R44): FreeType, HarfBuzz, libunibreak and SheenBidi, the
    # theme's parser and the drawing's theme. Read when a recipe runs, as the
    # native prefixes are.
    CXX_INCLUDES_toolkit-sys   = $(CXX_INCLUDES_toolkit-core) \
        -I$(KDL_SRC_DIR) $(NATIVE_TEXT_INCLUDES) $(NATIVE_UNICODE_INCLUDES)
    CXX_INCLUDES_toolkit-api   = $(CXX_INCLUDES_toolkit-sys)
    # The toolkit's tests link the undo library's native archive (app-framework
    # R6), as every kind that compiles the toolkit's sources does.
    CXX_LIBS_toolkit-core     = $(UNDO_NATIVE_LIBS)
    CXX_DEPS_toolkit-core     = $(UNDO_NATIVE_STAMP)
    CXX_LIBS_toolkit-sys      = $(CXX_LIBS_toolkit-core) \
        $(NATIVE_TEXT_LIBS) $(NATIVE_UNICODE_LIBS)
    CXX_DEPS_toolkit-sys      = $(CXX_DEPS_toolkit-core) \
        $(CXX_DEPS_display-text) $(CXX_DEPS_unicode)
    CXX_LIBS_toolkit-api      = $(CXX_LIBS_toolkit-sys)
    CXX_DEPS_toolkit-api      = $(CXX_DEPS_toolkit-sys)
    CXX_ALSO_toolkit-core     = $(wildcard $(DISPLAY_SRC_DIR)/shared/*.cc \
        $(DISPLAY_SRC_DIR)/scene/*.cc) $(PROTOGEN_DIR)/app.cc \
        $(DISPLAY_SRC_DIR)/drawing/geometry.cc
    CXX_ALSO_toolkit-sys      = $(sort $(CXX_ALSO_toolkit-core) $(CXX_ALSO_KDL) \
        $(wildcard $(DISPLAY_SRC_DIR)/drawing/*.cc \
        $(DISPLAY_SRC_DIR)/text/*.cc))
    CXX_ALSO_toolkit-api      = $(CXX_ALSO_toolkit-sys)
    # The demo's tests also run the whole worker over the toolkit: the worker's
    # pure layer, its Unicode edge, the drawing and text layers over the native
    # libraries, and the worker's codec. The toolkit's folder comes before the
    # worker's, whose core/ and sys/ names it shares.
    CXX_INCLUDES_demo-render  = $(CXX_INCLUDES_toolkit-core) \
        -I$(TOOLKIT_SRC_DIR) -I$(DISPLAY_SRC_DIR)/display-worker \
        -I$(KDL_SRC_DIR) $(NATIVE_TEXT_INCLUDES) $(NATIVE_UNICODE_INCLUDES) \
        -I$(CONFIG_SRC_DIR) $(FILE_OPERATIONS_INCLUDES) $(FILE_CHOOSER_INCLUDES)
    # Sorted, which drops the drawing's geometry.cc that the toolkit's files and
    # the drawing's folder both name.
    CXX_ALSO_RENDER           = $(sort $(wildcard $(TOOLKIT_SRC_DIR)/core/*.cc \
        $(TOOLKIT_SRC_DIR)/api/*.cc $(TOOLKIT_SRC_DIR)/sys/*.cc) \
        $(CXX_ALSO_toolkit-core) $(CXX_ALSO_KDL) $(PROTOGEN_DIR)/worker.cc \
        $(wildcard $(DISPLAY_SRC_DIR)/display-worker/core/*.cc \
        $(DISPLAY_SRC_DIR)/drawing/*.cc $(DISPLAY_SRC_DIR)/text/*.cc \
        $(DISPLAY_SRC_DIR)/render/*.cc))
    # The toolkit-worker kind runs the toolkit's sources and the worker's pure
    # layer together, so its includes and files are those the demo's tests take
    # without the demo's own.
    CXX_INCLUDES_toolkit-worker = $(CXX_INCLUDES_demo-render)
    CXX_ALSO_toolkit-worker   = $(CXX_ALSO_RENDER)
    CXX_LIBS_toolkit-worker   = $(CXX_LIBS_demo-render)
    CXX_DEPS_toolkit-worker   = $(CXX_DEPS_demo-render)
    CXX_ALSO_demo-render      = $(DEMO_SRC_DIR)/demo_window.cc \
        $(wildcard $(DEMO_SRC_DIR)/pages/*.cc) $(DEMO_SRC_DIR)/run_demo.cc \
        $(CXX_ALSO_RENDER)
    CXX_LIBS_demo-render      = $(NATIVE_TEXT_LIBS) $(NATIVE_UNICODE_LIBS) \
        $(FILE_CHOOSER_NATIVE_LIBS) $(UNDO_NATIVE_LIBS)
    CXX_DEPS_demo-render      = $(CXX_DEPS_display-text) $(CXX_DEPS_unicode) \
        $(FILE_CHOOSER_NATIVE_DEPS) $(UNDO_NATIVE_STAMP)
    # The desktop's views, its run and its system layer, over the same.
    DESKTOP_VIEW_SOURCES      = $(addprefix $(DESKTOP_SRC_DIR)/,about_view.cc \
        bar_view.cc desktop_views.cc dock_view.cc menu_view.cc run_desktop.cc \
        view_support.cc) \
        $(wildcard $(DESKTOP_SRC_DIR)/sys/*.cc)
    # Its `desktop scale 2` case also draws Files' window, so it also links
    # Files' views and core, whose headers it names from Files' folder.
    CXX_INCLUDES_desktop-render = $(CXX_INCLUDES_demo-render) -I$(FILES_SRC_DIR) \
        -I$(CONFIG_SRC_DIR) $(FILE_OPERATIONS_INCLUDES) $(FILE_CHOOSER_INCLUDES)
    CXX_ALSO_desktop-render   = $(DESKTOP_VIEW_SOURCES) $(FILES_VIEW_SOURCES) \
        $(wildcard $(FILES_SRC_DIR)/core/*.cc) $(CXX_ALSO_RENDER) \
        $(SERVICE_KIT_SRC_DIR)/kit/edition.cc
    CXX_LIBS_desktop-render   = $(CXX_LIBS_demo-render) $(FILE_CHOOSER_NATIVE_LIBS)
    CXX_DEPS_desktop-render   = $(CXX_DEPS_demo-render) $(FILE_CHOOSER_NATIVE_DEPS)
    # The file-chooser library's views, over the same, with the toolkit's test
    # helpers its tests name, and file-operations' native archive. The library's
    # folder comes last: its views/ names are its own.
    CXX_INCLUDES_file-chooser-render = $(CXX_INCLUDES_demo-render) \
        -I$(TOOLKIT_SRC_DIR)/tests -I$(TOOLKIT_SRC_DIR)/tests/api \
        $(FILE_CHOOSER_INCLUDES) $(FILE_OPERATIONS_INCLUDES) \
        -I$(FILE_CHOOSER_SRC_DIR)
    CXX_ALSO_file-chooser-render = $(CXX_ALSO_RENDER)
    CXX_LIBS_file-chooser-render = $(CXX_LIBS_demo-render) \
        $(FILE_OPERATIONS_NATIVE_LIBS)
    CXX_DEPS_file-chooser-render = $(CXX_DEPS_demo-render) \
        $(FILE_OPERATIONS_NATIVE_STAMP)
    # The app framework's tests name the toolkit's test helpers, and the
    # library's folder comes first: its core/ and sys/ names are its own. Its
    # pure core and system edge need only the display's text check.
    CXX_INCLUDES_app-framework-core = -I$(APP_FRAMEWORK_SRC_DIR) \
        $(APP_FRAMEWORK_INCLUDES) -I$(TOOLKIT_SRC_DIR)/include \
        $(MEMORY_INCLUDES) $(UNDO_INCLUDES) -I$(DISPLAY_SRC_DIR) \
        -I$(SERVICE_KIT_SRC_DIR) -I$(KDL_SRC_DIR) $(FILE_OPERATIONS_INCLUDES) \
        -DSOLIBRE_BUILT_IN_USER='"$(BUILT_IN_USER)"'
    CXX_ALSO_app-framework-core = $(DISPLAY_SRC_DIR)/scene/text_check.cc \
        $(SERVICE_KIT_SRC_DIR)/kit/edition.cc $(CXX_ALSO_KDL)
    CXX_INCLUDES_app-framework-sys = $(CXX_INCLUDES_app-framework-core)
    CXX_ALSO_app-framework-sys = $(CXX_ALSO_app-framework-core)
    CXX_INCLUDES_app-framework-api = -I$(APP_FRAMEWORK_SRC_DIR) \
        $(APP_FRAMEWORK_INCLUDES) $(CXX_INCLUDES_demo-render) \
        -I$(TOOLKIT_SRC_DIR)/tests -I$(TOOLKIT_SRC_DIR)/tests/api \
        -I$(SERVICE_KIT_SRC_DIR) -I$(KDL_SRC_DIR) \
        -DSOLIBRE_BUILT_IN_USER='"$(BUILT_IN_USER)"'
    CXX_ALSO_app-framework-api = $(CXX_ALSO_RENDER) \
        $(SERVICE_KIT_SRC_DIR)/kit/edition.cc
    CXX_LIBS_app-framework-api = $(CXX_LIBS_demo-render)
    CXX_DEPS_app-framework-api = $(CXX_DEPS_demo-render)
    # Files' views and its run, over the same.
    FILES_VIEW_SOURCES        = $(addprefix $(FILES_SRC_DIR)/,files_main.cc \
        files_window.cc files_menus.cc \
        properties_window.cc app_undo.cc turn_log.cc run_files.cc)
    CXX_INCLUDES_files-render = $(FILES_INCLUDES) $(CXX_INCLUDES_demo-render) \
        -I$(TOOLKIT_SRC_DIR)/tests -I$(TOOLKIT_SRC_DIR)/tests/api
    CXX_ALSO_files-render     = $(FILES_VIEW_SOURCES) $(CXX_ALSO_RENDER)
    CXX_LIBS_files-render     = $(CXX_LIBS_demo-render) $(FILE_CHOOSER_NATIVE_LIBS)
    CXX_DEPS_files-render     = $(CXX_DEPS_demo-render) $(FILE_CHOOSER_NATIVE_DEPS)
    # Text Editor's views and its run (not its main.cc) and its pure layer, over
    # the same; its Save and Open windows are the file-chooser library's.
    TEXT_EDITOR_VIEW_SOURCES  = $(filter-out %/main.cc,$(wildcard \
        $(TEXT_EDITOR_SRC_DIR)/*.cc))
    CXX_LAYERS_text-editor-render := core
    CXX_TESTS_text-editor-render := $(TEXT_EDITOR_SRC_DIR)/tests/render
    CXX_INCLUDES_text-editor-render = $(CXX_INCLUDES_demo-render) \
        -I$(TOOLKIT_SRC_DIR)/tests \
        -I$(TOOLKIT_SRC_DIR)/tests/api \
        -I$(DISPLAY_SRC_DIR)/tests/render -I$(CONFIG_SRC_DIR) \
        $(APP_FRAMEWORK_INCLUDES) $(FILE_OPERATIONS_INCLUDES) \
        $(FILE_CHOOSER_INCLUDES)
    CXX_ALSO_text-editor-render = $(TEXT_EDITOR_VIEW_SOURCES) $(CXX_ALSO_RENDER)
    CXX_LIBS_text-editor-render = $(APP_FRAMEWORK_NATIVE_LIBS) \
        $(CXX_LIBS_demo-render) $(FILE_CHOOSER_NATIVE_LIBS)
    CXX_DEPS_text-editor-render = $(CXX_DEPS_demo-render) \
        $(APP_FRAMEWORK_NATIVE_STAMP) $(FILE_CHOOSER_NATIVE_DEPS)
    # Spreadsheet's views and its run (not its main.cc) over the same, with the
    # toolkit's test helpers, which its tests name without a folder.
    SPREADSHEET_VIEW_SOURCES  = $(filter-out %/main.cc,$(wildcard \
        $(SPREADSHEET_SRC_DIR)/*.cc))
    CXX_INCLUDES_spreadsheet-render = $(CXX_INCLUDES_demo-render) \
        -I$(TOOLKIT_SRC_DIR)/tests \
        -I$(TOOLKIT_SRC_DIR)/tests/api \
        -I$(DISPLAY_SRC_DIR)/tests/render \
        -I$(SPREADSHEET_SRC_DIR)/tests/core $(APP_FRAMEWORK_INCLUDES) \
        $(FILE_OPERATIONS_INCLUDES) $(FILE_CHOOSER_INCLUDES)
    CXX_ALSO_spreadsheet-render = $(SPREADSHEET_VIEW_SOURCES) $(CXX_ALSO_RENDER)
    CXX_LIBS_spreadsheet-render = $(APP_FRAMEWORK_NATIVE_LIBS) \
        $(CXX_LIBS_demo-render) $(FILE_CHOOSER_NATIVE_LIBS)
    CXX_DEPS_spreadsheet-render = $(CXX_DEPS_demo-render) \
        $(APP_FRAMEWORK_NATIVE_STAMP) $(FILE_CHOOSER_NATIVE_DEPS)
    # The grid editor against Spreadsheet's session, which names the toolkit's
    # core/grid_editor.h and scene/grid_geometry.h (design, Boundary rules),
    # and the core tests' fixtures.
    CXX_INCLUDES_spreadsheet-grid-loop = -I$(DISPLAY_SRC_DIR) \
        -I$(TOOLKIT_SRC_DIR) -I$(SPREADSHEET_SRC_DIR)/tests/core \
        -I$(TOOLKIT_SRC_DIR)/include $(MEMORY_INCLUDES)
    CXX_ALSO_spreadsheet-grid-loop = \
        $(TOOLKIT_SRC_DIR)/core/grid_editor.cc \
        $(TOOLKIT_SRC_DIR)/core/text_cut.cc \
        $(DISPLAY_SRC_DIR)/scene/grid_geometry.cc
    # System Settings has no layers: its views and its run (not its main.cc)
    # over the toolkit's own sources and a fake platform, as the toolkit's API
    # tests are.
    SYSTEM_SETTINGS_VIEW_SOURCES = $(filter-out %/main.cc,$(wildcard \
        $(SYSTEM_SETTINGS_SRC_DIR)/*.cc))
    CXX_LAYERS_system-settings :=
    CXX_TESTS_system-settings := $(SYSTEM_SETTINGS_SRC_DIR)/tests/app
    CXX_INCLUDES_system-settings = $(CXX_INCLUDES_toolkit-core) \
        -I$(TOOLKIT_SRC_DIR) -I$(KDL_SRC_DIR) $(NATIVE_TEXT_INCLUDES) \
        $(NATIVE_UNICODE_INCLUDES)
    CXX_LIBS_system-settings = $(CXX_LIBS_toolkit-sys)
    CXX_DEPS_system-settings = $(CXX_DEPS_toolkit-sys)
    CXX_ALSO_system-settings = $(SYSTEM_SETTINGS_VIEW_SOURCES) \
        $(wildcard $(TOOLKIT_SRC_DIR)/core/*.cc \
        $(TOOLKIT_SRC_DIR)/api/*.cc $(TOOLKIT_SRC_DIR)/sys/*.cc) \
        $(CXX_ALSO_toolkit-sys)
    # Its window over the whole worker, as Text Editor's views are.
    CXX_LAYERS_system-settings-render :=
    CXX_TESTS_system-settings-render := $(SYSTEM_SETTINGS_SRC_DIR)/tests/render
    CXX_INCLUDES_system-settings-render = $(CXX_INCLUDES_demo-render)
    CXX_ALSO_system-settings-render = $(SYSTEM_SETTINGS_VIEW_SOURCES) \
        $(CXX_ALSO_RENDER)
    CXX_LIBS_system-settings-render = $(CXX_LIBS_demo-render)
    CXX_DEPS_system-settings-render = $(CXX_DEPS_demo-render)
    CXX_ALSO_test-client-sys  = $(PROTOGEN_DIR)/app.cc
    CXX_ALSO_worker-render    = $(CXX_ALSO_worker-core)
    CXX_ALSO_worker-sys       = $(CXX_ALSO_worker-core)
    # Its tests link the sandbox's C sources as the native archive built below.
    CXX_LIBS_worker-sys       = $(SANDBOX_NATIVE_LIB) $(NATIVE_TEXT_LIBS) $(NATIVE_UNICODE_LIBS)
    CXX_DEPS_worker-sys       = $(SANDBOX_NATIVE_STAMP) $(CXX_DEPS_display-text) $(CXX_DEPS_unicode)
    CXX_INCLUDES_worker-text  = $(CXX_INCLUDES_worker-sys)
    CXX_LIBS_worker-text      = $(CXX_LIBS_worker-sys)
    CXX_DEPS_worker-text      = $(CXX_DEPS_worker-sys)
    CXX_ALSO_worker-text      = $(CXX_ALSO_worker-sys)
    # The sandboxed session binds every symbol at the start, so that nothing is
    # resolved after the sandbox is entered.
    CXX_ALSO_worker-sandboxed = $(CXX_ALSO_worker-sys)
    CXX_LIBS_worker-sandboxed = $(CXX_LIBS_worker-sys) -Wl,-z,now
    CXX_DEPS_worker-sandboxed = $(CXX_DEPS_worker-sys)
    CXX_ALSO_display-text     := $(CXX_ALSO_KDL) $(DISPLAY_SRC_DIR)/shared/sealed.cc
    CXX_ALSO_display-render   := $(CXX_ALSO_display-core)
    cxx_kind_bundle = $(CXX_BUNDLE_$(1))
    cxx_kind_layer = $(lastword $(CXX_LAYERS_$(1)))
    cxx_kind_tests = $(or $(CXX_TESTS_$(1)),$(call src_dir,$(call cxx_kind_bundle,$(1)))/tests/$(call cxx_kind_layer,$(1)))
    CXX_TEST_PROGRAMS := $(foreach k,$(CXX_TEST_KINDS),$(patsubst \
        $(call cxx_kind_tests,$(k))/test_%.cc,$(k)/test_%,$(wildcard \
        $(call cxx_kind_tests,$(k))/test_*.cc)))
    # The native test programs are built by Clang, with the native C++ runtime
    # and the flags every C++ file takes (R1, R2, R46). The config names the
    # runtime's headers and library; only a link takes -stdlib=libc++, which
    # a compile would report as unused.
    TEST_CXX ?= clang++-18
    # Two builds of them: under the sanitizers, which run every test, and, with
    # CXX_COVERAGE set, with coverage alone, whose counters gcovr reads. UBSan's
    # checks are branches no test takes, so they would fail the branch floor.
    # The coverage build is optimized (-O1): the slowest render tests ran five
    # to six times faster (test_demo_boxes 86 s to 15 s), where the audit's
    # coverage pass took 33 min. Its code has more branches, the compiler's,
    # and the same tests covered 80.5% of them, where they covered 81.5% at
    # -O0, so the C++ report's floor is a point under the C one's in
    # gcovr.cfg: CXX_BRANCH_FLOOR (the user's choice, 2026-12-28).
    # The sanitized build is optimized (-O1) too: test_demo_boxes ran 117 s
    # at -O0 and 15 s at -O1, for a cold build of it 10% longer (204 s to
    # 224 s), and -O1 is the level ASan's own documents advise. Frame
    # pointers and sibling calls are kept, so a report names every frame.
    # The native libraries it builds under the sanitizers take it too.
    CXX_SANITIZE := -fsanitize=address,undefined -fno-sanitize-recover=undefined \
        -O1 -fno-omit-frame-pointer -fno-optimize-sibling-calls
    CXX_COVERAGE_FLAGS := --coverage -O1
    CXX_BRANCH_FLOOR := 79
    CXX_COVERAGE ?=
    CXX_BUILD_FLAGS ?= $(if $(CXX_COVERAGE),$(CXX_COVERAGE_FLAGS),$(CXX_SANITIZE))
    # Line tables only: the sanitizers' reports still name each frame's
    # function, file and line, and a render test's program is about a third
    # smaller than with full debug info, most of which was its strings (W38).
    CXX_TEST_DEBUG ?= -gline-tables-only
    TEST_CXXFLAGS ?= --config=$(CURDIR)/$(SETTINGS)/native-cxx.cfg \
        $(CXX_LANGUAGE) $(CXX_WARNINGS) $(CXX_TEST_DEBUG) $(CXX_BUILD_FLAGS)
    # The native libc++ is named by -L and -l as well, which the config file
    # alone doesn't do, so the program's key holds its bytes (R10).
    TEST_CXX_LINK ?= -stdlib=libc++ -L$(LIBCXX_NATIVE_PREFIX)/lib -lc++
    # What a C++ object waits for besides its sources: the native runtime and
    # its config.
    NATIVE_CXX_DEPS = $(call stamped,libcxx-native) $(SETTINGS)/native-cxx.cfg

    include $(PATHS_MK)

    # A bundle's place in the hierarchy, from the formats in paths.mk, and its
    # place in the edition image, which drops the current edition's folder.
    COMMAND_FMT := $(SOLIBRE_PATH_SYSTEM_CURRENT_COMMANDS_BUNDLE_FMT)
    LIBRARY_FMT := $(SOLIBRE_PATH_SYSTEM_CURRENT_LIBRARIES_BUNDLE_ABI_MAJOR_FMT)
    command_bundle = $(subst {bundle},$(1),$(COMMAND_FMT))
    library_bundle = $(subst {abi-major},$(2),$(subst {bundle},$(1),$(LIBRARY_FMT)))
    MACHINE_SETTINGS_FMT := $(SOLIBRE_PATH_LIBRARY_SETTINGS_MACHINE_BUNDLE_FMT)
    machine_settings_bundle = $(subst {bundle},$(1),$(MACHINE_SETTINGS_FMT))
    comma := ,
    space := $(subst ,, )
    # The init gets the shell's PATH bundles as an initializer: "a","b".
    SHELL_PATH_INIT_LIST = $(subst $(space),$(comma),$(foreach b,\
        $(SHELL_PATH_BUNDLES),"$(call command_bundle,$(b))"))
    edition_relative = $(patsubst $(SOLIBRE_PATH_SYSTEM_CURRENT)/%,%,$(1))

    # Each bundle built here has one list of <file>:<mode> words. The files it
    # installs under build/obj/bundles/<bundle>/ (what the image depends on)
    # and the commands that stage them in the image both come from it:
    # bundle_inputs <bundle>,<list> and stage_bundle <stage folder>,<bundle>,<list>.
    # A list word may name a file in a subfolder (libinput/<name>.quirks): install
    # -D makes the folder.
    BUNDLES := $(OBJ)/bundles
    list_file = $(firstword $(subst :, ,$(1)))
    list_mode = $(word 2,$(subst :, ,$(1)))
    bundle_inputs = $(foreach f,$(2),$(BUNDLES)/$(1)/$(call list_file,$(f)))
    stage_bundle = install -d -m 0755 $(1) && $(foreach f,$(3),install -D -m \
        $(call list_mode,$(f)) "$(BUNDLES)/$(2)/$(call list_file,$(f))" \
        "$(1)/$(call list_file,$(f))" &&) true

    # Fills each package of VENDOR_FILL, "<package dir>=<folder>" words, into
    # the store's vendor folder: in a stage, under the store's lock for the
    # folder, so that a second run filling the same folder waits, then finds it
    # in place (shared-store R11, R12).
    STORE ?= /store
    .PHONY: _vendor
    _vendor:
	@export PYTHON=$(PYBIN)/python; \
	for f in $(VENDOR_FILL); do \
		$$PYTHON -m tools.store --store $(STORE) vendor fill "$${f#*=}" \
			-- sh "$${f%%=*}/get.sh" || exit 1; \
	done

    # ── Paths ─────────────────────────────────────────────────────────────────
    # Precious, so .DELETE_ON_ERROR keeps the last good outputs when the generator
    # fails (R7).
    # The protocol stamps are precious too: they stand between a schema and its
    # outputs, and make would delete them as intermediates.
    .PRECIOUS: $(PATHS_H) $(PATHS_MK) $(PROTOGEN_DIR)/%.stamp
    .PHONY: _paths
    _paths: $(PATHS_H) $(PATHS_MK)

    # Each output is installed only when its bytes change, as the identities'
    # header is, so an edit of the file that leaves the paths as they were (a
    # comment, a touch) rebuilds nothing that includes them. The stamp is
    # spelled out: stamped and missing are defined further on, too late for a
    # target here.
    $(PATHS_H) $(PATHS_MK): $(OBJ)/stamps/paths
	$(NO_COMMAND)

    # FORCE while either output is gone, so a deleted one is made again.
    PATHS_GONE := $(if $(wildcard $(PATHS_H)),$(if $(wildcard $(PATHS_MK)),,FORCE),FORCE)
    $(OBJ)/stamps/paths: $(PATHS_INPUTS) $(PATHS_GONE)
	mkdir -p $(dir $(PATHS_H)) $(dir $@)
	$(PYBIN)/python -m tools.pathgen config/paths.kdl \
		$(PATHS_H).new $(PATHS_MK).new
	$(call INSTALL_TO,$(PATHS_H)) && $(call INSTALL_TO,$(PATHS_MK)) && touch $@

    # ── Tests ─────────────────────────────────────────────────────────────────
    # The init's C tests, then the generator's under coverage. There is no public
    # `make test`.
    # The prerequisites that don't vary with the test are in variables, because
    # checkmake loses the recipe of a rule with a continued prerequisite line.
    CORE_SRCS := $(wildcard $(INIT_SRC_DIR)/core/*.c)
    HEADER_DEPS := $(INIT_HEADERS) $(PATHS_H) $(IDENTITIES_H) $(INIT_FLAGS_FILE)
    STEP_TEST_SRCS := $(wildcard $(INIT_TESTS)/fakes/*.c \
        $(INIT_SRC_DIR)/steps/*.c)
    # The edges that read files through the files edge are tested with it.
    FILES_EDGE_SRCS := $(INIT_SRC_DIR)/sys/files.c
    FILES_EDGE_TESTS := sys/test_blockdev sys/test_console

    # A test program is named <kind>/test_<name>, the kind being core, sys or
    # steps for the init, or sandbox-core or sandbox-sys for the sandbox
    # helper. These are the only places that map one to its sources, flags and
    # prerequisites, for both ways of building it.
    test_kind = $(firstword $(subst /, ,$(1)))
    test_name = $(patsubst test_%,%,$(notdir $(1)))
    is_sandbox = $(filter sandbox-%,$(call test_kind,$(1)))
    is_cxx = $(filter $(CXX_TEST_KINDS),$(call test_kind,$(1)))
    cxx_bundle = $(call cxx_kind_bundle,$(call test_kind,$(1)))
    cxx_src_dir = $(call src_dir,$(call cxx_bundle,$(1)))/$(call cxx_kind_layer,$(call test_kind,$(1)))
    cxx_sources = $(call cxx_kind_tests,$(call test_kind,$(1)))/$(notdir $(1)).cc \
        $(foreach l,$(CXX_LAYERS_$(call test_kind,$(1))), \
        $(wildcard $(call src_dir,$(call cxx_bundle,$(1)))/$(l)/*.cc)) \
        $(CXX_ALSO_$(call test_kind,$(1)))
    sandbox_part = $(patsubst sandbox-%,%,$(call test_kind,$(1)))
    SANDBOX_CORE_SRCS := $(wildcard $(SANDBOX_SRC_DIR)/core/*.c)
    test_file = $(if $(call is_sandbox,$(1)), \
        $(SANDBOX_TESTS)/$(call sandbox_part,$(1))/$(notdir $(1)).c, \
        $(INIT_TESTS)/$(1).c)
    init_sources = $(CORE_SRCS) \
        $(if $(filter sys,$(call test_kind,$(1))), \
        $(INIT_SRC_DIR)/sys/$(call test_name,$(1)).c) \
        $(if $(filter $(FILES_EDGE_TESTS),$(1)),$(FILES_EDGE_SRCS)) \
        $(if $(filter steps,$(call test_kind,$(1))),$(STEP_TEST_SRCS))
    # A sandbox core test links the helper's core alone, a sys test also the
    # edge it is named for.
    sandbox_sources = $(SANDBOX_CORE_SRCS) \
        $(if $(filter sys,$(call sandbox_part,$(1))), \
        $(SANDBOX_SRC_DIR)/sys/$(call test_name,$(1)).c)
    test_sources = $(if $(call is_cxx,$(1)),$(call cxx_sources,$(1)), \
        $(call test_file,$(1)) \
        $(if $(call is_sandbox,$(1)),$(call sandbox_sources,$(1)), \
        $(call init_sources,$(1))))
    # The one source whose mutants score the program (empty when it has none):
    # a step's file name has - where its test's has _.
    test_dashed = $(subst _,-,$(call test_name,$(1)))
    test_subject_name = $(if $(filter steps,$(call test_kind,$(1))) \
        ,$(call test_dashed,$(1)),$(call test_name,$(1)))
    test_subject_dir = $(if $(call is_sandbox,$(1)), \
        $(SANDBOX_SRC_DIR)/$(call sandbox_part,$(1)), \
        $(INIT_SRC_DIR)/$(call test_kind,$(1)))
    # The generated codecs sit under the volume's folder, where the audit's
    # container has it whatever OBJ the listing is given. A program may name
    # its subject itself in TEST_SUBJECT_<program>: the shared transport and
    # sealed memory, which the protocol kind's last layer does not hold, and
    # the codecs each program tests, several sources joined by commas.
    PROTOGEN_SUBJECTS := build/obj/protogen/protocol
    TEST_SUBJECT_display-protocol/test_transport := \
        $(DISPLAY_SRC_DIR)/shared/transport.cc
    TEST_SUBJECT_display-protocol/test_sealed := \
        $(DISPLAY_SRC_DIR)/shared/sealed.cc
    PROTOGEN_CODECS := $(addprefix $(PROTOGEN_SUBJECTS)/,$(addsuffix .cc,$(PROTOCOLS)))
    TEST_SUBJECT_display-protocol/test_codecs := $(subst $(space),$(comma),$(PROTOGEN_CODECS))
    TEST_SUBJECT_display-protocol/test_generated := \
        $(PROTOGEN_SUBJECTS)/all_types.cc
    # A program may test more sources than the one of its own name: the
    # worker's driver and the loop it runs, its text layout and the paragraph
    # layout it builds on, and the toolkit's socket platform with its waker
    # and clock (several sources joined by commas).
    joined_sources = $(subst $(space),$(comma),$(addprefix $(strip $(1))/,$(strip $(2))))
    TEST_SUBJECT_worker-sys/test_driver := $(call joined_sources,\
        $(DISPLAY_SRC_DIR)/display-worker/sys,driver.cc loop.cc)
    TEST_SUBJECT_worker-core/test_text_layout := $(call joined_sources,\
        $(DISPLAY_SRC_DIR)/scene,text_layout.cc text_paragraph.cc)
    # The toolkit's public API tests each hold the widgets of one part of it:
    # the core files they call have tests of their own, named for them.
    # image.cc is test_images' alone: its icon calls are tested there.
    TEST_SUBJECT_toolkit-api/test_structure := $(call joined_sources, \
        $(TOOLKIT_SRC_DIR)/api,scroll_view.cc list.cc progress_bar.cc)
    TEST_SUBJECT_toolkit-api/test_text := $(call joined_sources, \
        $(TOOLKIT_SRC_DIR)/api,label.cc button.cc text_field.cc)
    TEST_SUBJECT_toolkit-api/test_container := $(call joined_sources, \
        $(TOOLKIT_SRC_DIR)/api,container.cc box.cc column.cc row.cc)
    TEST_SUBJECT_toolkit-api/test_application := $(call joined_sources, \
        $(TOOLKIT_SRC_DIR)/api,application.cc window.cc)
    TEST_SUBJECT_toolkit-api/test_window_kinds := $(call joined_sources, \
        $(TOOLKIT_SRC_DIR)/api,application.cc window.cc)
    TEST_SUBJECT_toolkit-api/test_watch := $(call joined_sources, \
        $(TOOLKIT_SRC_DIR)/api,application.cc descriptor_watch.cc)
    TEST_SUBJECT_toolkit-api/test_helpers := $(call joined_sources, \
        $(TOOLKIT_SRC_DIR)/api,card_layout.cc label.cc)
    TEST_SUBJECT_toolkit-api/test_list_keys := $(TOOLKIT_SRC_DIR)/api/list.cc
    TEST_SUBJECT_toolkit-api/test_switch := $(TOOLKIT_SRC_DIR)/api/switch.cc
    TEST_SUBJECT_toolkit-api/test_choices := $(TOOLKIT_SRC_DIR)/api/choice.cc
    TEST_SUBJECT_toolkit-api/test_key_path := $(TOOLKIT_SRC_DIR)/api/window.cc
    TEST_SUBJECT_toolkit-api/test_select := $(TOOLKIT_SRC_DIR)/api/select.cc
    TEST_SUBJECT_toolkit-api/test_scroll_to := $(TOOLKIT_SRC_DIR)/api/scroll_view.cc
    TEST_SUBJECT_toolkit-api/test_page_stack := $(TOOLKIT_SRC_DIR)/api/page_stack.cc
    TEST_SUBJECT_toolkit-api/test_split_view := $(TOOLKIT_SRC_DIR)/api/split_view.cc
    TEST_SUBJECT_toolkit-api/test_separator_toolbar := $(call joined_sources, \
        $(TOOLKIT_SRC_DIR)/api,separator.cc toolbar.cc)
    TEST_SUBJECT_toolkit-api/test_status_bar := \
        $(TOOLKIT_SRC_DIR)/api/status_bar.cc
    TEST_SUBJECT_toolkit-api/test_breadcrumb_bar := \
        $(TOOLKIT_SRC_DIR)/api/breadcrumb_bar.cc
    TEST_SUBJECT_toolkit-api/test_search_field := \
        $(TOOLKIT_SRC_DIR)/api/search_field.cc
    TEST_SUBJECT_toolkit-api/test_link := \
        $(TOOLKIT_SRC_DIR)/api/link.cc
    TEST_SUBJECT_toolkit-api/test_tab_view := \
        $(TOOLKIT_SRC_DIR)/api/tab_view.cc
    TEST_SUBJECT_toolkit-api/test_pop_up_menu := \
        $(TOOLKIT_SRC_DIR)/api/pop_up_menu.cc
    TEST_SUBJECT_toolkit-api/test_widget := \
        $(TOOLKIT_SRC_DIR)/api/widget.cc,$(TOOLKIT_SRC_DIR)/core/looks.cc
    TEST_SUBJECT_toolkit-api/test_desktop := $(TOOLKIT_SRC_DIR)/api/desktop.cc
    TEST_SUBJECT_toolkit-api/test_menus := $(TOOLKIT_SRC_DIR)/api/menu.cc
    TEST_SUBJECT_toolkit-api/test_images := $(TOOLKIT_SRC_DIR)/api/image.cc
    TEST_SUBJECT_toolkit-api/test_app_icon := \
        $(TOOLKIT_SRC_DIR)/api/app_icon.cc
    TEST_SUBJECT_toolkit-api/test_about := \
        $(TOOLKIT_SRC_DIR)/api/about_window.cc
    TEST_SUBJECT_app-framework-api/test_document_files := \
        $(APP_FRAMEWORK_SRC_DIR)/api/document_files.cc
    TEST_SUBJECT_toolkit-api/test_run := $(TOOLKIT_SRC_DIR)/api/run.cc
    TEST_SUBJECT_undo-core/test_undo_steps_drops := \
        $(UNDO_SRC_DIR)/core/undo_steps.cc
    TEST_SUBJECT_toolkit-api/test_dialogs := $(TOOLKIT_SRC_DIR)/api/dialog.cc
    TEST_SUBJECT_app-framework-api/test_documents := $(call joined_sources, \
        $(APP_FRAMEWORK_SRC_DIR)/api,document.cc document_effects.cc)
    TEST_SUBJECT_demo-render/test_demo_window := $(call joined_sources, \
        $(DEMO_SRC_DIR),demo_window.cc run_demo.cc)
    TEST_SUBJECT_demo-render/test_grid_edits := \
        $(DEMO_SRC_DIR)/pages/grid_edits.cc
    # The demo's and the toolkit's tests of the basic widgets that name no one
    # source (basic-widgets R45).
    TEST_SUBJECT_demo-render/test_control_sections := $(call joined_sources, \
        $(DEMO_SRC_DIR)/pages,progress_section.cc number_field_section.cc)
    TEST_SUBJECT_demo-render/test_layout_sections := $(call joined_sources, \
        $(DEMO_SRC_DIR)/pages,group_box_section.cc collapsible_section.cc)
    TEST_SUBJECT_demo-render/test_dialog_sections := $(call joined_sources, \
        $(DEMO_SRC_DIR)/pages,input_dialog_section.cc \
        progress_dialog_section.cc)
    TEST_SUBJECT_toolkit-worker/test_collapsible_section_worker := \
        $(TOOLKIT_SRC_DIR)/api/collapsible_section.cc
    TEST_SUBJECT_toolkit-worker/test_field_key_taker := $(call joined_sources, \
        $(TOOLKIT_SRC_DIR)/api,text_field.cc window.cc)
    TEST_SUBJECT_toolkit-worker/test_group_box_look := \
        $(TOOLKIT_SRC_DIR)/api/group_box.cc
    TEST_SUBJECT_toolkit-worker/test_input_dialog_worker := \
        $(TOOLKIT_SRC_DIR)/api/input_dialog.cc
    TEST_SUBJECT_toolkit-worker/test_number_field_worker := \
        $(TOOLKIT_SRC_DIR)/api/number_field.cc
    TEST_SUBJECT_toolkit-worker/test_progress_bar_look := \
        $(TOOLKIT_SRC_DIR)/api/progress_bar.cc
    TEST_SUBJECT_toolkit-worker/test_progress_dialog_worker := \
        $(TOOLKIT_SRC_DIR)/api/progress_dialog.cc
    TEST_SUBJECT_desktop-render/test_desktop_views := $(call joined_sources, \
        $(DESKTOP_SRC_DIR),about_view.cc bar_view.cc desktop_views.cc \
        dock_view.cc menu_view.cc view_support.cc)
    TEST_SUBJECT_desktop-render/test_run_desktop := \
        $(DESKTOP_SRC_DIR)/run_desktop.cc
    TEST_SUBJECT_desktop-render/test_system_info := \
        $(wildcard $(DESKTOP_SRC_DIR)/sys/*.cc)
    TEST_SUBJECT_files-render/test_files_window := \
        $(FILES_SRC_DIR)/files_window.cc
    TEST_SUBJECT_files-render/test_files_main := \
        $(addprefix $(FILES_SRC_DIR)/,files_main.cc files_menus.cc \
        properties_window.cc app_undo.cc)
    TEST_SUBJECT_files-render/test_turn_log := \
        $(FILES_SRC_DIR)/turn_log.cc
    TEST_SUBJECT_file-chooser-render/test_folder_chooser := \
        $(addprefix $(FILE_CHOOSER_SRC_DIR)/views/,chooser_window.cc \
        folder_chooser.cc)
    TEST_SUBJECT_files-render/test_run_files := \
        $(FILES_SRC_DIR)/run_files.cc
    TEST_SUBJECT_text-editor-render/test_text_document := \
        $(TEXT_EDITOR_SRC_DIR)/text_document.cc
    TEST_SUBJECT_text-editor-render/test_text_reload := \
        $(TEXT_EDITOR_SRC_DIR)/text_document.cc
    TEST_SUBJECT_text-editor-render/test_run_text_editor := \
        $(TEXT_EDITOR_SRC_DIR)/run_text_editor.cc
    TEST_SUBJECT_text-editor-render/test_view_menu := \
        $(TEXT_EDITOR_SRC_DIR)/view_menu.cc
    TEST_SUBJECT_system-settings/test_settings_window := \
        $(SYSTEM_SETTINGS_SRC_DIR)/settings_window.cc
    TEST_SUBJECT_system-settings/test_run_system_settings := \
        $(SYSTEM_SETTINGS_SRC_DIR)/run_system_settings.cc
    TEST_SUBJECT_spreadsheet-render/test_sheet_reference := \
        $(SPREADSHEET_SRC_DIR)/sheet_window.cc
    TEST_SUBJECT_spreadsheet-grid-loop/test_grid_loop := \
        $(SPREADSHEET_SRC_DIR)/core/sheet_session.cc
    # Spreadsheet's core tests that name no one source, and its views' and
    # documents' render tests (spreadsheet Q1).
    TEST_SUBJECT_spreadsheet-core/test_sheet_failures := \
        $(SPREADSHEET_SRC_DIR)/core/sheet.cc
    TEST_SUBJECT_spreadsheet-core/test_sheet_range_limit := \
        $(SPREADSHEET_SRC_DIR)/core/sheet.cc
    TEST_SUBJECT_spreadsheet-core/test_sheet_prepare := \
        $(SPREADSHEET_SRC_DIR)/core/sheet.cc
    TEST_SUBJECT_spreadsheet-render/test_run_spreadsheet := \
        $(SPREADSHEET_SRC_DIR)/run_spreadsheet.cc
    TEST_SUBJECT_spreadsheet-render/test_sheet_document := \
        $(SPREADSHEET_SRC_DIR)/sheet_document.cc
    TEST_SUBJECT_spreadsheet-render/test_sheet_reload := \
        $(SPREADSHEET_SRC_DIR)/sheet_document.cc
    TEST_SUBJECT_spreadsheet-render/test_sheet_steps := \
        $(SPREADSHEET_SRC_DIR)/sheet_document.cc
    TEST_SUBJECT_spreadsheet-render/test_sheet_window := \
        $(SPREADSHEET_SRC_DIR)/sheet_window.cc
    TEST_SUBJECT_system-settings-render/test_settings_reference := \
        $(SYSTEM_SETTINGS_SRC_DIR)/settings_window.cc
    TEST_SUBJECT_toolkit-sys/test_socket_platform := $(call joined_sources,\
        $(TOOLKIT_SRC_DIR)/sys,socket_platform.cc event_fd_waker.cc \
        steady_clock.cc)
    test_subject = $(or $(TEST_SUBJECT_$(1)),$(if $(call is_cxx,$(1)),$(wildcard \
        $(call cxx_src_dir,$(1))/$(call test_name,$(1)).cc),$(wildcard \
        $(call test_subject_dir,$(1))/$(call test_subject_name,$(1)).c)))
    # The init's tests take its flags, the helper's its feature macro alone.
    # A C++ test takes its bundle's folder, which its includes start from, and
    # the generated headers' (<solibre/paths.h>).
    test_cppflags = $(if $(call is_cxx,$(1)),-I$(call src_dir,$(call cxx_bundle,$(1))) \
        -I$(SERVICE_KIT_SRC_DIR) \
        $(CXX_INCLUDES_$(call test_kind,$(1))) -I$(OBJ)/include \
        -I$(PROTOGEN_OUT), \
        $(if $(call is_sandbox,$(1)),$(SANDBOX_CPPFLAGS), \
        $(if $(filter core,$(call test_kind,$(1))),,$(INIT_CPPFLAGS))))
    test_deps = $(if $(call is_cxx,$(1)),$(NATIVE_CXX_DEPS) $(PATHS_H) \
        $(CXX_DEPS_$(call test_kind,$(1))), \
        $(if $(call is_sandbox,$(1)), \
        $(SANDBOX_HEADERS) $(SUPPORT_HEADERS), \
        $(if $(filter core,$(call test_kind,$(1))),$(INIT_HEADERS), \
        $(HEADER_DEPS))))
    # The compiler and flags of a program, in its language.
    test_cxxflags = $(if $(filter $(call test_kind,$(1)),$(CXX_UNSANITIZED_KINDS)), \
        $(filter-out $(CXX_SANITIZE),$(TEST_CXXFLAGS)),$(TEST_CXXFLAGS))
    test_compile = $(if $(call is_cxx,$(1)),$(TEST_CXX) $(call test_cxxflags,$(1)), \
        $(TEST_CC) $(TEST_CFLAGS))
    test_compiler_id = $(if $(call is_cxx,$(1)),$(TEST_CXX_ID),$(TEST_CC_ID))

    .SECONDEXPANSION:

    # Every test program is built the same way: each source compiles once for
    # a kind of program, into the store, and the kind's programs are linked
    # there, so a run builds only what the store lacks or what changed, whoever
    # built the rest (shared-store R16, R21, R22). The gate builds them with
    # GCC; the audit builds one at a time with Clang and Mull's plugin
    # (TEST_CC), which needs one compile per source. TEST_PROGRAMS picks some.
    # A program is named <kind>/test_<name>, so it also names its place under
    # TEST_OBJ.
    TEST_CC ?= gcc
    ALL_TEST_PROGRAMS := $(addprefix core/test_,$(CORE_TESTS)) \
        $(addprefix sys/test_,$(SYS_TESTS)) \
        $(addprefix steps/test_,$(STEP_TESTS)) $(SANDBOX_TEST_PROGRAMS) \
        $(CXX_TEST_PROGRAMS)
    TEST_PROGRAMS ?= $(ALL_TEST_PROGRAMS)
    # What else decides how the Mull plugin instruments a program (its config,
    # its version), set by the audit; empty for the gate.
    TEST_CC_KEY ?=
    # A unit whose source is not one of TEST_MUTATED_SOURCES is keyed by
    # TEST_CC_KEY_SHARED instead, when the audit sets it: the Mull settings
    # without the program's sources, the same for every program built with
    # the same tools. The plugin leaves such a unit's object as it would for
    # any program, so the store hands it to each (mutation-speed R1).
    TEST_CC_KEY_SHARED ?=
    TEST_MUTATED_SOURCES ?=
    unit_key_text = $(if $(and $(TEST_CC_KEY_SHARED),$(filter-out \
        $(TEST_MUTATED_SOURCES),$(1))),$(TEST_CC_KEY_SHARED),$(TEST_CC_KEY))
    # What the compiler says about itself, so a new build of it compiles
    # again what the old one compiled even when its command stays the same.
    TEST_CC_ID := $(shell $(firstword $(TEST_CC)) --version 2>&1)
    TEST_CXX_ID := $(shell $(firstword $(TEST_CXX)) --version 2>&1)

    # The store's command, which every compile, link and counter folder goes
    # through. Only it writes the store.
    STORE ?= /store
    STORE_TOOL = $(PYBIN)/python -m tools.store --store $(STORE)

    # A key file or stamp whose entry a trim has removed goes before make
    # reads it, so make builds the entry again instead of a link failing on
    # it later. The folder is read when a trim removed entries since it was
    # last swept, when it never was, or when that was over ten minutes ago,
    # as a checkout on older code trims without saying so; a step without
    # the store mounted sweeps nothing and records nothing.
    FORGET_STAMP = $(OBJ)/.forgotten
    FORGOTTEN := $(shell { test ! -e $(FORGET_STAMP) \
        || test $(STORE)/trimmed -nt $(FORGET_STAMP) \
        || test -n "$$(find $(FORGET_STAMP) -mmin +10)"; } \
        && $(STORE_TOOL) forget $(OBJ) && touch $(FORGET_STAMP) 2>&1)

    # ── Our bundles in the store (R46) ───────────────────────────────────────
    # The objects, programs, libraries and archives of our bundles are made as
    # the tests' are (R17, R18, R21, R22): a source is a unit, compiled once
    # into the store, whose key file and header list are in the work folder; a
    # program is linked from key files, and its place in the work folder is a
    # link to its entry. A rule that builds from one depends on its key file,
    # never on the link (design Approach 2). The compile and link commands
    # follow these words, and $@ is the key file.
    unit_compile = $(STORE_TOOL) compile --unit $@ --deps $(@:.key=.d) \
        $(call compile_slot,$<) --
    # A compile that runs, not one the store already holds nor its key's
    # preprocessing, waits for job slots of 1100 MB, as many as make's -j,
    # which scripts/lib/jobs-by-memory.sh counts from the free memory: one of
    # a render source, which peaks at up to 2.5 GB, holds two (W93). Without a
    # job count, make runs one job at a time and needs no slots.
    # $(call compile_slot,<source>)
    compile_jobs = $(patsubst -j%,%,$(filter-out -j,$(filter -j%,$(MAKEFLAGS))))
    compile_slot = $(if $(compile_jobs),$(addprefix --wrap ,sh \
        $(CURDIR)/scripts/lib/run-in-a-job-slot.sh $(CURDIR)/$(OBJ)/.compile-slots \
        $(compile_jobs) --weight $(if $(findstring /render/,$(1)),2,1)))
    program_link = $(STORE_TOOL) link --program $(1) --exe $(2) $(3) --

    # A run uses every entry its goals depend on, even when make rebuilds
    # nothing and so runs no store command (R35): at its end one command marks
    # the entries the stamps and key files of the work folder name. A test run
    # reads the stamps of the native builds; the others are marked as the
    # records are read. A build reads every folder but the tests'.
    mark_stamps = $(STORE_TOOL) use $(OBJ)/stamps
    mark_stamps_used = @$(mark_stamps)
    mark_build_used = @$(STORE_TOOL) use --skip tests $(OBJ)

    # The key text of a link that finds libraries the arguments don't name: the
    # files whose bytes stand for them, such as their digests (R18).
    digest_text = --key-text "$$(cat $(1))"

    # The rule of a folder's units: $(call bundle_unit_rule,<unit folder>,
    # <source folder>,<source suffix>,<compile command>,<prerequisites>,
    # <order-only prerequisites>). The compile command is a variable's
    # reference, $$(NAME), which a recipe expands: it may hold commas.
    define bundle_unit_rule
    $(1)/%.key: $(2)/%.$(3) $(5) | $(6)
	$$(unit_compile) $(4) -c -o $$(@:.key=.o) $$<

    endef

    # The kinds of program, and a program's units: a unit is a source compiled
    # for a kind, named <kind>.objs/<source without .c or .cc>.key after the
    # key file the store's compile writes there.
    test_kinds = $(sort $(foreach p,$(ALL_TEST_PROGRAMS),$(call test_kind,$(p))))
    unit_key = $(TEST_OBJ)/$(1).objs/$(patsubst %.cc,%,$(patsubst %.c,%,$(2))).key
    test_units = $(foreach s,$(call test_sources,$(1)), \
        $(call unit_key,$(call test_kind,$(1)),$(s)))
    ALL_UNITS := $(sort $(foreach p,$(ALL_TEST_PROGRAMS),$(call test_units,$(p))))

    # The compiler, its flags and the key in a file per kind, so that
    # changing any of them builds that kind's units again, and one compiler
    # never links another's objects. Make writes the file while expanding the
    # recipe, so its folder comes first.
    # The pruning comes before any compile (every unit waits for its kind's
    # flags file), so a parallel build never has it delete what a compile is
    # writing. The audit builds one program at a time in a folder of its own
    # and prunes none (PRUNE_BEFORE_BUILD is empty there).
    PRUNE_BEFORE_BUILD ?= _prune-tests
    test_flags = $(call test_compile,$(1)) $(call test_cppflags,$(1)) \
        $(TEST_CC_KEY) $(call test_compiler_id,$(1))
    KIND_FLAGS := $(addprefix $(TEST_OBJ)/,$(addsuffix .flags,$(test_kinds)))
    $(KIND_FLAGS): $(TEST_OBJ)/%.flags: FORCE | $(PRUNE_BEFORE_BUILD) $(TEST_OBJ)
	$(file >$@.new,$(call test_flags,$*))
	$(INSTALL_NEW)

    # What a program is linked from, in a file per program, installed only when
    # it changed: a program whose units or libraries change links again, and so
    # does one that drops a prerequisite, which no newer file would show.
    test_link_command = $(call test_compile,$(1)) \
        $(if $(call is_cxx,$(1)),$(TEST_CXX_LINK))
    TEST_LINK_FILES := $(addsuffix .link,$(addprefix $(TEST_OBJ)/,$(ALL_TEST_PROGRAMS)))
    test_kind_dir = $(TEST_OBJ)/$(call test_kind,$*)
    $(addprefix $(TEST_OBJ)/,$(test_kinds)):
	mkdir -p $@

    $(TEST_LINK_FILES): $(TEST_OBJ)/%.link: FORCE | $(PRUNE_BEFORE_BUILD) $$(test_kind_dir)
	$(file >$@.new,$(call test_link_command,$*) $(call test_units,$*) $(CXX_LIBS_$(call test_kind,$*)))
	$(INSTALL_NEW)

    # What a unit depends on, expanded in its rule (secondary expansion): its
    # source, its kind's headers and flags file. The headers its last build
    # read come from its .d file, and its entry in the store from its
    # .entry.d file, whose empty rule below makes a unit whose entry was
    # trimmed away a unit to build again (R22).
    unit_kind = $(word 1,$(subst .objs/, ,$(1)))
    unit_source = $(addsuffix $(if $(call is_cxx,$(call unit_kind,$(1))),.cc,.c), \
        $(word 2,$(subst .objs/, ,$(1))))
    # The two names are read by the unit rule and by the audit's description
    # of a program's build
    # (scripts/on-audit/mutation/describe-test-programs.mk), so both see the
    # same prerequisites: $(call unit_prereqs,<kind>.objs/<source>) and the
    # order-only ones, the generated protocol headers.
    unit_prereqs = $(call unit_source,$(1)) $(call test_deps,$(call unit_kind,$(1))) \
        $(TEST_OBJ)/$(call unit_kind,$(1)).flags
    UNIT_ORDER_DEPS = $(PROTOGEN_HEADERS) $(PROTOGEN_TEST_HEADER)
    # The compile command of a unit, $(call test_unit_command,<kind>,<source>,
    # <key file>), and the link command of a program, which the unit rule, the
    # program rule and _print-test-builds all take, so that what the audit
    # plans is what a build runs (mutation-build-reuse R1, R2).
    test_unit_command = $(call test_compile,$(1)) $(call test_cppflags,$(1)) \
        -c -o $(patsubst %.key,%.o,$(3)) $(2)
    test_program_link = $(call test_link_command,$(1)) -o $(TEST_OBJ)/$(1) \
        $(call test_units,$(1)) $(CXX_LIBS_$(call test_kind,$(1)))
    # With an image, a compile finds a unit's object by the records of what its
    # preprocessing read, and makes them when it has none. Only the audit's
    # mutation step sets it.
    UNIT_RECORDS_IMAGE ?=
    # Set by the tests' first pass (lint-test-caches R27): a unit or program
    # whose entry the store lacks gets its key file, with the key a real
    # build would give it, and is not built; its entry fragment names the
    # entry only when STORE_LAZY is not set, so any other make builds it.
    STORE_LAZY ?=
    lazy_option = $(if $(STORE_LAZY),--lazy)
    unit_record_options = $(if $(UNIT_RECORDS_IMAGE),--image '$(UNIT_RECORDS_IMAGE)' --root $(CURDIR))
    $(ALL_UNITS): $(TEST_OBJ)/%.key: $$(call unit_prereqs,$$*) | $(UNIT_ORDER_DEPS)
	@$(STORE_TOOL) compile --unit $@ --deps $(@:.key=.d) $(if $(call unit_key_text,$<),--key-text '$(call unit_key_text,$<)') $(unit_record_options) $(lazy_option) $(call compile_slot,$<) -- $(call test_unit_command,$(call unit_kind,$*),$<,$@)

    PROGRAM_KEYS := $(addsuffix .key,$(addprefix $(TEST_OBJ)/,$(ALL_TEST_PROGRAMS)))
    $(PROGRAM_KEYS): $(TEST_OBJ)/%.key: $$(call test_units,$$*) $(TEST_OBJ)/%.link
	@$(STORE_TOOL) link --program $@ --exe $(TEST_OBJ)/$* $(lazy_option) -- $(call test_program_link,$*)

    -include $(patsubst %.key,%.d,$(ALL_UNITS)) \
        $(patsubst %.key,%.entry.d,$(ALL_UNITS) $(PROGRAM_KEYS))
    $(STORE)/%:
	@:

    # The commands that build the programs in TEST_PROGRAMS, for the audit's
    # plan: for each, the words `program <name>`, `unit <key file> <n> <n
    # words>` for each unit and `link <n> <n words>`, each word ending in a
    # NUL. The shell splits and unquotes each command as a recipe's does. Each
    # unit and the link is a recipe line of its own, since a program of many
    # units has more words than a shell command may hold (131072 bytes).
    define print_test_unit
    @set -- $(call test_unit_command,$(1),$(call unit_source,$(patsubst $(TEST_OBJ)/%.key,%,$(2))),$(2)); printf '%s\0' unit '$(2)' "$$#" "$$@"

    endef
    define print_test_build
    @printf '%s\0' program '$(1)'

    $(foreach s,$(call test_sources,$(1)),$(call print_test_unit,$(call test_kind,$(1)),$(call unit_key,$(call test_kind,$(1)),$(s))))
    @set -- $(call test_program_link,$(1)); printf '%s\0' link "$$#" "$$@"

    endef
    .PHONY: _print-test-builds
    _print-test-builds: _references $(PROTOGEN_HEADERS) $(PROTOGEN_TEST_HEADER) \
        $$(sort $$(foreach p,$$(TEST_PROGRAMS),$$(call test_deps,$$(call test_kind,$$(p)))))
	$(mark_stamps_used)
	$(foreach p,$(TEST_PROGRAMS),$(call print_test_build,$(p)))

    .PHONY: _c-test-programs
    _c-test-programs: $(addsuffix .key,$(addprefix $(TEST_OBJ)/,$(TEST_PROGRAMS)))
	$(mark_stamps_used) $^

    # Drops what the programs left behind: the coverage counters, which add up
    # from run to run, and whatever belongs to a program that no longer exists.
    # Only under the build folder, as it deletes. One recipe line for each
    # kind of program, and for the folders of no kind, so that no line
    # outgrows the kernel's limit on an argument however many programs there
    # are (the blank line ends the definition).
    define prune_kind
    test ! -d $(TEST_OBJ)/$(1) || find $(TEST_OBJ)/$(1) -mindepth 1 \
        -maxdepth 1 \( -name '*.objs' -o \( $(foreach p,$(filter $(1)/%,$(ALL_TEST_PROGRAMS)), \
        ! -path $(TEST_OBJ)/$(p) ! -path '$(TEST_OBJ)/$(p).*') \) \) -exec rm -rf {} +

    endef
    # The units' files of every kind, one a line, which nothing in a kind's
    # objects folder may be outside of: a source that was dropped leaves no
    # key, header list or entry file behind. Written by make while it expands
    # the recipe, so no command line holds them.
    define newline


    endef
    KEEP_UNITS = $(subst $(space),$(newline),$(strip $(ALL_UNITS) \
        $(patsubst %.key,%.d,$(ALL_UNITS)) \
        $(patsubst %.key,%.entry.d,$(ALL_UNITS))))
    PRUNE_UNITS = $(file >$(TEST_OBJ)/.keep,$(KEEP_UNITS))find $(TEST_OBJ) \
        -path '$(TEST_OBJ)/*.objs/*' -type f | grep -vxFf $(TEST_OBJ)/.keep \
        | xargs -r rm -f

    # TEST_OBJ must be a folder directly under the tests folder, with no `..`.
    PRUNE_GUARD = case "$(TEST_OBJ)" in *..*|*/|*/.) exit 1;; \
        $(OBJ)/tests/*/*) exit 1;; $(OBJ)/tests/?*) ;; *) exit 1;; esac

    # The folders of no kind, then each kind's (and the folders an earlier
    # layout kept inside a kind's), then the units' files.
    PRUNE_FOLDERS = test ! -d $(TEST_OBJ) || find $(TEST_OBJ) -mindepth 2 \
        -maxdepth 2 -regextype posix-extended \
        ! -regex '$(TEST_OBJ)/($(subst $(space),|,$(test_kinds)))(\.objs)?/[^/]*' \
        -exec rm -rf {} +
    PRUNE_ALL = $(foreach k,$(test_kinds),$(call prune_kind,$(k)))

    # R25 names three folders under tests/: the gate folder (TEST_OBJ, or the
    # one TEST_OBJ is the coverage build of), its coverage build, and the
    # audit's Mull folder; and R29 what a gate folder holds: key files, links
    # and header lists, and no other file.
    TEST_BASE = $(patsubst %-cov,%,$(TEST_OBJ))
    PRUNE_SIBLINGS = test ! -d $(OBJ)/tests || find $(OBJ)/tests -mindepth 1 \
        -maxdepth 1 ! -path $(TEST_BASE) ! -path $(TEST_BASE)-cov \
        ! -path $(OBJ)/tests/mull -exec rm -rf {} +
    PRUNE_FILES = find $(TEST_OBJ) -mindepth 1 -maxdepth 1 -type f \
        ! -name '*.flags' ! -name test-data.sum ! -name test-refs.sum \
        ! -name .keep -exec rm -f {} +
    PRUNE_INSIDE = $(PRUNE_FILES) && $(PRUNE_FOLDERS)

    $(TEST_OBJ):
	$(PRUNE_GUARD)
	mkdir -p $@

    .PHONY: _prune-tests
    _prune-tests: | $(TEST_OBJ)
	$(PRUNE_GUARD)
	$(PRUNE_SIBLINGS)
	$(PRUNE_INSIDE)
	$(PRUNE_ALL)
	$(PRUNE_UNITS) || true

    # Every file a test program may read besides itself, hashed into one file
    # that is installed only when its content changes, so that a change to any
    # of them runs every program again (gate-speed R4, lint-test-caches R12):
    # the files under tests/,
    # config/ and src/ that aren't sources or scripts, such as the fixtures,
    # the Unicode data and the theme; and each vendor package's pin and
    # version stamp, for the fonts and
    # test cases the programs read from the vendor sources. The native
    # libraries a program loads are those its link names, whose content its
    # key holds, and a build stamp holds recipe text, so none counts here.
    # Left out too are the files no test reads, as a trace of every program
    # showed, though a vibe edits them often: a bundle's
    # own manifest.kdl, a test's fixtures being deeper, and the .clang-format,
    # .mk and Doxyfile files. So the sum fails when a test's source names
    # one, as a test reading it would.
    #
    # The reference data, the decoded reference images and the smoke test's
    # boxes, which a UI vibe changes in most of its commits, is read only
    # through reference.h, so it is summed apart, in TEST_REFS_SUM after the
    # rest, and only the programs that include reference.h count it
    # (reference_readers): a new image runs those again, not every program
    # (W104). The sum fails when a test names the reference data without
    # including reference.h.
    TEST_DATA_SUM = $(TEST_OBJ)/test-data.sum
    TEST_REFS_SUM = $(TEST_OBJ)/test-refs.sum
    TEST_SUMS = $(TEST_DATA_SUM) $(TEST_REFS_SUM)
    SMOKE_REFERENCES := tests/smoke/references
    LIST_TEST_DATA = { find tests config src -type f ! -name '*.c' \
        ! -name '*.cc' ! -name '*.h' ! -name '*.py' \
        ! -name '*.sh' ! -name '*.md' ! -path '$(SMOKE_REFERENCES)/*' \
        ! -regex 'src/[^/]*/[^/]*/manifest\.kdl' ! -name .clang-format \
        ! -name '*.mk' ! -name Doxyfile -print0; \
        printf '%s\0' $(wildcard vendor/*/*/get.sh \
        vendor/*/*/src/.get-version); } | LC_ALL=C sort -z
    LIST_REFERENCE_DATA = { find $(SMOKE_REFERENCES) -type f -print0; \
        printf '%s\0' $(REFERENCE_PPMS); } | LC_ALL=C sort -z
    UNREAD_TEST_DATA = 'src/[a-z]+/[^/"]+/manifest[.]kdl|[.]clang-format|[.]mk"|Doxyfile'
    INCLUDES_REFERENCE := '\#include "([^"]*/)?reference[.]h"'
    CHECK_TEST_READS = ! find tests src -path '*/tests/*' -type f \( -name '*.c' \
        -o -name '*.cc' -o -name '*.h' \) -exec grep -HnE $(UNREAD_TEST_DATA) {} + \
        || { echo 'a test names a file the test data sum leaves out'; exit 1; }; \
        for f in $$(find tests src -path '*/tests/*' -type f \( -name '*.c' \
          -o -name '*.cc' -o -name '*.h' \) ! -name reference.h \
          -exec grep -lE 'obj/references|smoke/references' {} +); do \
          grep -qE $(INCLUDES_REFERENCE) "$$f" \
          || { echo "$$f names the reference data but does not include reference.h"; exit 1; }; \
        done
    $(TEST_DATA_SUM): FORCE | _references $(PRUNE_BEFORE_BUILD)
	mkdir -p $(dir $@)
	$(CHECK_TEST_READS)
	$(LIST_TEST_DATA) | xargs -0 sha256sum >$@.new
	$(INSTALL_NEW)

    $(TEST_REFS_SUM): $(TEST_DATA_SUM) FORCE | _references
	{ cat $(TEST_DATA_SUM) && $(LIST_REFERENCE_DATA) | xargs -0 -r sha256sum; } >$@.new
	$(INSTALL_NEW)

    # The test programs given, $(1), that read the reference data: those with
    # a test source that includes reference.h, or a test helper that does,
    # however deep. TEST_HEADERS and REFERENCE_HELPERS are `=` so that they
    # are worked out only by a run that needs them, and then once: each sets
    # itself with := when first expanded.
    TEST_HEADERS = $(eval TEST_HEADERS := $$(shell find tests/support src -path '*tests/*' -name '*.h'))$(TEST_HEADERS)
    names_pattern = $(subst .,[.],$(subst $(space),|,$(strip $(1))))
    includers_of = $(notdir $(shell grep -lE '\#include "([^"]*/)?($(call names_pattern,$(1)))"' $(TEST_HEADERS)))
    grow_includers = $(if $(filter-out $(1),$(call includers_of,$(1))),$(call grow_includers,$(sort $(1) $(call includers_of,$(1)))),$(1))
    REFERENCE_HELPERS = $(eval REFERENCE_HELPERS := $$(call grow_includers,reference.h))$(REFERENCE_HELPERS)
    under_tests = $(foreach f,$(1),$(if $(or $(filter tests/%,$(f)),$(findstring /tests/,$(f))),$(f)))
    reference_sources = $(shell grep -lE '\#include "([^"]*/)?($(call names_pattern,$(REFERENCE_HELPERS)))"' \
        $(sort $(foreach p,$(1),$(call under_tests,$(call test_sources,$(p))))) /dev/null)
    reference_readers = $(sort $(foreach s,$(call reference_sources,$(1)), \
        $(foreach p,$(1),$(if $(filter $(s),$(call test_sources,$(p))),$(p)))))

    # The same check alone, for the gate's test data reads, which proves the
    # rule's breach in seconds instead of a run of every test (W86).
    .PHONY: _check-test-reads
    _check-test-reads:
	$(CHECK_TEST_READS)

    # What a run keeps of a program that passed is a record in the store
    # (shared-store R26), keyed by the program's entry, the test data's sum and
    # the build image's id (SOLIBRE_IMAGE_ID, which the gate passes). With no
    # image id nothing is recorded and every program runs. Each run's counters
    # and coverage files are in its own folder, COUNTERS (R23).
    RECORDS = $(STORE_TOOL) records

    # Runs the records command $(1) over the test programs $(2), paths under
    # TEST_OBJ, each against the data it reads: TEST_REFS_SUM for the
    # reference readers, TEST_DATA_SUM for the rest (W104). Each half runs only
    # when it has programs; a failed half fails the whole.
    readers_in = $(addprefix $(TEST_OBJ)/,$(call reference_readers,$(patsubst $(TEST_OBJ)/%,%,$(1))))
    records_with = $(if $(3),$(RECORDS) $(1) --data $(2) \
        --image '$(SOLIBRE_IMAGE_ID)' $(addsuffix .key,$(3)) &&)
    records_by_data = { $(call records_with,$(1),$(TEST_REFS_SUM),$(call readers_in,$(2))) \
        $(call records_with,$(1),$(TEST_DATA_SUM),$(filter-out $(call readers_in,$(2)),$(2))) :; }
    RUN_FOLDER = $(COUNTERS)/$(notdir $(TEST_OBJ))

    # Merges the coverage files of the test programs given, $(1), each in the
    # record of its pass (or, for a program that ran now, in the run's folder),
    # into one report against gcovr.cfg's floors. $(2) names the report; $(3),
    # when given, holds gcovr options of the report's own, such as a floor of
    # its own. Its key is the programs' record keys, gcovr.cfg, $(3) and
    # gcovr's version: a report that passed before on the same is printed
    # again instead of made again, in a full run too (gate-speed R4,
    # lint-test-caches R9). A report that passes is kept as a record; one
    # under the floor never is.
    define coverage
	programs="$(1)"; tracefiles=; texts=; \
	shown="$$($(call records_by_data,show --name cov.json,$(1)))" \
	  || exit 1; \
	set -- $$shown; \
	while [ "$$#" -gt 0 ]; do \
	  t="$${1%.key}"; k="$$2"; f="$$3"; shift 3; \
	  c="$(RUN_FOLDER)/$${t#$(TEST_OBJ)/}.cov/cov.json"; \
	  if [ -f "$$c" ]; then f="$$c"; fi; \
	  [ -f "$$f" ] || { echo "no coverage file for $$t" >&2; exit 1; }; \
	  tracefiles="$$tracefiles --add-tracefile $$f"; texts="$$texts --text $$k"; \
	done; \
	report="$(COUNTERS)/coverage-$(2).txt"; \
	$(if $(SOLIBRE_IMAGE_ID),rk="$$($(RECORDS) key --file gcovr.cfg \
	  --text "$$(gcovr --version)" $(if $(3),--text '$(3)') $$texts)" || exit 1; \
	kept="$$($(RECORDS) file "$$rk" "$${report##*/}")" || exit 1; \
	if [ -n "$$kept" ]; then cat "$$kept"; exit 0; fi;) \
	mkdir -p "$(COUNTERS)"; \
	gcovr --root . $(3) $$tracefiles >"$$report" 2>&1; status=$$?; \
	cat "$$report"; \
	[ "$$status" -eq 0 ] || exit "$$status"; \
	$(if $(SOLIBRE_IMAGE_ID),$(RECORDS) pass --key "$$rk" --file "$$report")
    endef

    # The key files of the programs given, $(1), that must run: all of them
    # with no image id; otherwise those with no pass record, which
    # for a run that writes coverage, $(2), holds the coverage file.
    define to_run
	$(if $(if $(SOLIBRE_IMAGE_ID),,1),printf '%s\n' $(addsuffix .key,$(1)), \
	$(if $(2),$(call records_by_data,show --name cov.json,$(1)) \
	  | awk '$$3 == "-" { print $$1 }', \
	$(call records_by_data,todo,$(1))))
    endef

    # The test programs given, $(1), whose tests time themselves or what they
    # wait for, so that load beside them would fail them: those whose own
    # source reads a clock, sleeps or sets an alarm, or includes a test helper
    # that does. They run alone (scripts/during-make/test-run-programs.sh).
    TIMED_TEST_CODE = steady_clock|system_clock|high_resolution_clock|clock_gettime|CLOCK_MONOTONIC|getloadavg|sleep_for|usleep|nanosleep|[^_a-zA-Z](sleep|alarm) *\(
    TIMED_TEST_HELPERS = $(notdir $(shell grep -lE '$(TIMED_TEST_CODE)' \
        $$(find tests/support src -path '*tests/*' -name '*.h')))
    timed_test_sources = $(shell grep -lE '$(TIMED_TEST_CODE)|\#include "([^"]*/)?($(subst $(space),|,$(strip $(TIMED_TEST_HELPERS))))"' \
        $(sort $(foreach p,$(1),$(firstword $(call test_sources,$(p))))))
    timed_tests = $(foreach s,$(call timed_test_sources,$(1)), \
        $(foreach p,$(1),$(if $(filter $(s),$(firstword $(call test_sources,$(p)))),$(p))))

    # Runs each test program given, $(1), that has no pass record, by
    # test-run-programs.sh: as many at once as there are processors, then the
    # timed ones alone. Each gets counters of its own, in the run's folder,
    # read from there, and a record only when it passes. Given $(2), gcovr's
    # gcov, or `gcov` for gcovr's own, a program also writes its coverage,
    # cov.json, which goes into its record for the report to merge. The
    # counters' names are those of the stage the object was compiled in, so
    # the run strips the stage's folders from them (GCOV_PREFIX_STRIP), and
    # never writes the store but for the record (shared-store R23).
    COUNTERS_STRIP = $(words $(subst /, ,$(STORE)/stage/x))
    # Each program run prints a time line, which the gate's log keeps under
    # the tests step, and so does the count a pass record let skip, so the
    # log shows where the step's time went (step-log's format).
    time_line = printf '[%s] ok: %s (%d s)\n' "$$(date '+%Y-%m-%d %H:%M:%S')"
    TEST_JOBS ?=
    TEST_RUNNER = TEST_OBJ='$(TEST_OBJ)' TESTDIR='$(TESTDIR)' \
        COUNTERS_STRIP=$(COUNTERS_STRIP) TEST_JOBS='$(TEST_JOBS)' \
        scripts/during-make/test-run-programs.sh
    define run_tests
	todo="$$($(call to_run,$(1),$(2)))" || exit 1; \
	set -- $$todo; \
	$(time_line) "tests $$# run, $$(($(words $(1)) - $$#)) passed before" 0; \
	printf '%s\n' $$todo | COUNTERS_INTO='$(RUN_FOLDER)' NOTES=$(if $(2),1) \
	  RUN_ALONE='$(strip $(call timed_tests,$(patsubst $(TEST_OBJ)/%,%,$(1))))' \
	  GCOVR=$(if $(2),1) GCOV_TOOL='$(if $(filter-out gcov,$(2)),$(2))' \
	  SOLIBRE_IMAGE_ID='$(SOLIBRE_IMAGE_ID)' TEST_DATA_SUM='$(TEST_DATA_SUM)' \
	  TEST_REFS_SUM='$(TEST_REFS_SUM)' REFERENCE_READERS='$(strip $(call readers_in,$(1)))' \
	  STORE_TOOL='$(STORE_TOOL)' $(TEST_RUNNER)
    endef

    # Each test program takes the directory it may write under. Then gcovr
    # fails the run when branch coverage is under the floor in gcovr.cfg. Each
    # program's counters start from zero when it runs, and gcovr reads only
    # its own objects: the audit's Clang programs, which sit beside this
    # folder, write counters GCC's gcov can't read. The C programs' counters
    # are GCC's and the C++ programs' Clang's, so each kind's coverage is
    # merged in a report of its own, the C++ ones read through llvm-cov's
    # gcov. UBSan's checks
    # are branches the tests never take, so the C++ programs that gcovr reads
    # are another build of them, in TEST_OBJ-cov, with --coverage and no
    # sanitizer (a make of its own, so its objects are incremental too). The
    # sanitizer build runs in this run as well, with no coverage.
    CXX_PROGRAMS_RUN = $(foreach p,$(ALL_TEST_PROGRAMS),$(if $(call is_cxx,$(p)),$(p)))
    C_PROGRAMS_RUN = $(filter-out $(CXX_PROGRAMS_RUN),$(ALL_TEST_PROGRAMS))
    # The renderer's reference images, committed as PNGs, which the tests read
    # as the PPMs that tools.imagecmp decodes from them (R41).
    REFERENCE_PNGS := $(wildcard $(DISPLAY_SRC_DIR)/tests/references/*.png)
    REFERENCE_PPMS := $(patsubst $(DISPLAY_SRC_DIR)/tests/references/%.png,\
        $(OBJ)/references/%.ppm,$(REFERENCE_PNGS))
    IMAGECMP_SRC := $(wildcard tools/imagecmp/*.py)
    REFERENCE_INPUTS := $(REFERENCE_PNGS) $(IMAGECMP_SRC)
    $(REFERENCE_PPMS): $(OBJ)/references/%.ppm: $(DISPLAY_SRC_DIR)/tests/references/%.png $(IMAGECMP_SRC)
	mkdir -p $(dir $@)
	$(PYBIN)/python -m tools.imagecmp decode $< $@

    .PHONY: _references
    _references: $(REFERENCE_PPMS)

    # The renderer's test, built and run with WRITE_REFERENCES, writes the PPM
    # of each case and the smoke test's boxes into a folder of its own,
    # whose images are encoded into the committed PNGs (R42). Its objects are
    # the same as the tests the gate builds, in a folder of their own.
    # The sub-make of a recipe that runs in one shell with its cleanup. It is
    # named by a variable, so make -n prints that line and does not run it.
    RECURSE         = $(MAKE)
    REFERENCES_NEW  := $(OBJ)/references-new
    REFERENCES_PROGRAMS := display-render/test_cpu_renderer \
        worker-render/test_worker_render worker-text/test_worker_references \
        demo-render/test_demo_references demo-render/test_demo_boxes \
        demo-render/test_about_reference \
        desktop-render/test_desktop_views \
        files-render/test_files_window files-render/test_files_main \
        text-editor-render/test_text_document \
        file-chooser-render/test_folder_chooser \
        system-settings-render/test_settings_reference \
        spreadsheet-render/test_sheet_reference

    .PHONY: _update-references
    _update-references: _libcxx-native _harfbuzz-native
	. scripts/lib/remove-what-a-run-made.sh && cleanup_init && cleanup_path $(REFERENCES_NEW) && rm -rf $(REFERENCES_NEW) && mkdir -p $(REFERENCES_NEW) $(TESTDIR) tests/smoke/references && \
	$(RECURSE) _c-test-programs 'TEST_PROGRAMS=$(REFERENCES_PROGRAMS)' PRUNE_BEFORE_BUILD= && \
	for p in $(REFERENCES_PROGRAMS); do WRITE_REFERENCES=$(REFERENCES_NEW) $(TEST_OBJ)/$$p $(TESTDIR) || exit 1; done && \
	for ppm in $(REFERENCES_NEW)/*.ppm; do $(PYBIN)/python -m tools.imagecmp encode $$ppm $(DISPLAY_SRC_DIR)/tests/references/$$(basename $$ppm .ppm).png || exit 1; done && \
	for box in demo-boxes desktop-boxes files-boxes settings-boxes sheet-boxes; do cp $(REFERENCES_NEW)/$$box.txt tests/smoke/references/$$box.txt || exit 1; done

    # The codecs' test, built and run with WRITE_SEEDS, writes a folder for each
    # generated decoder's harness; each replaces the committed corpus of the same
    # name (scene-workers Q2). The other harnesses' corpora stay as they are.
    SEEDS_NEW     := $(OBJ)/fuzz-seeds-new
    SEEDS_PROGRAM := display-protocol/test_codecs
    SEEDS_CORPORA := $(DISPLAY_SRC_DIR)/tests/fuzz/corpus

    .PHONY: _update-fuzz-seeds
    _update-fuzz-seeds: _libcxx-native
	. scripts/lib/remove-what-a-run-made.sh && cleanup_init && cleanup_path $(SEEDS_NEW) && \
	rm -rf $(SEEDS_NEW) && mkdir -p $(SEEDS_NEW) $(TESTDIR) && \
	$(RECURSE) _c-test-programs TEST_PROGRAMS=$(SEEDS_PROGRAM) PRUNE_BEFORE_BUILD= && \
	WRITE_SEEDS=$(SEEDS_NEW) $(TEST_OBJ)/$(SEEDS_PROGRAM) $(TESTDIR) && \
	{ ls -d $(SEEDS_NEW)/*/ >/dev/null 2>&1 || { echo "no seeds were written in $(SEEDS_NEW)" >&2; exit 1; }; for harness in $(SEEDS_NEW)/*; do rm -rf $(SEEDS_CORPORA)/$$(basename $$harness) && cp -R $$harness $(SEEDS_CORPORA)/ || exit 1; done; rm -rf $(SEEDS_CORPORA)/fuzz_devices_open_path && cp -R $(SEEDS_CORPORA)/fuzz_devices_from_core $(SEEDS_CORPORA)/fuzz_devices_open_path; }

    # The key files of the test programs that must run, one a line: those
    # to_run gives for $(1), whose runs write coverage, and for $(2), whose
    # don't.
    define programs_to_run
	$(if $(1),$(call to_run,$(addprefix $(TEST_OBJ)/,$(1)),cov) &&) \
	$(if $(2),$(call to_run,$(addprefix $(TEST_OBJ)/,$(2)),) &&) :
    endef

    # Builds the test programs in two passes (lint-test-caches R27): the
    # first writes every program's key file, building only what the store
    # has the entry of already; then only the programs with no pass record
    # are built, for real. A program that passed before is never built
    # again because a trim took its entry. $(1) and $(2) are as
    # programs_to_run's. Both lines start with +, so make shares its job
    # slots with their sub-makes, which would otherwise build one unit at a
    # time: make looks for $(MAKE) only in a rule's own text, not in a call.
    define build_in_two_passes
	+$(MAKE) _c-test-programs STORE_LAZY=1 PRUNE_BEFORE_BUILD= 'TEST_PROGRAMS=$(1) $(2)'
	+todo="$$($(call programs_to_run,$(1),$(2)))" || exit 1; \
	[ -z "$$todo" ] || $(MAKE) _c-test-programs PRUNE_BEFORE_BUILD= \
	  "TEST_PROGRAMS=$$(printf '%s\n' $$todo | sed -e 's|^$(TEST_OBJ)/||' -e 's|\.key$$||')"
    endef

    # TEST_OBJ/.built says every key file was made by this build, whatever
    # its tests then do: a gate copy that keeps its view reads it
    # (gate_view_holds in scripts/on-commit/lib/run.bash).
    .PHONY: _c-test-build
    _c-test-build: | _prune-tests _references $(TEST_SUMS)
	rm -f $(TEST_OBJ)/.built
	$(call build_in_two_passes,$(C_PROGRAMS_RUN),$(CXX_PROGRAMS_RUN))
	: >$(TEST_OBJ)/.built

    .PHONY: _c-tests
    _c-tests: _c-test-build | _prune-tests _references $(TEST_SUMS)
	$(call run_tests,$(addprefix $(TEST_OBJ)/,$(C_PROGRAMS_RUN)),gcov)
	$(call run_tests,$(addprefix $(TEST_OBJ)/,$(CXX_PROGRAMS_RUN)),)
	$(if $(C_PROGRAMS_RUN),$(call coverage,$(addprefix $(TEST_OBJ)/,$(C_PROGRAMS_RUN)),c))
	$(if $(and $(TEST_ALL),$(CXX_PROGRAMS_RUN)),$(MAKE) _cxx-coverage TEST_OBJ=$(TEST_OBJ)-cov \
		CXX_COVERAGE=1)

    # The C++ programs built for coverage (CXX_COVERAGE), run, and read by
    # gcovr against CXX_BRANCH_FLOOR. Made by _c-tests, with another TEST_OBJ,
    # only when TEST_ALL is set: a commit run skips this pass, a full run and
    # the audit make it.
    .PHONY: _cxx-coverage-build
    _cxx-coverage-build: | _prune-tests _references $(TEST_SUMS)
	$(call build_in_two_passes,$(CXX_PROGRAMS_RUN),)

    .PHONY: _cxx-coverage
    _cxx-coverage: _cxx-coverage-build | _prune-tests _references $(TEST_SUMS)
	$(call run_tests,$(addprefix $(TEST_OBJ)/,$(CXX_PROGRAMS_RUN)),llvm-cov-18 gcov)
	$(call coverage,$(addprefix $(TEST_OBJ)/,$(CXX_PROGRAMS_RUN)),cxx,--fail-under-branch $(CXX_BRANCH_FLOOR))

    .PHONY: _print-test-programs
    _print-test-programs:
	$(foreach p,$(TEST_PROGRAMS),$(info $(p) $(or $(call test_subject,$(p)),-)))
	@:

    # What each test program is made from, one fact a line, for the audit's scope
    # tool (mutation-scope R2, R3): `program <p> <test source>`; `source <p>
    # <path>` for each source it compiles and each it mutates; `include <p>
    # <folder>` for each -I folder; `generated <file> <input>` for each
    # generated file a program may compile or include, with the repository files
    # it is made from; and `decoded <folder> <input>` for the reference images'
    # inputs. The generators' inputs are the variables their rules read.
    define print_mutation_facts
	$(info program $(1) $(firstword $(call test_sources,$(1))))
	$(foreach s,$(call test_sources,$(1)) \
        $(subst $(comma),$(space),$(call test_subject,$(1))),\
        $(info source $(1) $(s)))
	$(foreach i,$(patsubst -I%,%,$(filter -I%,$(call test_compile,$(1)) \
        $(call test_cppflags,$(1)))),$(info include $(1) $(i)))
    endef
    define print_generated
	$(foreach i,$(2),$(info generated $(1) $(i)))
    endef
    define print_generated_all
	$(foreach f,$(PATHS_H) $(PATHS_MK),$(call print_generated,$(f),$(PATHS_INPUTS)))
	$(call print_generated,$(IDENTITIES_H),$(IDENTITIES_INPUTS))
	$(foreach p,$(PROTOCOLS),$(foreach e,h cc,$(call print_generated,$(PROTOGEN_DIR)/$(p).$(e),$(DISPLAY_SRC_DIR)/protocol/$(p).kdl $(PROTOGEN_SRC))))
	$(foreach p,$(PINNED_PLACES_PROTOCOLS),$(foreach e,h cc,$(call print_generated,$(PROTOGEN_DIR)/$(p).$(e),$(PINNED_PLACES_SRC_DIR)/protocol/$(p).kdl $(PROTOGEN_SRC))))
	$(foreach e,h cc,$(call print_generated,$(PROTOGEN_DIR)/all_types.$(e),$(PROTOGEN_TEST_SCHEMA) $(PROTOGEN_SRC)))
    endef
    .PHONY: _print-mutation-inputs
    _print-mutation-inputs:
	$(foreach p,$(TEST_PROGRAMS),$(call print_mutation_facts,$(p)))
	$(print_generated_all)
	$(foreach i,$(REFERENCE_INPUTS),$(info decoded $(DISPLAY_SRC_DIR)/tests/references/ $(i)))
	@:

    # The test programs that compile any of the sources in SRC, one a line,
    # for scripts/by-hand/run-named-tests.bash (gate-speed R9).
    .PHONY: _print-test-programs-of
    _print-test-programs-of:
	$(foreach p,$(ALL_TEST_PROGRAMS),$(if $(filter $(SRC),$(call test_sources,$(p))),$(info $(p))))
	@:

    # Builds the test programs in T, in TEST_OBJ, for scripts/by-hand/run-named-tests.bash: no
    # pruning, pass marker or coverage report (R9). The script gives
    # TEST_PROGRAMS=$(T) and an empty PRUNE_BEFORE_BUILD on the command line,
    # so one make reads the Makefile: a make run again inside this one read
    # it a second time, for every program, about a second (2026-12-29).
    .PHONY: _test-one-build
    _test-one-build: _c-test-programs | _references

    # Builds the test programs in T, then runs them as run_tests does. Once they are
    # built it makes the file BUILT names, when given, so test-one can tell a
    # build that failed from a test that failed in one make run.
    .PHONY: _test-one
    _test-one: _test-one-build
	$(if $(BUILT),: >'$(BUILT)')
	. scripts/lib/remove-what-a-run-made.sh && cleanup_init && \
	printf '$(TEST_OBJ)/%s\n' $(T) | COUNTERS_INTO="$$CLEANUP_DIR" PASSED_LINES=1 \
	  RUN_ALONE='$(strip $(call timed_tests,$(T)))' $(TEST_RUNNER)

    # The test folders of the tools whose Python tests run, under coverage of
    # those tools alone: every tool's by default. The gate names those of the
    # tools a change can affect, or none (scripts/on-commit/5-test/
    # unit-tests-make.bash's python_test_folders).
    PYTHON_TESTS ?= $(wildcard tools/*/tests)
    python_sources = $(subst $(space),$(comma),$(strip \
        $(patsubst %/tests,%,$(PYTHON_TESTS))))
    PYTHON_TEST_RUN = $(PYBIN)/coverage run --source=$(python_sources) -m pytest -p no:cacheprovider
    # The folders come after the options, which are the run's own.
    PYTHON_TEST_RUN += $(PYTHON_TESTS)
    .PHONY: _test
    _test: _c-tests
	mkdir -p $(TESTDIR) && $(mark_stamps)
	$(if $(strip $(PYTHON_TESTS)),began=$$(date +%s) && $(PYTHON_TEST_RUN) && \
	$(time_line) pytest $$(($$(date +%s) - began)))
	$(if $(strip $(PYTHON_TESTS)),$(PYBIN)/coverage report)

    # The compile flags the gate's C checks share with the build.
    .PHONY: _print-init-flags
    _print-init-flags:
	$(info $(INIT_CPPFLAGS))
	@:

    # ── Init programs ─────────────────────────────────────────────────────────
    # Each source compiles once, with its header dependencies, into two static
    # x86_64 programs: the early-boot stage and the edition init.
    BUILD_INIT   := $(OBJ)/init
    BUILD_OBJS   := $(patsubst $(INIT_SRC_DIR)/%.c,$(BUILD_INIT)/%.key, \
        $(call src_wildcard,$(INIT_SRC_DIR)/*/*.c))
    BUILD_LIB    := $(filter-out $(BUILD_INIT)/steps/%,$(BUILD_OBJS))
    BUILD_STEPS  := $(BUILD_INIT)/steps/edition-id.key

    $(BUILD_INIT)/%.key: $(INIT_SRC_DIR)/%.c $(INIT_FLAGS_FILE) | $(PATHS_H) $(IDENTITIES_H)
	$(unit_compile) $(INIT_CC) -c -o $(@:.key=.o) $<

    EARLY_BOOT_OBJS := $(BUILD_INIT)/early-boot.key \
        $(BUILD_INIT)/steps/early-boot-steps.key $(BUILD_STEPS) $(BUILD_LIB)
    EDITION_INIT_OBJS := $(BUILD_INIT)/edition-init.key \
        $(BUILD_INIT)/steps/edition-init-steps.key \
        $(BUILD_INIT)/steps/console-shells.key $(BUILD_INIT)/steps/services.key \
        $(BUILD_INIT)/steps/user.key \
        $(BUILD_STEPS) $(BUILD_LIB)

    # Each program is linked into the store, and installed only when its bytes
    # changed, as a bundle's files are (R20, R45).
    EARLY_BOOT_KEY := $(OBJ)/stamps/init-early-boot.key
    EDITION_INIT_KEY := $(OBJ)/stamps/init-edition.key

    $(EARLY_BOOT_KEY): $(EARLY_BOOT_OBJS) $(if $(wildcard $(BUILD_INIT)/programs/early-boot),,FORCE)
	$(call program_link,$@,$(BUILD_INIT)/programs/early-boot) $(CC) -static $(EARLY_BOOT_OBJS)

    $(EDITION_INIT_KEY): $(EDITION_INIT_OBJS) $(if $(wildcard $(BUILD_INIT)/programs/init),,FORCE)
	$(call program_link,$@,$(BUILD_INIT)/programs/init) $(CC) -static $(EDITION_INIT_OBJS)

    $(BUILD_INIT)/early-boot: $(OBJ)/stamps/init-early-boot
	$(NO_COMMAND)

    $(OBJ)/stamps/init-early-boot: $(EARLY_BOOT_KEY) $(if $(wildcard $(BUILD_INIT)/early-boot),,FORCE)
	cp -L $(BUILD_INIT)/programs/early-boot $(BUILD_INIT)/early-boot.new
	$(call INSTALL_TO,$(BUILD_INIT)/early-boot) && touch $@

    $(BUILD_INIT)/init: $(OBJ)/stamps/init-edition
	$(NO_COMMAND)

    # The init's program in its bundle folder, where the edition table reads it
    # with the manifest the rule for every bundle's copies (R34).
    $(BUNDLES)/$(INIT_BUNDLE)/$(INIT_COMMAND): $(BUILD_INIT)/init
	mkdir -p $(dir $@)
	cp $< $@.new
	$(INSTALL_NEW)

    $(OBJ)/stamps/init-edition: $(EDITION_INIT_KEY) $(if $(wildcard $(BUILD_INIT)/init),,FORCE)
	cp -L $(BUILD_INIT)/programs/init $(BUILD_INIT)/init.new
	$(call INSTALL_TO,$(BUILD_INIT)/init) && touch $@

    -include $(wildcard $(BUILD_INIT)/*.d $(BUILD_INIT)/*/*.d)

    # The steps may call only steps/, sys/ and core functions and these libc
    # ones, checked on the objects the build made. The names carry the
    # underscores and _chk suffix the fortified builds give them.
    STEP_LIBC_FNS := snprintf|strerror|strlen|strchr|strcmp|memcpy|memset
    STEP_LIBC := ^_*($(STEP_LIBC_FNS))(_chk)?$$|^__stack_chk_fail$$
    STEP_OBJS := $(filter $(BUILD_INIT)/steps/%,$(BUILD_OBJS))

    .PHONY: _step-imports
    _step-imports: $(BUILD_OBJS)
	scripts/on-commit/4-compile/lib/check-step-imports.sh $(CROSS_COMPILE)nm '$(STEP_LIBC)' \
		$$($(STORE_TOOL) objects $(STEP_OBJS)) -- $$($(STORE_TOOL) objects $(BUILD_LIB))

    # ── Initramfs ─────────────────────────────────────────────────────────────
    # gen_init_cpio writes the archive from a file list, so no root is needed.
    # The folders are the mount points the early-boot stage uses (R15). The
    # commands install a file only when its content changed, then remove the
    # temporary one when they finish or fail. An interrupt can leave `$@.new`,
    # which the next run overwrites.
    # Deferred (=) because $@ is the target of the rule that uses it, which is
    # only known when its recipe runs.
    INSTALL_TO = sh scripts/during-make/any-install-if-changed.sh $(1).new $(1) \
        && rm -f $(1).new || { rm -f $(1).new; exit 1; }
    INSTALL_NEW = $(call INSTALL_TO,$@)

    # A file that is built from others but installed only when its content
    # changed keeps its old time when the content is the same, so it would look
    # out of date next to what it is built from, and its rule would run on
    # every build. So the rule builds a stamp, touched whenever it ran, and the
    # file follows the stamp with an empty recipe: make sees the file's own
    # time, so what depends on it rebuilds only when its content changed.
    # `$(call missing,<file>)` adds FORCE to the stamp while the file is gone,
    # so a deleted file is built again.
    # An empty recipe, for make to see one without running a shell, and for
    # checkmake to see a body.
    NO_COMMAND :=

    stamped = $(OBJ)/stamps/$(subst /,-,$(1))
    missing = $(if $(wildcard $(1)),,FORCE)

    # ── Kernel ────────────────────────────────────────────────────────────────
    # Upstream defconfig plus our fragment, merged from inside the output folder
    # so the merge's temporary files land there and not in the read-only tree
    # (R5, R13); the check fails the build when a setting did not take. All of
    # it is one build of the store's, in a stage of an empty build tree, so a
    # change of the fragment builds the whole kernel once, whoever asks (R44).
    # The arguments are the kernel's make command, which the script runs with
    # the build tree and each target.
    define KERNEL_SCRIPT
here=$$(pwd); out="$$DESTDIR$$STORE_PREFIX"; "$$@" O="$$STORE_BUILD" x86_64_defconfig kvm_guest.config && (cd "$$STORE_BUILD" && ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) "$$here/$(KSRC)/scripts/kconfig/merge_config.sh" -m -O . .config "$$here/config/kernel.config") && "$$@" O="$$STORE_BUILD" olddefconfig && sh scripts/during-make/kernel-check-config-fragment.sh config/kernel.config "$$STORE_BUILD/.config" && "$$@" O="$$STORE_BUILD" bzImage && mkdir -p "$$out" && cp "$$STORE_BUILD/arch/x86/boot/bzImage" "$$STORE_BUILD/usr/gen_init_cpio" "$$out/" && cp "$$STORE_BUILD/.config" "$$out/config"
    endef

    $(call stamped,kernel): $(KSRC)/.get-version config/kernel.config \
        scripts/during-make/kernel-check-config-fragment.sh $(call missing,$(KERNEL_PREFIX)/bzImage)
	mkdir -p $(KOBJ) $(dir $@)
	$(call target_build,kernel,$(call pin_of,$(KSRC)) config/kernel.config \
		scripts/during-make/kernel-check-config-fragment.sh,$(CC) $(CROSS_COMPILE)ld gcc make flex bison bc \
		perl,,$(KERNEL_PREFIX)) sh -c '$(KERNEL_SCRIPT)' sh $(KMAKE)

    # Copied only when its content changed, so relinking the kernel from the same
    # inputs leaves everything built from it alone (R20, R45).
    build/bzImage: $(call stamped,kernel)
	mkdir -p build
	sh scripts/during-make/any-install-if-changed.sh $(KERNEL_PREFIX)/bzImage $@

    .PHONY: _kernel
    _kernel: build/bzImage

    # ── Identities ────────────────────────────────────────────────────────────
    # The header is installed only when its bytes change, so the objects that
    # include it recompile only for a change that matters (R2). A generator
    # error stops the recipe before the install, so the header stays as it was
    # (R3).
    $(IDENTITIES_H): $(call stamped,identities)
	$(NO_COMMAND)

    $(call stamped,identities): $(IDENTITIES_INPUTS) \
        $(call missing,$(IDENTITIES_H))
	mkdir -p $(dir $(IDENTITIES_H)) $(dir $@)
	$(PYBIN)/python -m tools.identgen config/identities.kdl $(IDENTITIES_H).new
	$(call INSTALL_TO,$(IDENTITIES_H)) && touch $@

    # Both generated headers, for the gate's C checks.
    .PHONY: _headers
    _headers: $(PATHS_H) $(IDENTITIES_H)

    # One run makes both outputs of a schema and rewrites only those whose bytes
    # changed (R2), so the stamp stands for both and the outputs have no recipe
    # of their own. The headers are order-only prerequisites of every object that
    # may include them, so a changed header recompiles through the .d files.
    define protogen_run
	mkdir -p $(PROTOGEN_DIR)
	$(PYBIN)/python -m tools.protogen $< $(PROTOGEN_DIR)
	touch $@
    endef

    $(PROTOGEN_DIR)/%.stamp: $(DISPLAY_SRC_DIR)/protocol/%.kdl $(PROTOGEN_SRC)
	$(protogen_run)

    # The pinned-places service's schema, whose codec goes in its own namespace.
    $(PROTOGEN_DIR)/pins.stamp: $(PINNED_PLACES_SRC_DIR)/protocol/pins.kdl $(PROTOGEN_SRC)
	$(protogen_run)

    # The generator's own test schema, whose file name has a hyphen where its
    # outputs have an underscore.
    $(PROTOGEN_DIR)/all_types.stamp: $(PROTOGEN_TEST_SCHEMA) $(PROTOGEN_SRC)
	$(protogen_run)

    $(PROTOGEN_DIR)/%.h $(PROTOGEN_DIR)/%.cc: $(PROTOGEN_DIR)/%.stamp
	$(NO_COMMAND)

    .PHONY: _protogen
    _protogen: $(PROTOGEN_HEADERS) $(PROTOGEN_TEST_HEADER)

    # ── Sandbox helper ───────────────────────────────────────────────────────
    # A static library that each program using it links, so it is in no
    # edition image. Its sources keep their core/ and sys/ folders.
    BUILD_SANDBOX   := $(OBJ)/sandbox
    SANDBOX_INCLUDE := -I$(SANDBOX_SRC_DIR)
    SANDBOX_LIB     := $(BUILD_SANDBOX)/libsandbox.a
    SANDBOX_CPPFLAGS := -D_DEFAULT_SOURCE
    SANDBOX_CC       = $(CC) $(CFLAGS) -O2 $(SANDBOX_CPPFLAGS) $(SANDBOX_INCLUDE)

    $(BUILD_SANDBOX)/%.key: $(SANDBOX_SRC_DIR)/%.c
	$(unit_compile) $(SANDBOX_CC) -c -o $(@:.key=.o) $<

    # sandbox-check names the hierarchy's folders from the generated header.
    $(BUILD_SANDBOX)/sandbox-check.key: $(SANDBOX_SRC_DIR)/sandbox-check.c | $(PATHS_H)
	$(unit_compile) $(SANDBOX_CC) -I$(OBJ)/include -c -o $(@:.key=.o) $<

    # Only the core and the edge are archived. `ar rcsD` writes no times or
    # owners, so the library's bytes change only with the objects'.
    SANDBOX_CORE_OBJ := $(BUILD_SANDBOX)/core/filter.key $(BUILD_SANDBOX)/core/paths.key
    SANDBOX_EDGE_OBJ := $(BUILD_SANDBOX)/sys/sandbox.key $(BUILD_SANDBOX)/sys/paths.key
    SANDBOX_OBJS     := $(SANDBOX_CORE_OBJ) $(SANDBOX_EDGE_OBJ)

    SANDBOX_LIB_KEY := $(BUILD_SANDBOX)/libsandbox.key

    $(SANDBOX_LIB_KEY): $(SANDBOX_OBJS) $(call missing,$(SANDBOX_LIB))
	$(call program_link,$@,$(SANDBOX_LIB),--archive) $(CROSS_COMPILE)ar rcsD $(SANDBOX_OBJS)

    -include $(wildcard $(BUILD_SANDBOX)/*.d $(BUILD_SANDBOX)/*/*.d)

    # The same sources built with the build image's own compiler, for the
    # worker's native tests to link: the archive above is the target's.
    # It is built with GCC whatever TEST_CC is: the audit sets that to Clang with
    # Mull's plugin for one test program, which would compile these sources as
    # C++ and plant the plugin in them.
    # It is an entry of the store keyed by its sources, headers and flags
    # (shared-store R19), made in a stage; the stamp stands for it, as the
    # entry's files are not what make compares.
    NATIVE_CC ?= gcc
    SANDBOX_NATIVE_WORK    := $(OBJ)/sandbox-native
    SANDBOX_NATIVE_PREFIX  := $(CURDIR)/$(SANDBOX_NATIVE_WORK)/prefix
    SANDBOX_NATIVE_LIB     := $(SANDBOX_NATIVE_PREFIX)/lib/libsandbox.a
    SANDBOX_NATIVE_STAMP   := $(call stamped,sandbox-native)
    SANDBOX_NATIVE_SOURCES := $(patsubst $(BUILD_SANDBOX)/%.key,$(SANDBOX_SRC_DIR)/%.c,$(SANDBOX_OBJS))

    # The compiler and the sources are its arguments; each object is named
    # for its source's path, as two sources share a file name.
    define SANDBOX_NATIVE_SCRIPT
cc=$$1; shift; mkdir -p "$$STORE_BUILD" "$$DESTDIR$$STORE_PREFIX/lib" && objs=; for f in "$$@"; do o="$$STORE_BUILD/$$(echo "$$f" | tr / _).o"; "$$cc" -Wall -Wextra -Werror -O2 $(SANDBOX_CPPFLAGS) $(SANDBOX_INCLUDE) -c -o "$$o" "$$f" || exit 1; objs="$$objs $$o"; done; ar rcsD "$$DESTDIR$$STORE_PREFIX/lib/libsandbox.a" $$objs
    endef

    $(call stamped,sandbox-native): $(SANDBOX_NATIVE_SOURCES) $(SANDBOX_HEADERS) \
        $(call missing,$(SANDBOX_NATIVE_LIB))
	mkdir -p $(dir $@)
	$(STORE_BUILD) --name sandbox-native --prefix $(SANDBOX_NATIVE_PREFIX) --stamp $@ \
		$(foreach f,$(SANDBOX_NATIVE_SOURCES) $(SANDBOX_HEADERS),--input $(f)) \
		--tool $(NATIVE_CC) --tool ar -- sh -c '$(SANDBOX_NATIVE_SCRIPT)' sh \
		$(NATIVE_CC) $(SANDBOX_NATIVE_SOURCES)

    .PHONY: _sandbox-native
    _sandbox-native: $(SANDBOX_NATIVE_STAMP)

    # The helper may call only these libc functions, and name only its own
    # symbols (R15), checked on the objects the build made.
    .PHONY: _sandbox-imports
    _sandbox-imports: $(SANDBOX_LIB_KEY)
	scripts/on-commit/4-compile/lib/check-sandbox-imports.sh $(CROSS_COMPILE)nm \
		$$($(STORE_TOOL) objects $(SANDBOX_CORE_OBJ) | paste -sd, -) \
		$$($(STORE_TOOL) objects $(SANDBOX_EDGE_OBJ) | paste -sd, -) $(SANDBOX_LIB)

    # sandbox-check proves the helper in the booted system. It is installed
    # only when its bytes changed, so the image rebuilds only for new bytes
    # (R20). The case runner links into it alone, not into the library.
    SANDBOX_CHECK_FILE := $(BUNDLES)/$(SANDBOX_BUNDLE)/$(SANDBOX_CHECK_COMMAND)
    SANDBOX_CHECK_OBJS := $(BUILD_SANDBOX)/sandbox-check.key $(BUILD_SANDBOX)/sys/check.key

    $(SANDBOX_CHECK_FILE): $(call stamped,sandbox-check)
	$(NO_COMMAND)

    SANDBOX_CHECK_KEY := $(call stamped,sandbox-check).key

    $(call stamped,sandbox-check).key: $(SANDBOX_CHECK_OBJS) $(SANDBOX_LIB_KEY) \
        $(call missing,$(BUILD_SANDBOX)/sandbox-check)
	$(call program_link,$@,$(BUILD_SANDBOX)/sandbox-check) $(CC) -static \
		$(SANDBOX_CHECK_OBJS) $(SANDBOX_LIB) -pthread

    $(call stamped,sandbox-check): $(SANDBOX_CHECK_KEY) \
        $(call missing,$(SANDBOX_CHECK_FILE))
	mkdir -p $(dir $(SANDBOX_CHECK_FILE)) $(dir $@)
	cp -L $(BUILD_SANDBOX)/sandbox-check $(SANDBOX_CHECK_FILE).new
	$(call INSTALL_TO,$(SANDBOX_CHECK_FILE)) && touch $@

    define INITRAMFS_LIST :=
dir $(SOLIBRE_PATH_VIRTUAL) 0755 0 0
dir $(SOLIBRE_PATH_VIRTUAL_DEVICES) 0755 0 0
dir $(SOLIBRE_PATH_VIRTUAL_PROCESSES) 0755 0 0
dir $(SOLIBRE_PATH_VIRTUAL_KERNEL) 0755 0 0
dir $(SOLIBRE_PATH_VIRTUAL_RUNTIME) 0755 0 0
dir $(SOLIBRE_PATH_VOLUMES) 0755 0 0
file /init $(BUILD_INIT)/early-boot 0755 0 0
    endef

    $(OBJ)/initramfs.list: $(PATHS_MK) FORCE
	$(file >$@.new,$(INITRAMFS_LIST))
	$(INSTALL_NEW)

    build/initramfs.cpio: $(call stamped,build/initramfs.cpio)
	$(NO_COMMAND)

    $(call stamped,build/initramfs.cpio): $(OBJ)/initramfs.list \
        $(BUILD_INIT)/early-boot $(call stamped,kernel) \
        $(call missing,build/initramfs.cpio)
	mkdir -p build $(dir $@)
	$(KERNEL_PREFIX)/gen_init_cpio -t 0 $< >build/initramfs.cpio.new \
		|| { rm -f build/initramfs.cpio.new; exit 1; }
	$(call INSTALL_TO,build/initramfs.cpio) && touch $@

    # ── musl ─────────────────────────────────────────────────────────────────
    # Each component is built in a work folder of its own under build/obj by
    # one stamp rule, and its outputs are installed into build/obj/bundles/
    # only when their content changed, so the edition image rebuilds only for
    # new bytes (R13 to R15). No step writes under a vendor src/ (R8). The
    # settings of each component are in a file that changes only when they do.
    SETTINGS       := $(OBJ)/settings
    MUSL_SRC       := vendor/libraries/org.libc.musl/src
    MUSL_WORK      := $(OBJ)/musl
    MUSL_PREFIX     = $(CURDIR)/$(MUSL_WORK)/prefix
    MUSL_SYSLIBDIR  = $(call library_bundle,$(MUSL_BUNDLE),$(MUSL_ABI_MAJOR))
    MUSL_GCC        = $(MUSL_PREFIX)/bin/musl-gcc
    # The bundle's files: what the stamp rule builds, and the manifest, which
    # is copied from src/.
    MUSL_BUILT     := libc.so:0755 COPYRIGHT:0644
    MUSL_FILES     := $(MUSL_BUILT) manifest.kdl:0644
    MUSL_OUTPUTS   := $(call bundle_inputs,$(MUSL_BUNDLE),$(MUSL_BUILT))

    include $(MUSL_SRC_DIR)/build.mk
    $(MUSL_BUNDLE)_ABI_MAJOR := $(MUSL_ABI_MAJOR)

    # Without the tree's own place, so that moving the tree changes nothing.
    define SETTINGS_MUSL
$(subst $(CURDIR)/,,$(MUSL_CONFIGURE_ARGS))
    endef

    $(SETTINGS):
	mkdir -p $@

    $(SETTINGS)/musl: FORCE | $(SETTINGS)
	$(file >$@.new,$(SETTINGS_MUSL))
	$(INSTALL_NEW)

    # Configured and built out of tree in the store's stage, which its install
    # goes under, with the loader link, which it would put at the syslibdir,
    # in the prefix too (R42, R43). The entry is the prefix; the bundle's files
    # are installed from it.
    define MUSL_SCRIPT
here=$$(pwd) src=$$1; shift; cd "$$STORE_BUILD" && "$$here/$$src/configure" "$$@" >/dev/null && $(MAKE) >/dev/null && $(MAKE) install DESTDIR="$$DESTDIR" syslibdir="$$STORE_PREFIX/syslib" >/dev/null
    endef

    $(call stamped,musl): $(MUSL_SRC)/.get-version $(MUSL_SRC_DIR)/build.mk \
        $(SETTINGS)/musl $(foreach f,$(MUSL_OUTPUTS),$(call missing,$(f)))
	mkdir -p $(MUSL_WORK) $(BUNDLES)/$(MUSL_BUNDLE) $(dir $@)
	$(call target_build,musl,$(call pin_of,$(MUSL_SRC)) \
		$(MUSL_SRC_DIR)/build.mk $(SETTINGS)/musl,$(CC) make) \
		sh -c '$(MUSL_SCRIPT)' sh $(MUSL_SRC) $(MUSL_CONFIGURE_ARGS)
	cp $(MUSL_PREFIX)/lib/libc.so $(BUNDLES)/$(MUSL_BUNDLE)/libc.so.new
	cp $(MUSL_SRC)/COPYRIGHT $(BUNDLES)/$(MUSL_BUNDLE)/COPYRIGHT.new
	$(call INSTALL_TO,$(BUNDLES)/$(MUSL_BUNDLE)/libc.so)
	$(call INSTALL_TO,$(BUNDLES)/$(MUSL_BUNDLE)/COPYRIGHT)

    $(MUSL_OUTPUTS): $(call stamped,musl)
	$(NO_COMMAND)

    # The file our side of each bundle holds, copied with no build: a static
    # pattern rule for each kind, whose stem is the bundle's id, as a pattern
    # rule can't span the kind's folder (internal code has no manifest).
    kind_bundles = $(patsubst $(1)/%,%,$(filter $(1)/%,$(KIND_MAP)))
    define manifest_copy
    $(foreach b,$(call kind_bundles,$(1)),$(BUNDLES)/$(b)/manifest.kdl): $(BUNDLES)/%/manifest.kdl: $(dir $(call src_dir,$(firstword $(call kind_bundles,$(1)))))%/manifest.kdl
	mkdir -p $$(dir $$@)
	cp $$< $$@.new
	$$(INSTALL_NEW)
    endef
    $(foreach k,$(filter-out internal,$(sort $(patsubst %/,%,$(dir $(KIND_MAP))))),$(eval $(call manifest_copy,$(k))))

    # ── Bash ─────────────────────────────────────────────────────────────────
    # Linked dynamically against the musl just built. The shell's PATH is its
    # bundle and the toybox bundle, which the build gives Bash as its defaults.
    BASH_SRC         := vendor/commands/org.gnu.bash/src
    BASH_WORK        := $(OBJ)/bash
    BASH_PREFIX       = $(CURDIR)/$(BASH_WORK)/prefix
    BASH_BUNDLE_PATH  = $(call command_bundle,$(BASH_BUNDLE))
    SHELL_PATH       := $(subst $(space),:,$(foreach b,\
        $(SHELL_PATH_BUNDLES),$(call command_bundle,$(b))))
    # The bundle's files: what the stamp rule builds, and what is copied from
    # src/ (the manifest has the rule above).
    BASH_BUILT       := $(BASH_COMMAND):0755 COPYING:0644
    BASH_COPIES      := $(BASH_PROFILE):0644 $(BASH_TERMCAP):0644
    BASH_FILES       := $(BASH_BUILT) manifest.kdl:0644 $(BASH_COPIES)
    BASH_OUTPUTS     := $(call bundle_inputs,$(BASH_BUNDLE),$(BASH_BUILT))
    BASH_COPIED      := $(call bundle_inputs,$(BASH_BUNDLE),$(BASH_COPIES))

    include $(BASH_SRC_DIR)/build.mk

    define SETTINGS_BASH
$(BASH_CONFIGURE_ARGS) $(BASH_CONFIGURE_CACHE) $(BASH_CPPFLAGS) $(BASH_CFLAGS) $(BASH_LDFLAGS) $(subst $(CURDIR)/,,$(MUSL_GCC))
    endef

    $(SETTINGS)/bash: FORCE | $(SETTINGS)
	$(file >$@.new,$(SETTINGS_BASH))
	$(INSTALL_NEW)

    # In a fresh tree every time, so Bash's build counter stays at 1 and
    # BASH_VERSION is the same (R10): the store's stage is empty for each
    # build. The shell is the entry's one file.
    define BASH_SCRIPT
here=$$(pwd) src=$$1; shift; cd "$$STORE_BUILD" && "$$here/$$src/configure" "$$@" >/dev/null && $(MAKE) >/dev/null && mkdir -p "$$DESTDIR$$STORE_PREFIX" && cp bash "$$DESTDIR$$STORE_PREFIX/bash"
    endef

    $(call stamped,bash): $(BASH_SRC)/.get-version $(BASH_SRC_DIR)/build.mk \
        $(SETTINGS)/bash $(call stamped,musl) \
        $(foreach f,$(BASH_OUTPUTS),$(call missing,$(f)))
	mkdir -p $(BASH_WORK) $(BUNDLES)/$(BASH_BUNDLE) $(dir $@)
	$(call target_build,bash,$(call pin_of,$(BASH_SRC)) \
		$(BASH_SRC_DIR)/build.mk $(SETTINGS)/bash,make,\
		$(call stamped,musl)) sh -c '$(BASH_SCRIPT)' sh $(BASH_SRC) \
		$(BASH_CONFIGURE_ARGS) CC=$(MUSL_GCC) CFLAGS="$(BASH_CFLAGS)" \
		LDFLAGS="$(BASH_LDFLAGS)" CPPFLAGS="$(BASH_CPPFLAGS)" \
		$(BASH_CONFIGURE_CACHE)
	cp $(BASH_PREFIX)/bash $(BUNDLES)/$(BASH_BUNDLE)/$(BASH_COMMAND).new
	cp $(BASH_SRC)/COPYING $(BUNDLES)/$(BASH_BUNDLE)/COPYING.new
	$(call INSTALL_TO,$(BUNDLES)/$(BASH_BUNDLE)/$(BASH_COMMAND))
	$(call INSTALL_TO,$(BUNDLES)/$(BASH_BUNDLE)/COPYING)

    $(BASH_OUTPUTS): $(call stamped,bash)
	$(NO_COMMAND)

    $(BASH_COPIED): $(BUNDLES)/$(BASH_BUNDLE)/%: $(BASH_SRC_DIR)/%
	mkdir -p $(dir $@)
	cp $< $@.new
	$(INSTALL_NEW)

    # ── Kernel headers and toybox ────────────────────────────────────────────
    # toybox builds against the vendored kernel's UAPI headers, installed here
    # with their own kbuild tree, so they share no folder with the kernel's
    # rule when both build at once. headers_install needs no .config.
    KHEADERS := $(OBJ)/kernel-headers/prefix

    define KHEADERS_SCRIPT
src=$$1 arch=$$2; $(MAKE) -C "$$src" O="$$STORE_BUILD" ARCH="$$arch" headers_install INSTALL_HDR_PATH="$$DESTDIR$$STORE_PREFIX" >/dev/null
    endef

    $(call stamped,kernel-headers): $(KSRC)/.get-version \
        $(call missing,$(KHEADERS)/include)
	mkdir -p $(OBJ)/kernel-headers $(dir $@)
	$(call target_build,kernel-headers,$(call pin_of,$(KSRC)),$(CC) gcc make) \
		sh -c '$(KHEADERS_SCRIPT)' sh $(KSRC) $(ARCH)

    # toybox builds in its source folder, so it builds a copy, stamp and
    # record included, to which only our config is added (R8). Its
    # allnoconfig takes the config as the set of applets to enable. HOSTCC is
    # the container's own compiler for toybox's host tools, and STRIP the
    # cross strip, as the container's is not for x86_64.
    TOYBOX_SRC     := vendor/commands/net.landley.toybox/src
    TOYBOX_WORK    := $(OBJ)/toybox
    TOYBOX_PREFIX   = $(CURDIR)/$(TOYBOX_WORK)/prefix
    TOYBOX_CONFIG  := $(TOYBOX_SRC_DIR)/config
    TOYBOX_APPLETS := $(OBJ)/toybox-applets
    TOYBOX_ARGS     = CC=$(MUSL_GCC) HOSTCC=gcc STRIP=$(CROSS_COMPILE)strip \
        CFLAGS="-isystem $(CURDIR)/$(KHEADERS)/include"
    # The bundle's files: what the stamp rule builds, and the manifest. The
    # list of applets is no bundle file: it names the links the image makes.
    TOYBOX_BUILT   := toybox:0755 LICENSE:0644
    TOYBOX_FILES   := $(TOYBOX_BUILT) manifest.kdl:0644
    TOYBOX_OUTPUTS := $(call bundle_inputs,$(TOYBOX_BUNDLE),$(TOYBOX_BUILT)) \
        $(TOYBOX_APPLETS)

    define SETTINGS_TOYBOX
$(subst $(CURDIR)/,,$(TOYBOX_ARGS))
    endef

    $(SETTINGS)/toybox: FORCE | $(SETTINGS)
	$(file >$@.new,$(SETTINGS_TOYBOX))
	$(INSTALL_NEW)

    # Built in a copy of the sources in the store's stage, which gets our
    # config only (R8); the entry holds the program, its licence and the list
    # of its applets.
    define TOYBOX_SCRIPT
src=$$1 config=$$2; shift 2; here=$$(pwd); cp -a "$$src/." "$$STORE_BUILD/" && cd "$$STORE_BUILD" && $(MAKE) allnoconfig KCONFIG_ALLCONFIG="$$here/$$config" >/dev/null && $(MAKE) "$$@" >/dev/null && $(MAKE) install_flat PREFIX="$$STORE_BUILD/links" >/dev/null && mkdir -p "$$DESTDIR$$STORE_PREFIX" && cp toybox LICENSE "$$DESTDIR$$STORE_PREFIX/" && ls links | grep -vx toybox >"$$DESTDIR$$STORE_PREFIX/applets"
    endef

    $(call stamped,toybox): $(TOYBOX_SRC)/.get-version $(TOYBOX_CONFIG) \
        $(SETTINGS)/toybox $(call stamped,musl) $(call stamped,kernel-headers) \
        $(foreach f,$(TOYBOX_OUTPUTS),$(call missing,$(f)))
	mkdir -p $(TOYBOX_WORK) $(BUNDLES)/$(TOYBOX_BUNDLE) $(dir $@)
	$(call target_build,toybox,$(call pin_of,$(TOYBOX_SRC)) $(TOYBOX_CONFIG) \
		$(SETTINGS)/toybox,gcc $(CROSS_COMPILE)strip make,\
		$(call stamped,musl) $(call stamped,kernel-headers)) \
		sh -c '$(TOYBOX_SCRIPT)' sh $(TOYBOX_SRC) $(TOYBOX_CONFIG) $(TOYBOX_ARGS)
	cp $(TOYBOX_PREFIX)/toybox $(BUNDLES)/$(TOYBOX_BUNDLE)/toybox.new
	cp $(TOYBOX_PREFIX)/LICENSE $(BUNDLES)/$(TOYBOX_BUNDLE)/LICENSE.new
	cp $(TOYBOX_PREFIX)/applets $(TOYBOX_APPLETS).new
	$(call INSTALL_TO,$(BUNDLES)/$(TOYBOX_BUNDLE)/toybox)
	$(call INSTALL_TO,$(BUNDLES)/$(TOYBOX_BUNDLE)/LICENSE)
	$(call INSTALL_TO,$(TOYBOX_APPLETS))

    $(TOYBOX_OUTPUTS): $(call stamped,toybox)
	$(NO_COMMAND)

    # ── C++ toolchain (R1, R2, R6, R40) ───────────────────────────────────────
    # The build image's Clang 18, driven by generated config files so every
    # build system takes one compiler command, against a sysroot assembled from
    # musl's prefix, the kernel's UAPI headers and the GCC files of the
    # architecture's cross GCC, and linked with binutils' ld. Each component
    # that others build against publishes a digest of what they see, installed
    # only when its bytes change, and the others depend on it (R14).
    DIGESTS          := $(OBJ)/digests
    TOOLCHAIN        := $(OBJ)/toolchain
    SYSROOT          := $(CURDIR)/$(TOOLCHAIN)/sysroot
    TOOLCHAIN_TRIPLE := x86_64-linux-musl
    CLANG            := clang-18
    CLANGXX          := clang++-18
    BINUTILS_LD      := $(shell command -v $(CROSS_COMPILE)ld)
    # The GCC files Clang's driver needs, in the folder the cross GCC keeps
    # them. --gcc-install-dir must name a folder holding crtbegin.o, or the
    # driver falls back to the host's glibc headers.
    GCC_RUNTIME_DIR   := $(patsubst %/,%,$(dir $(shell $(CC) -print-file-name=libgcc.a)))
    GCC_RUNTIME_FILES := crtbegin.o crtbeginS.o crtendS.o libgcc.a libgcc_eh.a
    SYSROOT_GCC       := $(SYSROOT)/usr/lib/gcc/$(TOOLCHAIN_TRIPLE)/$(notdir $(GCC_RUNTIME_DIR))

    # What our C++ is compiled with, the native test programs too (R1, R2, R46).
    CXX_LANGUAGE := -std=c++23 -fno-exceptions -fno-rtti
    CXX_WARNINGS := -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
        -Wold-style-cast -Wnon-virtual-dtor -Woverloaded-virtual \
        -Wdocumentation -Wunused-member-function -Wunused-template -Werror

    .PHONY: _print-cxx-flags
    _print-cxx-flags:
	$(info $(CXX_LANGUAGE) $(CXX_WARNINGS))
	@:

    # The include folders and macros each C++ source is compiled with, for
    # c++ lint (lint-flags R1): a group for each kind of test program, with
    # its units' sources, for each fuzz harness, with the harness's own
    # sources, and for the speed programs, with theirs; then, named
    # build-<prefix>, for each program built with its own <prefix>_CXXFLAGS
    # over <prefix>_SOURCES, which c++ lint takes only for a source no group
    # before names, such as a program's main.cc (lint-flags R2). Each group
    # is the words `group <name> <n> <n flags> <sources>... end`, each word ending
    # in a NUL; the shell unquotes the flags as a recipe's does. One recipe
    # line a group, so no line outgrows the kernel's limit on an argument.
    LINT_KINDS = $(sort $(foreach u,$(ALL_UNITS),$(if $(call is_cxx,$(call \
        unit_kind,$(u:$(TEST_OBJ)/%=%))),$(call unit_kind,$(u:$(TEST_OBJ)/%=%)))))
    lint_kind_sources = $(foreach u,$(filter $(TEST_OBJ)/$(1).objs/%,$(ALL_UNITS)), \
        $(call unit_source,$(patsubst $(TEST_OBJ)/%.key,%,$(u))))
    define print_lint_group
    @set -- $(2); printf '%s\0' group '$(1)' "$$#" "$$@" $(foreach s,$(3),'$(s)') end

    endef
    lint_only_in = $(foreach s,$(2),$(if $(findstring $(1),$(s)),$(s)))
    lint_fuzz_sources = $(call lint_only_in,/fuzz/,$(patsubst \
        $(FUZZ_OBJ)/$(1).objs/%.key,%.cc,$($(1)_UNITS)))
    LINT_SPEED_SOURCES = $(call lint_only_in,/tests/speed/,$(SPEED_SOURCES) \
        $(SHEET_SPEED_SOURCES))
    LINT_BUILDS = $(sort $(foreach v,$(filter %_CXXFLAGS,$(.VARIABLES)),$(if \
        $(filter-out undefined,$(origin $(v:_CXXFLAGS=_SOURCES))),$(v:_CXXFLAGS=))))
    .PHONY: _print-lint-flags
    _print-lint-flags:
	$(foreach k,$(LINT_KINDS),$(call print_lint_group,$(k),$(call test_cppflags,$(k)),$(call lint_kind_sources,$(k))))
	$(foreach h,$(FUZZ_HARNESSES),$(call print_lint_group,$(h),$($(h)_CPPFLAGS),$(call lint_fuzz_sources,$(h))))
	$(call print_lint_group,speed,$(SPEED_CPPFLAGS),$(LINT_SPEED_SOURCES))
	$(foreach b,$(LINT_BUILDS),$(call print_lint_group,build-$(b),$($(b)_CXXFLAGS),$(filter %.cc,$($(b)_SOURCES))))

    # The loader every program names as its interpreter, and the flags that
    # only a link takes, kept out of the config files so that no compile warns
    # of an unused argument (R40).
    LOADER := $(call library_bundle,$(MUSL_BUNDLE),$(MUSL_ABI_MAJOR))/ld-musl-$(ARCH).so.1
    TARGET_LDFLAGS := --ld-path=$(BINUTILS_LD) -Wl,--dynamic-linker=$(LOADER) \
        -static-libgcc -Wl,--enable-new-dtags -Wl,--as-needed
    # -Wl,-rpath of the library bundle folders of the given bundle ids, and
    # -Wl,-rpath-link of their build/obj/bundles folders, where the linker
    # reads what those libraries need. $(call runpath_flags,<bundle id>...)
    runpath_flags = $(foreach b,$(1),-Wl,-rpath,$(call library_bundle,$(b),$($(b)_ABI_MAJOR)) \
        -Wl,-rpath-link,$(CURDIR)/$(BUNDLES)/$(b))

    # The C++ runtime's installed tree, which the C++ config names.
    LIBCXX_WORK   := $(OBJ)/libcxx
    LIBCXX_PREFIX := $(CURDIR)/$(LIBCXX_WORK)/prefix

    define TARGET_C_CFG
--target=$(TOOLCHAIN_TRIPLE)
--sysroot=$(SYSROOT)
--gcc-install-dir=$(SYSROOT_GCC)
-rtlib=libgcc
    endef

    # The native runtime, for the test programs the build image runs (R46).
    LIBCXX_NATIVE_WORK   := $(OBJ)/libcxx-native
    LIBCXX_NATIVE_PREFIX := $(CURDIR)/$(LIBCXX_NATIVE_WORK)/prefix

    define NATIVE_CXX_CFG
-nostdinc++
-isystem $(LIBCXX_NATIVE_PREFIX)/include/c++/v1
-L$(LIBCXX_NATIVE_PREFIX)/lib
-Wl,-rpath,$(LIBCXX_NATIVE_PREFIX)/lib
    endef

    define TARGET_CXX_CFG
@target-c.cfg
-nostdinc++
-isystem $(LIBCXX_PREFIX)/include/c++/v1
-L$(LIBCXX_PREFIX)/lib
    endef

    define MESON_CROSS_INI
[binaries]
c = ['$(CLANG)', '--config=$(CURDIR)/$(SETTINGS)/target-c.cfg']
cpp = ['$(CLANGXX)', '--config=$(CURDIR)/$(SETTINGS)/target-cxx.cfg']
ar = 'llvm-ar-18'
strip = '$(CROSS_COMPILE)strip'
pkg-config = 'pkg-config'

[host_machine]
system = 'linux'
cpu_family = 'x86_64'
cpu = 'x86_64'
endian = 'little'

[properties]
needs_exe_wrapper = true
    endef

    # The Meson native file for the libraries the native test programs link
    # (R56): the build image's own compilers, the native C++ runtime's config
    # and a link against that runtime.
    define MESON_NATIVE_INI
[binaries]
c = '$(CLANG)'
cpp = ['$(CLANGXX)', '--config=$(CURDIR)/$(SETTINGS)/native-cxx.cfg']
pkg-config = 'pkg-config'

[built-in options]
cpp_link_args = ['-stdlib=libc++']
    endef

    $(DIGESTS) $(TOOLCHAIN):
	mkdir -p $@

    # Each settings file is rewritten on every run and installed only when it
    # changed, so a change of flags rebuilds what is built with them.
    $(SETTINGS)/target-c.cfg: FORCE | $(SETTINGS)
	$(file >$@.new,$(TARGET_C_CFG))
	$(INSTALL_NEW)

    $(SETTINGS)/target-cxx.cfg: FORCE | $(SETTINGS)
	$(file >$@.new,$(TARGET_CXX_CFG))
	$(INSTALL_NEW)

    $(SETTINGS)/native-cxx.cfg: FORCE | $(SETTINGS)
	$(file >$@.new,$(NATIVE_CXX_CFG))
	$(INSTALL_NEW)

    $(SETTINGS)/meson-cross.ini: FORCE | $(SETTINGS)
	$(file >$@.new,$(MESON_CROSS_INI))
	$(INSTALL_NEW)

    $(SETTINGS)/meson-native.ini: FORCE | $(SETTINGS)
	$(file >$@.new,$(MESON_NATIVE_INI))
	$(INSTALL_NEW)

    $(SETTINGS)/toolchain: FORCE | $(SETTINGS)
	$(file >$@.new,$(GCC_RUNTIME_DIR) $(GCC_RUNTIME_FILES) $(TARGET_LDFLAGS))
	$(INSTALL_NEW)

    TOOLCHAIN_CFGS := $(addprefix $(SETTINGS)/,target-c.cfg target-cxx.cfg meson-cross.ini)

    # The sysroot, in the layout Clang's Linux driver expects for the musl
    # triple. The digest is the hash of every file in it, of the three config
    # files and of the link flags, so an edit of any of them rebuilds and
    # relinks everything built with it (R14).
    $(DIGESTS)/toolchain: $(call stamped,toolchain)
	$(NO_COMMAND)

    # The sysroot is an entry of the store, assembled in the stage: musl's
    # headers and libraries, the kernel's headers and the GCC files, which its
    # inputs are, with the digest computed after from the entry and the three
    # settings files (R42, R43).
    define SYSROOT_SCRIPT
musl=$$1 headers=$$2 gccdir=$$3 gccsub=$$4; shift 4; sys="$$DESTDIR$$STORE_PREFIX"; mkdir -p "$$sys/usr/include" "$$sys/usr/lib" "$$sys/$$gccsub" && cp -a "$$musl/include/." "$$sys/usr/include/" && cp -a "$$headers/include/." "$$sys/usr/include/" && cp -a "$$musl/lib/." "$$sys/usr/lib/" && rm -f "$$sys/usr/lib/musl-gcc.specs" && cd "$$gccdir" && cp "$$@" "$$sys/$$gccsub/"
    endef

    $(call stamped,toolchain): $(call stamped,musl) $(call stamped,kernel-headers) \
        $(SETTINGS)/toolchain $(TOOLCHAIN_CFGS) $(call missing,$(DIGESTS)/toolchain)
	mkdir -p $(TOOLCHAIN) $(DIGESTS) $(dir $@)
	$(call target_build,toolchain,$(addprefix $(GCC_RUNTIME_DIR)/,\
		$(GCC_RUNTIME_FILES)),$(CC),$(call stamped,musl) \
		$(call stamped,kernel-headers),$(SYSROOT)) sh -c '$(SYSROOT_SCRIPT)' sh \
		$(MUSL_PREFIX) $(CURDIR)/$(KHEADERS) $(GCC_RUNTIME_DIR) \
		usr/lib/gcc/$(TOOLCHAIN_TRIPLE)/$(notdir $(GCC_RUNTIME_DIR)) \
		$(GCC_RUNTIME_FILES)
	{ cd $(TOOLCHAIN) && find -H sysroot -type f | LC_ALL=C sort | xargs sha256sum \
		&& cd $(CURDIR)/$(SETTINGS) && sha256sum target-c.cfg target-cxx.cfg meson-cross.ini \
		&& printf '%s\n' '$(TARGET_LDFLAGS)'; } | sha256sum >$(DIGESTS)/toolchain.new
	$(call INSTALL_TO,$(DIGESTS)/toolchain)

    # ── Shared rules for the libraries (R14, R34) ─────────────────────────────
    # A digest of the files under the given folders of a tree: the hash of
    # their hashes, in order. $(call tree_digest,<tree>,<folder>...)
    tree_digest = (cd $(1) && find $(2) -type f | LC_ALL=C sort | xargs sha256sum \
        | sha256sum | cut -d' ' -f1)

    # A copy of a file into a bundle, installed only when its bytes changed.
    # The pin is a prerequisite too, as a re-pinned file may keep an old time.
    # $(call copy_file,<destination>,<source>,<pin>)
    define copy_file
$(1): $(2) $(3)
	mkdir -p $$(dir $$@)
	cp $$< $$@.new
	$$(INSTALL_NEW)

    endef

    # A library's licences, kept by its fragment as <path in src>:<name in the
    # bundle> words; the library is <ID>, such as LIBCXX, and its source folder
    # <ID>_SRC. Each has a copy rule.
    licence_dest   = $(BUNDLES)/$($(1)_BUNDLE)/$(word 2,$(subst :, ,$(2)))
    licence_source = $($(1)_SRC)/$(word 1,$(subst :, ,$(2)))
    licence_files  = $(foreach l,$($(1)_LICENCES),$(call licence_dest,$(1),$(l)))
    copy_licences  = $(foreach l,$($(1)_LICENCES),$(eval $(call copy_file,\
        $(call licence_dest,$(1),$(l)),$(call licence_source,$(1),$(l)),\
        $($(1)_SRC)/.get-version)))

    # The files of a library's bundle: the library, its licences and the
    # manifest, as <name>:<mode> words. $(call library_files,<ID>)
    library_files = $($(1)_LIB):0755 \
        $(foreach l,$($(1)_LICENCES),$(word 2,$(subst :, ,$(l))):0644) manifest.kdl:0644

    # ── C++ runtime (R4, R5) ──────────────────────────────────────────────────
    # LLVM's libc++ with libc++abi, built out of tree from the pinned
    # llvm-project with the build image's Clang 18 and installed as one shared
    # library. Its settings file holds every option and flag the
    # CMake run gets, so an edit to one rebuilds it, and a change to the
    # toolchain's digest does too (R14).
    LIBCXX_SRC     := vendor/libraries/$(LIBCXX_BUNDLE)/src

    include $(LIBCXX_SRC_DIR)/build.mk
    $(LIBCXX_BUNDLE)_ABI_MAJOR := $(LIBCXX_ABI_MAJOR)
    LIBCXX_FILES               := $(call library_files,LIBCXX)
    $(LIBCXX_BUNDLE)_FILES     := $(LIBCXX_FILES)
    LIBCXX_DIGEST := $(DIGESTS)/libcxx
    $(LIBCXX_BUNDLE)_DIGEST := $(LIBCXX_DIGEST)
    LIBCXX_OUTPUTS := $(call bundle_inputs,$(LIBCXX_BUNDLE),$(LIBCXX_LIB))

    $(call copy_licences,LIBCXX)

    # The target compiler is Clang with the toolchain's C config (both
    # languages, as libc++ is built without its own headers), linked with
    # binutils' ld and libgcc statically.
    LIBCXX_TARGET_FLAGS := -DCMAKE_C_COMPILER=$(CLANG) -DCMAKE_CXX_COMPILER=$(CLANGXX) \
        -DCMAKE_C_FLAGS=--config=$(CURDIR)/$(SETTINGS)/target-c.cfg \
        -DCMAKE_CXX_FLAGS=--config=$(CURDIR)/$(SETTINGS)/target-c.cfg \
        -DCMAKE_EXE_LINKER_FLAGS="--ld-path=$(BINUTILS_LD)" \
        -DCMAKE_SHARED_LINKER_FLAGS="--ld-path=$(BINUTILS_LD) -static-libgcc"

    # Without the tree's own place, so that moving the tree changes nothing.
    define SETTINGS_LIBCXX
$(subst $(CURDIR)/,,$(LIBCXX_CMAKE_OPTIONS) $(LIBCXX_TARGET_OPTIONS) $(LIBCXX_TARGET_FLAGS))
    endef

    $(SETTINGS)/libcxx: FORCE | $(SETTINGS)
	$(file >$@.new,$(SETTINGS_LIBCXX))
	$(INSTALL_NEW)

    $(LIBCXX_DIGEST): $(call stamped,libcxx)
	$(NO_COMMAND)

    # CMake in the store's stage, with the target's compilers and flags, which
    # installs under the stage's prefix: its `include` and `lib` are what the
    # digest covers and the library is what the bundle holds (R42, R43). The
    # toolchain's digest is an input, as the sysroot and the config files it
    # covers decide what the build sees.
    define LIBCXX_SCRIPT
src=$$1; shift; cmake -G Ninja -S "$$src/runtimes" -B "$$STORE_BUILD" -DCMAKE_INSTALL_PREFIX="$$STORE_PREFIX" "$$@" >/dev/null && ninja -C "$$STORE_BUILD" install-cxx install-cxx-headers >/dev/null
    endef

    $(call stamped,libcxx): $(LIBCXX_SRC)/.get-version $(LIBCXX_SRC_DIR)/build.mk \
        $(SETTINGS)/libcxx $(DIGESTS)/toolchain \
        $(foreach f,$(LIBCXX_OUTPUTS),$(call missing,$(f))) $(call missing,$(LIBCXX_DIGEST))
	mkdir -p $(LIBCXX_WORK) $(BUNDLES)/$(LIBCXX_BUNDLE) $(DIGESTS) $(dir $@)
	$(call target_build,libcxx,$(call pin_of,$(LIBCXX_SRC)) \
		$(LIBCXX_SRC_DIR)/build.mk $(SETTINGS)/libcxx $(DIGESTS)/toolchain,\
		$(CLANG) $(CLANGXX) cmake ninja $(CROSS_COMPILE)ld) \
		sh -c '$(LIBCXX_SCRIPT)' sh $(LIBCXX_SRC) $(LIBCXX_TARGET_FLAGS) \
		$(LIBCXX_CMAKE_OPTIONS) $(LIBCXX_TARGET_OPTIONS)
	cp $(LIBCXX_PREFIX)/lib/$(LIBCXX_LIB) $(BUNDLES)/$(LIBCXX_BUNDLE)/$(LIBCXX_LIB).new
	$(call INSTALL_TO,$(BUNDLES)/$(LIBCXX_BUNDLE)/$(LIBCXX_LIB))
	$(call tree_digest,$(LIBCXX_PREFIX),include lib) >$(LIBCXX_DIGEST).new
	$(call INSTALL_TO,$(LIBCXX_DIGEST))

    $(LIBCXX_OUTPUTS): $(call stamped,libcxx)
	$(NO_COMMAND)

    # The native runtime: the same source and options for the image's own
    # architecture and C library, on the pin, the fragment and its settings
    # alone (R14). Nothing in _compile depends on it: the native test programs
    # do (R46).
    $(SETTINGS)/libcxx-native: FORCE | $(SETTINGS)
	$(file >$@.new,$(LIBCXX_CMAKE_OPTIONS) $(LIBCXX_NATIVE_OPTIONS))
	$(INSTALL_NEW)

    # One build through the store (shared-store R19, R20), as `$(STORE_BUILD)
    # --name <name> --prefix <link> --stamp <stamp> <what its key covers> --
    # <command>`: a miss runs the command once in a stage, with STORE_PREFIX,
    # DESTDIR and STORE_BUILD in its environment, and publishes what it
    # installs; every run, the prefix becomes a link to the entry and the
    # stamp holds its key. Deferred (=) because STORE is set below.
    STORE_BUILD = $(PYBIN)/python -m tools.store --store $(STORE) build
    # The folder of a vendor package, from its sources' folder, holds its get.sh,
    # the pin the key covers.
    pin_of = $(patsubst %/src,%,$(1))/get.sh

    # The `build` command of a target build's stamp rule (R42 to R45):
    # $(call target_build,<name>,<files its key covers>,<tools it runs>,<stamps
    # of the builds it builds on>,<prefix link>), which the recipe follows with
    # the command's own words. The prefix is $(OBJ)/<name>/prefix unless given.
    # The line is a recursive one, so a sub-make of the command shares make's
    # jobs (R44), except in a dry run, which would run it: make's flags, in
    # their first word when they are letters, say whether it is one.
    # Deferred (=) because $@ is the stamp's.
    target_prefix = $(CURDIR)/$(OBJ)/$(1)/prefix
    dry_run = $(findstring n,$(filter-out -%,$(firstword $(MAKEFLAGS))))
    target_build = $(if $(dry_run),,+)$(STORE_BUILD) --name $(1) \
        --prefix $(or $(5),$(call target_prefix,$(1))) --stamp $@ \
        $(foreach f,$(2),--input $(f)) $(foreach t,$(3),--tool $(t)) \
        $(foreach s,$(4),--after $(s)) --

    # A trimmed entry makes the stamp that names it out of date (R44).
    -include $(wildcard $(OBJ)/stamps/*.entry.d)

    # The CMake run and the install of the native runtime, for the store: its
    # arguments are the sources' folder, the two compilers and the options.
    define LIBCXX_NATIVE_SCRIPT
src=$$1 cc=$$2 cxx=$$3; shift 3; cmake -G Ninja -S "$$src/runtimes" -B "$$STORE_BUILD" -DCMAKE_INSTALL_PREFIX="$$STORE_PREFIX" -DCMAKE_C_COMPILER="$$cc" -DCMAKE_CXX_COMPILER="$$cxx" "$$@" >/dev/null && ninja -C "$$STORE_BUILD" install-cxx install-cxx-headers >/dev/null
    endef

    $(call stamped,libcxx-native): $(LIBCXX_SRC)/.get-version $(LIBCXX_SRC_DIR)/build.mk \
        $(SETTINGS)/libcxx-native $(call missing,$(LIBCXX_NATIVE_PREFIX)/lib/$(LIBCXX_LIB))
	mkdir -p $(dir $@)
	$(STORE_BUILD) --name libcxx-native --prefix $(LIBCXX_NATIVE_PREFIX) --stamp $@ \
		--input $(call pin_of,$(LIBCXX_SRC)) --input $(LIBCXX_SRC_DIR)/build.mk \
		--input $(SETTINGS)/libcxx-native --tool $(CLANG) --tool $(CLANGXX) \
		--tool cmake --tool ninja -- sh -c '$(LIBCXX_NATIVE_SCRIPT)' sh \
		$(LIBCXX_SRC) $(CLANG) $(CLANGXX) $(LIBCXX_CMAKE_OPTIONS) $(LIBCXX_NATIVE_OPTIONS)

    .PHONY: _libcxx-native
    _libcxx-native: $(call stamped,libcxx-native) $(SETTINGS)/native-cxx.cfg

    # config-service R2, R62: each file of <bundle>/tests/compile-fail/ must fail
    # to compile, with a diagnostic that names what its `expect:` line says.
    .PHONY: _compile-fail
    _compile-fail: $(NATIVE_CXX_DEPS) $(PATHS_H)
	sh scripts/on-commit/4-compile/lib/check-compile-fail.sh $(CONFIG_SRC_DIR)/tests/compile-fail \
		$(TEST_CXX) $(TEST_CXXFLAGS) -I$(CONFIG_SRC_DIR)

    .PHONY: _libcxx
    _libcxx: $(LIBCXX_DIGEST) $(LIBCXX_OUTPUTS) $(call licence_files,LIBCXX) \
        $(BUNDLES)/$(LIBCXX_BUNDLE)/manifest.kdl

    # ── Our libudev (R1, R14, R17) ────────────────────────────────────────────
    # Each C++ source is compiled with the target's C++ flags, position
    # independent and with hidden symbols, and the objects are linked into
    # the library with a version script that exports exactly the names in
    # libudev.map. -MMD leaves out the sysroot's and libc++'s headers, so each
    # object also follows the toolchain's and libc++'s digests, and a flags
    # file installed only when the flags change. The prefix holds what libinput
    # builds against: the header, the library and its pkg-config file.
    UDEV_WORK      := $(OBJ)/udev
    UDEV_PREFIX    := $(CURDIR)/$(UDEV_WORK)/prefix
    include $(UDEV_SRC_DIR)/build.mk
    UDEV_FILE      := $(BUNDLES)/$(UDEV_BUNDLE)/$(UDEV_LIB)
    UDEV_FILES     := $(UDEV_LIB):0755 manifest.kdl:0644
    $(UDEV_BUNDLE)_ABI_MAJOR := $(UDEV_ABI_MAJOR)
    $(UDEV_BUNDLE)_PREFIX    := $(UDEV_PREFIX)
    $(UDEV_BUNDLE)_DIGEST    := $(DIGESTS)/udev
    $(UDEV_BUNDLE)_FILES     := $(UDEV_FILES)

    UDEV_SOURCES := $(call src_wildcard,$(UDEV_SRC_DIR)/*/*.cc)
    UDEV_OBJECTS := $(patsubst $(UDEV_SRC_DIR)/%.cc,$(UDEV_WORK)/%.key,$(UDEV_SOURCES))
    CXX_TARGET_DRIVER = $(CLANGXX) --config=$(CURDIR)/$(SETTINGS)/target-cxx.cfg
    CXX_TARGET        = $(CXX_TARGET_DRIVER) $(CXX_LANGUAGE) $(CXX_WARNINGS) -O2
    UDEV_CXXFLAGS := -fPIC -fvisibility=hidden -I$(UDEV_SRC_DIR) \
        -I$(SERVICE_KIT_SRC_DIR) -I$(OBJ)/include
    UDEV_FLAGS_FILE := $(OBJ)/udev-flags
    # What the link takes after the objects: the C++ runtime alone, as the
    # library is not linked against it by its default libraries.
    UDEV_LINK_LIBS ?= -nostdlib++ -lc++

    $(UDEV_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(UDEV_CXXFLAGS))
	$(INSTALL_NEW)

    UDEV_OBJECT_DEPS := $(UDEV_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(UDEV_WORK)/%.key: $(UDEV_SRC_DIR)/%.cc $(UDEV_OBJECT_DEPS) | $(PATHS_H)
	$(unit_compile) $(CXX_TARGET) $(UDEV_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(UDEV_WORK)/*/*.d)

    $(DIGESTS)/udev: $(call stamped,udev)
	$(NO_COMMAND)

    $(UDEV_FILE): $(call stamped,udev)
	$(NO_COMMAND)

    UDEV_KEY := $(call stamped,udev).key

    $(call stamped,udev).key: $(UDEV_OBJECTS) $(UDEV_SRC_DIR)/libudev.map \
        $(UDEV_SRC_DIR)/build.mk \
        $(DIGESTS)/toolchain $(LIBCXX_DIGEST) $(call missing,$(UDEV_WORK)/libudev)
	$(call program_link,$@,$(UDEV_WORK)/libudev,$(call digest_text,\
		$(UDEV_SRC_DIR)/libudev.map $(DIGESTS)/toolchain $(LIBCXX_DIGEST))) \
		$(CXX_TARGET_DRIVER) -shared -Wl,-soname,$(UDEV_LIB) \
		-Wl,--version-script=$(UDEV_SRC_DIR)/libudev.map $(TARGET_LDFLAGS) \
		$(call runpath_flags,$(UDEV_LINKS)) $(UDEV_OBJECTS) $(UDEV_LINK_LIBS)

    $(call stamped,udev): $(UDEV_KEY) $(UDEV_SRC_DIR)/libudev.h \
        $(UDEV_SRC_DIR)/build.mk $(call missing,$(UDEV_FILE)) $(call missing,$(DIGESTS)/udev)
	mkdir -p $(BUNDLES)/$(UDEV_BUNDLE) $(UDEV_PREFIX)/include \
		$(UDEV_PREFIX)/lib/pkgconfig $(DIGESTS) $(dir $@)
	cp -L $(UDEV_WORK)/libudev $(UDEV_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(UDEV_FILE).new
	$(call INSTALL_TO,$(UDEV_FILE))
	cp $(UDEV_FILE) $(UDEV_PREFIX)/lib/$(UDEV_LIB)
	ln -sf $(UDEV_LIB) $(UDEV_PREFIX)/lib/libudev.so
	cp $(UDEV_SRC_DIR)/libudev.h $(UDEV_PREFIX)/include/libudev.h
	printf '%s\n' 'prefix=$(UDEV_PREFIX)' 'libdir=$${prefix}/lib' \
		'includedir=$${prefix}/include' '' 'Name: libudev' \
		'Description: Solibre libudev' 'Version: $(UDEV_VERSION)' \
		'Libs: -L$${libdir} -ludev' 'Cflags: -I$${includedir}' \
		>$(UDEV_PREFIX)/lib/pkgconfig/libudev.pc
	$(call tree_digest,$(UDEV_PREFIX),include lib) >$(DIGESTS)/udev.new
	$(call INSTALL_TO,$(DIGESTS)/udev) && touch $@

    .PHONY: _udev
    _udev: $(DIGESTS)/udev $(UDEV_FILE) $(BUNDLES)/$(UDEV_BUNDLE)/manifest.kdl

    # The library imports only what it may (R17): it prints and exits nothing.
    .PHONY: _udev-imports
    _udev-imports: $(UDEV_FILE)
	scripts/on-audit/imports/check-udev-imports.sh $(CROSS_COMPILE)nm $(UDEV_FILE)

    # ── Our KDL parser (R55) ──────────────────────────────────────────────────
    # The parser's sources, compiled with the target's C++ flags and archived
    # into libkdl.a, which the display core links. Its objects follow the
    # toolchain's and libc++'s digests, whose headers they read, and a flags
    # file installed only when the flags change. The archive is written again
    # only when an object changed.
    KDL_WORK       := $(OBJ)/kdl
    KDL_LIB        := $(KDL_WORK)/libkdl.a
    KDL_SOURCES    := $(wildcard $(KDL_SRC_DIR)/core/*.cc)
    KDL_OBJECTS    := $(patsubst $(KDL_SRC_DIR)/%.cc,$(KDL_WORK)/%.key,$(KDL_SOURCES))
    KDL_CXXFLAGS   := -I$(KDL_SRC_DIR)
    KDL_FLAGS_FILE := $(OBJ)/kdl-flags

    $(KDL_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(KDL_CXXFLAGS))
	$(INSTALL_NEW)

    KDL_OBJECT_DEPS := $(KDL_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(KDL_WORK)/%.key: $(KDL_SRC_DIR)/%.cc $(KDL_OBJECT_DEPS)
	$(unit_compile) $(CXX_TARGET) $(KDL_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(KDL_WORK)/*/*.d)

    KDL_KEY := $(KDL_WORK)/libkdl.key

    $(KDL_KEY): $(KDL_OBJECTS) $(call missing,$(KDL_LIB))
	$(call program_link,$@,$(KDL_LIB),--archive) $(CROSS_COMPILE)ar rcsD $(KDL_OBJECTS)

    .PHONY: _kdl
    _kdl: $(KDL_KEY)

    # ── The service kit (config-service R42, R45, R46, R52, R53) ───────────────
    # The edges the display core and the config service share,
    # compiled with the target's C++ flags and archived into libservicekit.a,
    # as the KDL parser is. Its objects follow the toolchain's and libc++'s
    # digests, whose headers they read, and a flags file installed only when
    # the flags change.
    KIT_WORK       := $(OBJ)/service-kit
    KIT_LIB        := $(KIT_WORK)/libservicekit.a
    KIT_SOURCES    := $(wildcard $(SERVICE_KIT_SRC_DIR)/kit/*.cc)
    KIT_OBJECTS    := $(patsubst $(SERVICE_KIT_SRC_DIR)/%.cc,$(KIT_WORK)/%.key,$(KIT_SOURCES))
    KIT_CXXFLAGS   := -I$(SERVICE_KIT_SRC_DIR)
    KIT_FLAGS_FILE := $(OBJ)/service-kit-flags

    $(KIT_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(KIT_CXXFLAGS))
	$(INSTALL_NEW)

    KIT_OBJECT_DEPS := $(KIT_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(KIT_WORK)/%.key: $(SERVICE_KIT_SRC_DIR)/%.cc $(KIT_OBJECT_DEPS)
	$(unit_compile) $(CXX_TARGET) $(KIT_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(KIT_WORK)/*/*.d)

    KIT_KEY := $(KIT_WORK)/libservicekit.key

    $(KIT_KEY): $(KIT_OBJECTS) $(call missing,$(KIT_LIB))
	$(call program_link,$@,$(KIT_LIB),--archive) $(CROSS_COMPILE)ar rcsD $(KIT_OBJECTS)

    .PHONY: _service-kit
    _service-kit: $(KIT_KEY)

    # ── The config library (config-service R59) ────────────────────────────────
    # libconfig.a, the client side of the config bundle: its core and sys
    # layers, which include no KDL, compiled with the target's C++ flags and
    # archived as the service kit is. An app links it, then libservicekit.a,
    # and nothing else; a small app (<bundle>/tests/link/app.cc) is linked
    # that way, and the link is the check. The flags go in a file installed
    # only when they change, so an object follows them and the toolchain's and
    # libc++'s digests.
    CONFIG_WORK       := $(OBJ)/config
    CONFIG_LINKS      := $(LIBCXX_BUNDLE)
    CONFIG_LIB        := $(CONFIG_WORK)/libconfig.a
    CONFIG_SOURCES    := $(wildcard $(CONFIG_SRC_DIR)/core/*.cc $(CONFIG_SRC_DIR)/sys/*.cc)
    CONFIG_OBJECTS    := $(patsubst $(CONFIG_SRC_DIR)/%.cc,$(CONFIG_WORK)/%.key,$(CONFIG_SOURCES))
    CONFIG_CXXFLAGS   := -I$(CONFIG_SRC_DIR) -I$(KDL_SRC_DIR) -I$(SERVICE_KIT_SRC_DIR) \
        -I$(SANDBOX_SRC_DIR) -I$(OBJ)/include \
        -DSOLIBRE_CONFIG_BUNDLE='"$(CONFIG_BUNDLE)"' \
        -DSOLIBRE_DISPLAY_BUNDLE='"$(DISPLAY_BUNDLE)"' \
        -DSOLIBRE_ACCOUNTS_BUNDLE='"$(ACCOUNTS_BUNDLE)"' \
        -DSOLIBRE_PINNED_PLACES_BUNDLE='"$(PINNED_PLACES_BUNDLE)"'
    CONFIG_FLAGS_FILE := $(OBJ)/config-flags
    CONFIG_LINK_LIBS  ?= -nostdlib++ -lc++

    $(CONFIG_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(CONFIG_CXXFLAGS))
	$(INSTALL_NEW)

    CONFIG_OBJECT_DEPS := $(CONFIG_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(CONFIG_WORK)/%.key: $(CONFIG_SRC_DIR)/%.cc $(CONFIG_OBJECT_DEPS) | $(PATHS_H) $(IDENTITIES_H)
	$(unit_compile) $(CXX_TARGET) $(CONFIG_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(CONFIG_WORK)/*/*.d $(CONFIG_WORK)/*/*/*.d)

    CONFIG_KEY := $(CONFIG_WORK)/libconfig.key

    $(CONFIG_KEY): $(CONFIG_OBJECTS) $(call missing,$(CONFIG_LIB))
	$(call program_link,$@,$(CONFIG_LIB),--archive) $(CROSS_COMPILE)ar rcsD $(CONFIG_OBJECTS)

    CONFIG_APP_SRC  := $(CONFIG_SRC_DIR)/tests/link/app.cc
    CONFIG_APP_OBJ  := $(CONFIG_WORK)/link-app.key
    CONFIG_APP_FILE := $(CONFIG_WORK)/link-app

    $(CONFIG_APP_OBJ): $(CONFIG_APP_SRC) $(CONFIG_OBJECT_DEPS) | $(PATHS_H)
	$(unit_compile) $(CXX_TARGET) $(CONFIG_CXXFLAGS) -c -o $(@:.key=.o) $<

    CONFIG_APP_KEY := $(CONFIG_WORK)/link-app-program.key
    CONFIG_APP_INPUTS = $(CONFIG_APP_OBJ) $(CONFIG_KEY) $(KIT_KEY) $(call link_digests,$(CONFIG_LINKS))

    $(CONFIG_APP_KEY): $(CONFIG_APP_INPUTS) $(call missing,$(CONFIG_APP_FILE))
	$(call program_link,$@,$(CONFIG_APP_FILE),$(call digest_text,$(call link_digests,$(CONFIG_LINKS)))) \
		$(CXX_TARGET_DRIVER) $(call library_ldflags,$(CONFIG_LINKS)) \
		$(CONFIG_APP_OBJ) $(CONFIG_LIB) $(KIT_LIB) $(CONFIG_LINK_LIBS)

    $(CONFIG_APP_FILE): $(CONFIG_APP_INPUTS)
	$(CXX_TARGET_DRIVER) $(call library_ldflags,$(CONFIG_LINKS)) -o $@ \
		$(CONFIG_APP_OBJ) $(CONFIG_LIB) $(KIT_LIB) $(CONFIG_LINK_LIBS)

    # ── The pinned-places client library (pinned-folders R25, R46) ──────────────
    # libpinnedplaces.a, the client side of its bundle: its core and sys layers
    # and the generated codec, and no object of service/ or probe/. An app
    # links it, then libservicekit.a. The flags go in a file installed only
    # when they change, as the config library's do.
    PINNED_PLACES_WORK    := $(OBJ)/pinned-places
    PINNED_PLACES_LIB     := $(PINNED_PLACES_WORK)/libpinnedplaces.a
    PINNED_PLACES_SOURCES := $(wildcard $(PINNED_PLACES_SRC_DIR)/core/*.cc \
        $(PINNED_PLACES_SRC_DIR)/sys/*.cc \
        $(PINNED_PLACES_SRC_DIR)/file_chooser/*.cc)
    PINNED_PLACES_OBJECTS := $(patsubst $(PINNED_PLACES_SRC_DIR)/%.cc,$(PINNED_PLACES_WORK)/%.key,\
        $(PINNED_PLACES_SOURCES)) \
        $(addprefix $(PINNED_PLACES_WORK)/protocol/,$(addsuffix .key,$(PINNED_PLACES_PROTOCOLS)))
    PINNED_PLACES_CXXFLAGS := -I$(PINNED_PLACES_SRC_DIR) -I$(SERVICE_KIT_SRC_DIR) \
        $(FILE_CHOOSER_INCLUDES) $(FILE_OPERATIONS_INCLUDES) \
        -I$(OBJ)/include -I$(PROTOGEN_OUT) \
        -DSOLIBRE_PINNED_PLACES_BUNDLE='"$(PINNED_PLACES_BUNDLE)"' \
        -DSOLIBRE_CONFIG_BUNDLE='"$(CONFIG_BUNDLE)"'
    # Only the two files that name another bundle's header get its folder, so
    # a stray include of the config library's `core/` or `sys/` header in any
    # other file fails to compile (the config bundle holds files of the same
    # names).
    PINNED_PLACES_OWN_FLAGS = \
        $(if $(findstring /service/config/,$@),-I$(CONFIG_SRC_DIR)) \
        $(if $(findstring /service/sandbox_rules.key,$@),-I$(SANDBOX_SRC_DIR))
    PINNED_PLACES_FLAGS_FILE := $(OBJ)/pinned-places-flags

    $(PINNED_PLACES_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(PINNED_PLACES_CXXFLAGS) -I$(CONFIG_SRC_DIR) -I$(SANDBOX_SRC_DIR))
	$(INSTALL_NEW)

    PINNED_PLACES_OBJECT_DEPS := $(PINNED_PLACES_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)
    PINNED_PLACES_ORDER := $(PATHS_H) $(IDENTITIES_H) $(PROTOGEN_HEADERS)

    $(PINNED_PLACES_WORK)/protocol/%.key: $(PROTOGEN_DIR)/%.cc $(PINNED_PLACES_OBJECT_DEPS) | $(PINNED_PLACES_ORDER)
	$(unit_compile) $(CXX_TARGET) $(PINNED_PLACES_CXXFLAGS) $(PINNED_PLACES_OWN_FLAGS) -c -o $(@:.key=.o) $<

    $(PINNED_PLACES_WORK)/%.key: $(PINNED_PLACES_SRC_DIR)/%.cc $(PINNED_PLACES_OBJECT_DEPS) | $(PINNED_PLACES_ORDER)
	$(unit_compile) $(CXX_TARGET) $(PINNED_PLACES_CXXFLAGS) $(PINNED_PLACES_OWN_FLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(PINNED_PLACES_WORK)/*/*.d $(PINNED_PLACES_WORK)/*/*/*.d)

    PINNED_PLACES_KEY := $(PINNED_PLACES_WORK)/libpinnedplaces.key

    $(PINNED_PLACES_KEY): $(PINNED_PLACES_OBJECTS) $(call missing,$(PINNED_PLACES_LIB))
	$(call program_link,$@,$(PINNED_PLACES_LIB),--archive) $(CROSS_COMPILE)ar rcsD $(PINNED_PLACES_OBJECTS)

    .PHONY: _pinned-places-lib
    _pinned-places-lib: $(PINNED_PLACES_KEY)

    # The service and the probe (R49 to R51, R60, R63). The service links the
    # core, the file layer and its own layers with the KDL parser, the kit and
    # the sandbox, and libc++ alone. The probe links the library and the kit as
    # an app does, with the file layer its commands need and the KDL parser
    # that layer reads with.
    config_objects = $(patsubst $(CONFIG_SRC_DIR)/%.cc,$(CONFIG_WORK)/%.key,$(1))
    CONFIG_CORE_OBJECTS   := $(call config_objects,$(wildcard $(CONFIG_SRC_DIR)/core/*.cc))
    CONFIG_FILE_OBJECTS   := $(call config_objects,$(wildcard $(CONFIG_SRC_DIR)/file/*.cc))
    CONFIG_SERVICE_OBJECTS := $(call config_objects,$(CONFIG_SRC_DIR)/service/main.cc \
        $(CONFIG_SRC_DIR)/service/sandbox_rules.cc \
        $(wildcard $(CONFIG_SRC_DIR)/service/core/*.cc \
        $(CONFIG_SRC_DIR)/service/sys/*.cc))
    CONFIG_PROBE_OBJECTS  := $(call config_objects,$(CONFIG_SRC_DIR)/probe/main.cc \
        $(wildcard $(CONFIG_SRC_DIR)/probe/core/*.cc \
        $(CONFIG_SRC_DIR)/probe/sys/*.cc))
    CONFIG_SERVICE_FILE    := $(BUNDLES)/$(CONFIG_BUNDLE)/$(CONFIG_SERVICE_COMMAND)
    CONFIG_PROBE_FILE     := $(BUNDLES)/$(CONFIG_BUNDLE)/$(CONFIG_PROBE_COMMAND)
    BUILD_CONFIG_SERVICE   := $(CONFIG_WORK)/service/config-service
    BUILD_CONFIG_PROBE    := $(CONFIG_WORK)/probe/config-probe

    $(CONFIG_SERVICE_FILE): $(call stamped,config-service)
	$(NO_COMMAND)

    CONFIG_SERVICE_KEY := $(call stamped,config-service).key

    $(call stamped,config-service).key: $(CONFIG_SERVICE_OBJECTS) $(CONFIG_CORE_OBJECTS) \
        $(CONFIG_FILE_OBJECTS) $(KDL_KEY) $(KIT_KEY) $(SANDBOX_LIB_KEY) \
        $(call link_digests,$(CONFIG_LINKS)) $(call missing,$(BUILD_CONFIG_SERVICE))
	$(call program_link,$@,$(BUILD_CONFIG_SERVICE),$(call digest_text,$(call link_digests,$(CONFIG_LINKS)))) \
		$(CXX_TARGET_DRIVER) $(call library_ldflags,$(CONFIG_LINKS)) \
		$(CONFIG_SERVICE_OBJECTS) $(CONFIG_CORE_OBJECTS) $(CONFIG_FILE_OBJECTS) \
		$(KDL_LIB) $(KIT_LIB) $(SANDBOX_LIB) $(CONFIG_LINK_LIBS)

    $(call stamped,config-service): $(CONFIG_SERVICE_KEY) $(call missing,$(CONFIG_SERVICE_FILE))
	mkdir -p $(dir $(CONFIG_SERVICE_FILE)) $(dir $@)
	cp -L $(BUILD_CONFIG_SERVICE) $(CONFIG_SERVICE_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(CONFIG_SERVICE_FILE).new
	$(call INSTALL_TO,$(CONFIG_SERVICE_FILE)) && touch $@

    $(CONFIG_PROBE_FILE): $(call stamped,config-probe)
	$(NO_COMMAND)

    CONFIG_PROBE_KEY := $(call stamped,config-probe).key

    $(call stamped,config-probe).key: $(CONFIG_PROBE_OBJECTS) $(CONFIG_FILE_OBJECTS) \
        $(CONFIG_KEY) $(KDL_KEY) $(KIT_KEY) $(call link_digests,$(CONFIG_LINKS)) \
        $(call missing,$(BUILD_CONFIG_PROBE))
	$(call program_link,$@,$(BUILD_CONFIG_PROBE),$(call digest_text,$(call link_digests,$(CONFIG_LINKS)))) \
		$(CXX_TARGET_DRIVER) $(call library_ldflags,$(CONFIG_LINKS)) \
		$(CONFIG_PROBE_OBJECTS) $(CONFIG_FILE_OBJECTS) $(CONFIG_LIB) $(KDL_LIB) \
		$(KIT_LIB) $(CONFIG_LINK_LIBS)

    $(call stamped,config-probe): $(CONFIG_PROBE_KEY) $(call missing,$(CONFIG_PROBE_FILE))
	mkdir -p $(dir $(CONFIG_PROBE_FILE)) $(dir $@)
	cp -L $(BUILD_CONFIG_PROBE) $(CONFIG_PROBE_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(CONFIG_PROBE_FILE).new
	$(call INSTALL_TO,$(CONFIG_PROBE_FILE)) && touch $@

    CONFIG_FILES := $(CONFIG_SERVICE_COMMAND):0755 $(CONFIG_PROBE_COMMAND):0755 manifest.kdl:0644

    # ── The pinned-places service and probe (pinned-folders R19, R20, R46, R52) ─
    # The service links its layers, the library's core and generated codec, the
    # config library, the kit and the sandbox, and libc++ alone. The probe links
    # the library and the kit as an app does.
    PINNED_PLACES_LINKS := $(LIBCXX_BUNDLE)
    pinned_objects = $(patsubst $(PINNED_PLACES_SRC_DIR)/%.cc,$(PINNED_PLACES_WORK)/%.key,$(1))
    PINNED_PLACES_SERVICE_OBJECTS := $(call pinned_objects,\
        $(PINNED_PLACES_SRC_DIR)/service/main.cc \
        $(PINNED_PLACES_SRC_DIR)/service/sandbox_rules.cc \
        $(wildcard $(PINNED_PLACES_SRC_DIR)/service/core/*.cc \
        $(PINNED_PLACES_SRC_DIR)/service/sys/*.cc \
        $(PINNED_PLACES_SRC_DIR)/service/config/*.cc))
    PINNED_PLACES_PROBE_OBJECTS := $(call pinned_objects,\
        $(PINNED_PLACES_SRC_DIR)/probe/main.cc \
        $(wildcard $(PINNED_PLACES_SRC_DIR)/probe/core/*.cc \
        $(PINNED_PLACES_SRC_DIR)/probe/sys/*.cc))
    PINNED_PLACES_SERVICE_FILE := $(BUNDLES)/$(PINNED_PLACES_BUNDLE)/$(PINNED_PLACES_SERVICE_COMMAND)
    PINNED_PLACES_PROBE_FILE   := $(BUNDLES)/$(PINNED_PLACES_BUNDLE)/$(PINNED_PLACES_PROBE_COMMAND)
    BUILD_PINNED_PLACES_SERVICE := $(PINNED_PLACES_WORK)/service/pinned-places-service
    BUILD_PINNED_PLACES_PROBE   := $(PINNED_PLACES_WORK)/probe/pinned-places-probe

    $(PINNED_PLACES_SERVICE_FILE): $(call stamped,pinned-places-service)
	$(NO_COMMAND)

    $(call stamped,pinned-places-service).key: $(PINNED_PLACES_SERVICE_OBJECTS) \
        $(PINNED_PLACES_KEY) $(CONFIG_KEY) $(KIT_KEY) $(SANDBOX_LIB_KEY) \
        $(call link_digests,$(PINNED_PLACES_LINKS)) $(call missing,$(BUILD_PINNED_PLACES_SERVICE))
	$(call program_link,$@,$(BUILD_PINNED_PLACES_SERVICE),$(call digest_text,$(call link_digests,$(PINNED_PLACES_LINKS)))) \
		$(CXX_TARGET_DRIVER) $(call library_ldflags,$(PINNED_PLACES_LINKS)) \
		$(PINNED_PLACES_SERVICE_OBJECTS) $(PINNED_PLACES_LIB) $(CONFIG_LIB) \
		$(KIT_LIB) $(SANDBOX_LIB) $(CONFIG_LINK_LIBS)

    $(call stamped,pinned-places-service): $(call stamped,pinned-places-service).key $(call missing,$(PINNED_PLACES_SERVICE_FILE))
	mkdir -p $(dir $(PINNED_PLACES_SERVICE_FILE)) $(dir $@)
	cp -L $(BUILD_PINNED_PLACES_SERVICE) $(PINNED_PLACES_SERVICE_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(PINNED_PLACES_SERVICE_FILE).new
	$(call INSTALL_TO,$(PINNED_PLACES_SERVICE_FILE)) && touch $@

    $(PINNED_PLACES_PROBE_FILE): $(call stamped,pinned-places-probe)
	$(NO_COMMAND)

    $(call stamped,pinned-places-probe).key: $(PINNED_PLACES_PROBE_OBJECTS) \
        $(PINNED_PLACES_KEY) $(KIT_KEY) $(call link_digests,$(PINNED_PLACES_LINKS)) \
        $(call missing,$(BUILD_PINNED_PLACES_PROBE))
	$(call program_link,$@,$(BUILD_PINNED_PLACES_PROBE),$(call digest_text,$(call link_digests,$(PINNED_PLACES_LINKS)))) \
		$(CXX_TARGET_DRIVER) $(call library_ldflags,$(PINNED_PLACES_LINKS)) \
		$(PINNED_PLACES_PROBE_OBJECTS) $(PINNED_PLACES_LIB) $(KIT_LIB) \
		$(CONFIG_LINK_LIBS)

    $(call stamped,pinned-places-probe): $(call stamped,pinned-places-probe).key $(call missing,$(PINNED_PLACES_PROBE_FILE))
	mkdir -p $(dir $(PINNED_PLACES_PROBE_FILE)) $(dir $@)
	cp -L $(BUILD_PINNED_PLACES_PROBE) $(PINNED_PLACES_PROBE_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(PINNED_PLACES_PROBE_FILE).new
	$(call INSTALL_TO,$(PINNED_PLACES_PROBE_FILE)) && touch $@

    # The pinned-places service's list of files (pinned-folders R46).
    PINNED_PLACES_FILES := $(PINNED_PLACES_SERVICE_COMMAND):0755 $(PINNED_PLACES_PROBE_COMMAND):0755 manifest.kdl:0644

    .PHONY: _pinned-places
    _pinned-places: $(call bundle_inputs,$(PINNED_PLACES_BUNDLE),$(PINNED_PLACES_FILES))

    .PHONY: _config
    _config: $(call bundle_inputs,$(CONFIG_BUNDLE),$(CONFIG_FILES)) $(CONFIG_APP_KEY)

    # ── The sandbox helper for musl (scene-workers R56) ───────────────────────
    # The same sources as the init's archive, compiled with the target
    # toolchain, for the display worker to link. The init's build above is
    # unchanged. Its objects follow the toolchain's digest, whose headers they
    # read, and a flags file installed only when the flags change.
    SANDBOX_MUSL_WORK  := $(OBJ)/sandbox-musl
    SANDBOX_MUSL_LIB   := $(SANDBOX_MUSL_WORK)/libsandbox.a
    SANDBOX_MUSL_FLAGS := $(OBJ)/sandbox-musl-flags
    SANDBOX_MUSL_CC     = $(CLANG) --config=$(CURDIR)/$(SETTINGS)/target-c.cfg \
        $(CFLAGS) -O2 $(SANDBOX_CPPFLAGS) $(SANDBOX_INCLUDE)
    SANDBOX_MUSL_OBJS  := $(patsubst $(BUILD_SANDBOX)/%,$(SANDBOX_MUSL_WORK)/%,$(SANDBOX_OBJS))

    $(SANDBOX_MUSL_FLAGS): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(SANDBOX_MUSL_CC))
	$(INSTALL_NEW)

    $(SANDBOX_MUSL_WORK)/%.key: $(SANDBOX_SRC_DIR)/%.c $(SANDBOX_MUSL_FLAGS) $(DIGESTS)/toolchain
	$(unit_compile) $(SANDBOX_MUSL_CC) -c -o $(@:.key=.o) $<

    SANDBOX_MUSL_KEY := $(SANDBOX_MUSL_WORK)/libsandbox.key

    $(SANDBOX_MUSL_KEY): $(SANDBOX_MUSL_OBJS) $(call missing,$(SANDBOX_MUSL_LIB))
	$(call program_link,$@,$(SANDBOX_MUSL_LIB),--archive) $(CROSS_COMPILE)ar rcsD \
		$(SANDBOX_MUSL_OBJS)

    -include $(wildcard $(SANDBOX_MUSL_WORK)/*.d $(SANDBOX_MUSL_WORK)/*/*.d)

    .PHONY: _sandbox-musl
    _sandbox-musl: $(SANDBOX_MUSL_KEY)

    # The facts the helpers and the core share, compiled into each of them.
    SHARED_SRC_DIR    := $(DISPLAY_SRC_DIR)/shared
    SCENE_SRC_DIR     := $(DISPLAY_SRC_DIR)/scene

    # ── The two helpers (seat-helper-split R1 to R14) ─────────────────────────
    # Each helper's own sources, its core and sys layers, the code both helpers
    # share (helper-common/) and the facts it shares with the display core,
    # each of which a helper lists for itself, compiled with the target's C++
    # flags and linked with libc++ (and, for the device helper, the sandbox's
    # archive for musl). Objects follow the toolchain's and libc++'s digests,
    # whose headers they read, a flags file installed only when the flags
    # change, and the generated paths and identities headers. $(1) is the
    # helper's folder and stamp, $(2) its variable prefix, $(3) the variable
    # that names its command, $(4) its interface, $(5) the archives it links,
    # $(6) the include folders it adds, $(7) its name for the imports check and
    # $(8) the shared units it compiles and $(9) the key files of the archives.
    HELPER_COMMON_DIR := $(DISPLAY_SRC_DIR)/helper-common
    define helper_program
    $(2)_SRC_DIR      := $$(DISPLAY_SRC_DIR)/$(1)
    $(2)_WORK         := $$(OBJ)/$(1)
    $(2)_FILE         := $$(BUNDLES)/$$(DISPLAY_BUNDLE)/$$($(3))
    $(2)_SOURCES      := $$($(2)_SRC_DIR)/main.cc $$(wildcard $$($(2)_SRC_DIR)/core/*.cc \
        $$($(2)_SRC_DIR)/sys/*.cc)
    $(2)_COMMON       := $$(wildcard $$(HELPER_COMMON_DIR)/core/*.cc $$(HELPER_COMMON_DIR)/sys/*.cc)
    # A helper compiles the shared units it names and no other: it makes and
    # maps no memfds, so never the sealed memory, and the process helper has
    # no use for the device facts.
    $(2)_SHARED       := $$(addprefix $$(SHARED_SRC_DIR)/,$$(addsuffix .cc,$(8)))
    $(2)_OBJECTS      := $$(patsubst $$($(2)_SRC_DIR)/%.cc,$$($(2)_WORK)/%.key,$$($(2)_SOURCES)) \
        $$(patsubst $$(HELPER_COMMON_DIR)/%.cc,$$($(2)_WORK)/helper-common/%.key,$$($(2)_COMMON)) \
        $$(patsubst $$(SHARED_SRC_DIR)/%.cc,$$($(2)_WORK)/shared/%.key,$$($(2)_SHARED)) \
        $$(addprefix $$($(2)_WORK)/protocol/,$$(addsuffix .key,$$(filter $(4),$$(PROTOCOLS))))
    $(2)_LINKS        := $$(LIBCXX_BUNDLE)
    # Each function has a section of its own and the link drops those nothing
    # reaches, so that a helper imports nothing of the shared transport that it
    # does not call (the transport also connects, which a helper never does).
    $(2)_CXXFLAGS     := -I$$($(2)_SRC_DIR) -I$$(DISPLAY_SRC_DIR) \
        -I$$(SERVICE_KIT_SRC_DIR) $(6) -I$$(OBJ)/include \
        -I$$(PROTOGEN_OUT) -ffunction-sections
    $(2)_FLAGS_FILE   := $$(OBJ)/$(1)-flags
    $(2)_LINK_LIBS    ?= -nostdlib++ -lc++

    $$($(2)_FLAGS_FILE): FORCE
	mkdir -p $$(dir $$@)
	$$(file >$$@.new,$$(CXX_TARGET) $$($(2)_CXXFLAGS))
	$$(INSTALL_NEW)

    $(2)_OBJECT_DEPS := $$($(2)_FLAGS_FILE) $$(DIGESTS)/toolchain $$(LIBCXX_DIGEST)

    $$($(2)_WORK)/%.key: $$($(2)_SRC_DIR)/%.cc $$($(2)_OBJECT_DEPS) | $$(PATHS_H) $$(IDENTITIES_H) $$(PROTOGEN_HEADERS)
	$$(unit_compile) $$(CXX_TARGET) $$($(2)_CXXFLAGS) -c -o $$(@:.key=.o) $$<

    $$($(2)_WORK)/helper-common/%.key: $$(HELPER_COMMON_DIR)/%.cc $$($(2)_OBJECT_DEPS) | $$(PATHS_H) $$(IDENTITIES_H) $$(PROTOGEN_HEADERS)
	$$(unit_compile) $$(CXX_TARGET) $$($(2)_CXXFLAGS) -c -o $$(@:.key=.o) $$<

    $$($(2)_WORK)/shared/%.key: $$(SHARED_SRC_DIR)/%.cc $$($(2)_OBJECT_DEPS) | $$(PATHS_H) $$(IDENTITIES_H) $$(PROTOGEN_HEADERS)
	$$(unit_compile) $$(CXX_TARGET) $$($(2)_CXXFLAGS) -c -o $$(@:.key=.o) $$<

    $$($(2)_WORK)/protocol/%.key: $$(PROTOGEN_DIR)/%.cc $$($(2)_OBJECT_DEPS) | $$(PATHS_H) $$(IDENTITIES_H) $$(PROTOGEN_HEADERS)
	$$(unit_compile) $$(CXX_TARGET) $$($(2)_CXXFLAGS) -c -o $$(@:.key=.o) $$<

    -include $$(wildcard $$($(2)_WORK)/*.d $$($(2)_WORK)/*/*.d $$($(2)_WORK)/*/*/*.d)

    $$($(2)_FILE): $$(call stamped,$(1))
	$$(NO_COMMAND)

    $(2)_KEY := $$(call stamped,$(1)).key
    $(2)_PROGRAM := $$($(2)_WORK)/$(1)

    $$(call stamped,$(1)).key: $$($(2)_OBJECTS) $(9) $$(call link_digests,$$($(2)_LINKS)) \
        $$(call missing,$$($(2)_PROGRAM))
	$$(call program_link,$$@,$$($(2)_PROGRAM),$$(call digest_text,$$(call link_digests,$$($(2)_LINKS)))) \
		$$(CXX_TARGET_DRIVER) $$(call library_ldflags,$$($(2)_LINKS)) -Wl,--gc-sections \
		$$($(2)_OBJECTS) $(5) $$($(2)_LINK_LIBS)

    $$(call stamped,$(1)): $$($(2)_KEY) $$(call missing,$$($(2)_FILE))
	mkdir -p $$(dir $$($(2)_FILE)) $$(dir $$@)
	cp -L $$($(2)_PROGRAM) $$($(2)_FILE).new
	$$(CROSS_COMPILE)strip --strip-unneeded $$($(2)_FILE).new
	$$(call INSTALL_TO,$$($(2)_FILE)) && touch $$@

    .PHONY: _$(1)
    _$(1): $$($(2)_FILE)

    # A helper imports only what its job needs (R5, R14): checked on the program
    # the build made.
    .PHONY: _$(1)-imports
    _$(1)-imports: $$($(2)_FILE)
	scripts/on-audit/imports/check-helper-imports.sh $(7) $$(CROSS_COMPILE)nm $$($(2)_FILE)
    endef

    # The device helper links the sandbox's archive for musl, which it enters
    # before it listens (R6). It is built here and shipped from the switch on.
    $(eval $(call helper_program,device-helper,DEVICE,DEVICE_HELPER_COMMAND,devices,$$(SANDBOX_MUSL_LIB),-I$$(SANDBOX_SRC_DIR),device,devices runtime_layout transport,$$(SANDBOX_MUSL_KEY)))

    # The process helper links libc++ alone, with the shared facts it uses and
    # no sandbox archive (R14). It is built here and shipped from the switch on.
    $(eval $(call helper_program,process-helper,PROCESS,PROCESS_HELPER_COMMAND,processes,,,process,runtime_layout transport,))

    # ── Vendored Meson libraries (R6, R11, R14, R34) ──────────────────────────
    # Each library's fragment, src/<kind>/<bundle>/build.mk, sets variables keyed by
    # its ID (such as FREETYPE): <ID>_ABI_MAJOR, <ID>_LIB, <ID>_LINKS (bundle
    # ids), <ID>_OPTIONS and <ID>_LICENCES. meson_library derives the rest: the
    # component name (the ID in lower case), its work folder, prefix, digest,
    # library path and bundle file list, and records the bundle's own
    # <bundle>_ABI_MAJOR, _PREFIX, _DIGEST and _FILES, which the Links of
    # other fragments, the runpath and the edition read. A library sees
    # through pkg-config only the prefixes of its Links, and is installed
    # through --destdir, so nothing lands outside build/obj, then moved to its
    # prefix, the one tree that its dependents and its digest read.
    VENDOR_LIBRARIES := vendor/libraries
    MESON            := $(PYBIN)/meson

    # The link flags every library takes, and the runpath and link folders of
    # the bundles it links.
    library_ldflags = $(TARGET_LDFLAGS) $(call runpath_flags,$(1)) \
        $(if $(2),$(call rpath_link_flags,$(2)))
    # -Wl,-rpath-link of the build folders of bundles that a link needs only to
    # check what the bundles it links need in turn. $(call rpath_link_flags,<bundle id>...)
    rpath_link_flags = $(foreach b,$(1),-Wl,-rpath-link,$(CURDIR)/$(BUNDLES)/$(b))
    link_digests    = $(foreach b,$(1),$($(b)_DIGEST))
    link_pkgconfig  = $(subst $(space),:,$(foreach b,$(1),$($(b)_PREFIX)/lib/pkgconfig))

    # What every library has, however it is built: its derived variables, its
    # settings file (the text in <ID>_SETTINGS, without the tree's own place),
    # its digest and library rules, and the copy rules of its licences.
    # $(call library_common,<ID>)
    define library_common
    $(1)_NAME   := $$(shell printf '%s' $(1) | tr A-Z a-z)
    $(1)_SRC    := $$(VENDOR_LIBRARIES)/$$($(1)_BUNDLE)/src
    $(1)_WORK   := $$(OBJ)/$$($(1)_NAME)
    $(1)_PREFIX := $$(CURDIR)/$$($(1)_WORK)/prefix
    $(1)_FILE   := $$(BUNDLES)/$$($(1)_BUNDLE)/$$($(1)_LIB)
    # Where the built library is read from: its prefix's lib, or, for a
    # library whose folder lies outside the prefix (<ID>_LIBDIR), the libdir
    # folder the build moves into the entry. The same variable gives Meson
    # its --libdir.
    $(1)_LIBROOT := $$($(1)_PREFIX)/$$(if $$($(1)_LIBDIR),libdir,lib)
    $(1)_BUILT  := $$($(1)_LIBROOT)/$$($(1)_LIB)
    $(1)_LIBFLAG := $$(if $$($(1)_LIBDIR),--libdir=$$($(1)_LIBDIR))
    $$($(1)_BUNDLE)_ABI_MAJOR := $$($(1)_ABI_MAJOR)
    $$($(1)_BUNDLE)_PREFIX    := $$($(1)_PREFIX)
    $$($(1)_BUNDLE)_DIGEST    := $$(DIGESTS)/$$($(1)_NAME)
    $(1)_FILES                := $$(call library_files,$(1))
    $$($(1)_BUNDLE)_FILES     := $$($(1)_FILES)

    $$(SETTINGS)/$$($(1)_NAME): FORCE | $$(SETTINGS)
	$$(file >$$@.new,$$(subst $$(CURDIR)/,,$$($(1)_SETTINGS)))
	$$(INSTALL_NEW)

    $$(DIGESTS)/$$($(1)_NAME): $$(call stamped,$$($(1)_NAME))
	$$(NO_COMMAND)

    $$($(1)_FILE): $$(call stamped,$$($(1)_NAME))
	$$(NO_COMMAND)

    $$(call copy_licences,$(1))
    endef

    # The prerequisites of a library's stamp: its pin, its fragment, its
    # settings file and the digests of the toolchain, of libc++ and of its
    # Links, and its files, if one is gone. $(call library_inputs,<ID>)
    library_inputs = $($(1)_SRC)/.get-version $($(1)_SRC_DIR)/build.mk \
        $(SETTINGS)/$($(1)_NAME) $(DIGESTS)/toolchain $(LIBCXX_DIGEST) \
        $(call link_digests,$($(1)_LINKS)) $(call missing,$($(1)_FILE)) \
        $(call missing,$(DIGESTS)/$($(1)_NAME))

    # What a library's stamp installs once its prefix is built: the library
    # under its soname in the bundle folder, and its digest: the hash of the
    # prefix's headers and libraries and of the library file itself, which lies
    # outside the prefix in the build, as the folder (<ID>_LIBDIR) does.
    # $(call install_library,<ID>)
    define install_library
	cp -L $($(1)_BUILT) $($(1)_FILE).new
	$(call INSTALL_TO,$($(1)_FILE))
	{ $(call tree_digest,$($(1)_PREFIX),include lib); sha256sum <$($(1)_FILE); } \
		| sha256sum | cut -d' ' -f1 >$(DIGESTS)/$($(1)_NAME).new
	$(call INSTALL_TO,$(DIGESTS)/$($(1)_NAME))
    endef

    # The Meson run of a library, in the store's stage (R42): its arguments are
    # the sources' folder, the cross file, PKG_CONFIG_LIBDIR with the prefixes of
    # its Links, Meson, the folder the library installs to when that is outside
    # the prefix (or an empty word), the targets to build (or an empty word, for
    # all) and the options. A library whose build has no option to leave its
    # test programs out names its own targets (<ID>_TARGETS), so only they
    # build and the install builds nothing more: no vendor package's tests are
    # built or run here. The install goes under the DESTDIR the store gives,
    # and a folder outside the prefix is moved into it, as `libdir`.
    define MESON_CROSS_SCRIPT
src=$$1 cross=$$2 pc=$$3 meson=$$4 libdir=$$5 targets=$$6; shift 6; env "$$pc" "$$meson" setup "$$STORE_BUILD/build" "$$src" --cross-file "$$cross" --buildtype=release --prefix="$$STORE_PREFIX" --default-library=shared "$$@" >/dev/null && "$$meson" compile -C "$$STORE_BUILD/build" $$targets >/dev/null && "$$meson" install -C "$$STORE_BUILD/build" $${targets:+--no-rebuild} --strip --quiet --destdir "$$DESTDIR" && { test -z "$$libdir" || mv "$$DESTDIR$$libdir" "$$DESTDIR$$STORE_PREFIX/libdir"; }
    endef

    # $(call meson_library,<ID>)
    define meson_library
    $(1)_SETTINGS = $$($(1)_OPTIONS) $$($(1)_LIBFLAG) \
        $$(call library_ldflags,$$($(1)_LINKS),$$($(1)_LINK_ONLY)) \
        $$($(1)_CPP_LDFLAGS)
    $$(eval $$(call library_common,$(1)))

    $$(call stamped,$$($(1)_NAME)): $$(call library_inputs,$(1))
	mkdir -p $$($(1)_WORK) $$(BUNDLES)/$$($(1)_BUNDLE) $$(DIGESTS) $$(dir $$@)
	$$(call target_build,$$($(1)_NAME),$$(call pin_of,$$($(1)_SRC)) \
		$$($(1)_SRC_DIR)/build.mk $$(SETTINGS)/$$($(1)_NAME) \
		$$(SETTINGS)/meson-cross.ini $$(DIGESTS)/toolchain $$(LIBCXX_DIGEST) \
		$$(call link_digests,$$($(1)_LINKS)),$$(CLANG) $$(CLANGXX) $$(MESON) \
		ninja pkg-config) sh -c '$$(MESON_CROSS_SCRIPT)' sh $$($(1)_SRC) \
		$$(SETTINGS)/meson-cross.ini \
		PKG_CONFIG_LIBDIR=$$(call link_pkgconfig,$$($(1)_LINKS)) $$(MESON) \
		'$$($(1)_LIBDIR)' '$$($(1)_TARGETS)' $$($(1)_LIBFLAG) \
		-Dc_link_args="$$(call library_ldflags,$$($(1)_LINKS),$$($(1)_LINK_ONLY))" \
		-Dcpp_link_args="$$(call library_ldflags,$$($(1)_LINKS),$$($(1)_LINK_ONLY)) $$($(1)_CPP_LDFLAGS)" \
		$$($(1)_OPTIONS)
	$$(call install_library,$(1))
    endef

    # The Meson libraries, in the order their Links need, and mtdev, which has
    # no Meson build. <ID>_CPP_LDFLAGS, if a fragment sets it, are linker flags
    # only its C++ takes.
    MESON_LIBRARIES := FREETYPE HARFBUZZ LIBEVDEV XKBCOMMON
    LIBRARIES       := $(MESON_LIBRARIES) MTDEV LIBINPUT LIBUNIBREAK SHEENBIDI

    include $(foreach id,$(LIBRARIES),$($(id)_SRC_DIR)/build.mk)
    $(foreach id,$(MESON_LIBRARIES),$(eval $(call meson_library,$(id))))

    # ── Native FreeType and HarfBuzz (R56) ────────────────────────────────────
    # The same sources and options, built for the build image with the native
    # C++ runtime, for the native test programs that shape and rasterise text.
    # They install straight into build/obj/<component>-native/, with
    # -Dlibdir=lib or the install lands in lib/<triplet>, and wait for the pin,
    # the fragment, their settings file, the native file and libcxx-native's
    # stamp, and for the native libraries they link. Nothing in _compile
    # depends on them, only the test programs do (R46).
    # The Meson run of a native library, for the store (shared-store R19): its
    # arguments are the sources' folder, the native file, PKG_CONFIG_LIBDIR with
    # the native libraries it links, Meson and the options. The install goes
    # under the DESTDIR the store gives.
    define MESON_NATIVE_SCRIPT
src=$$1 native=$$2 pc=$$3 meson=$$4; shift 4; env "$$pc" "$$meson" setup "$$STORE_BUILD/build" "$$src" --native-file "$$native" --buildtype=release --prefix="$$STORE_PREFIX" --default-library=shared "$$@" >/dev/null && "$$meson" compile -C "$$STORE_BUILD/build" >/dev/null && "$$meson" install -C "$$STORE_BUILD/build" --destdir "$$DESTDIR" --quiet
    endef

    # $(call meson_native_library,<ID>,<IDs of the native libraries it links>)
    define meson_native_library
    $(1)_NATIVE_NAME   := $$($(1)_NAME)-native
    $(1)_NATIVE_WORK   := $$(OBJ)/$$($(1)_NATIVE_NAME)
    $(1)_NATIVE_PREFIX := $$(CURDIR)/$$($(1)_NATIVE_WORK)/prefix
    $(1)_NATIVE_OPTIONS = $$($(1)_OPTIONS) -Dlibdir=lib

    $$(SETTINGS)/$$($(1)_NATIVE_NAME): FORCE | $$(SETTINGS)
	$$(file >$$@.new,$$($(1)_NATIVE_OPTIONS))
	$$(INSTALL_NEW)

    $$(call stamped,$$($(1)_NATIVE_NAME)): $$($(1)_SRC)/.get-version \
        $$($(1)_SRC_DIR)/build.mk $$(SETTINGS)/$$($(1)_NATIVE_NAME) \
        $$(SETTINGS)/meson-native.ini $$(call stamped,libcxx-native) \
        $$(foreach d,$(2),$$(call stamped,$$($$(d)_NATIVE_NAME))) \
        $$(call missing,$$($(1)_NATIVE_PREFIX)/lib/$$($(1)_LIB))
	mkdir -p $$(dir $$@)
	$$(STORE_BUILD) --name $$($(1)_NATIVE_NAME) --prefix $$($(1)_NATIVE_PREFIX) --stamp $$@ \
		--input $$(call pin_of,$$($(1)_SRC)) --input $$($(1)_SRC_DIR)/build.mk \
		--input $$(SETTINGS)/$$($(1)_NATIVE_NAME) --input $$(SETTINGS)/meson-native.ini \
		--after $$(call stamped,libcxx-native) \
		$$(foreach d,$(2),--after $$(call stamped,$$($$(d)_NATIVE_NAME))) \
		--tool $$(CLANG) --tool $$(CLANGXX) --tool $$(MESON) --tool ninja \
		-- sh -c '$$(MESON_NATIVE_SCRIPT)' sh $$($(1)_SRC) $$(SETTINGS)/meson-native.ini \
		PKG_CONFIG_LIBDIR=$$(subst $$(space),:,$$(foreach d,$(2),$$($$(d)_NATIVE_PREFIX)/lib/pkgconfig)) \
		$$(MESON) $$($(1)_NATIVE_OPTIONS)
    endef

    $(eval $(call meson_native_library,FREETYPE))
    $(eval $(call meson_native_library,HARFBUZZ,FREETYPE))

    .PHONY: _freetype-native _harfbuzz-native
    _freetype-native: $(call stamped,freetype-native)
    _harfbuzz-native: $(call stamped,harfbuzz-native)

    # ── mtdev ─────────────────────────────────────────────────────────────────
    # Configured with the target compiler, the cross linker and the target
    # config, out of tree, as Bash's, and installed into its prefix. Its
    # libtool takes the link flags in CC, where the compiles are too, so they
    # may go unused.
    MTDEV_SETTINGS = $(MTDEV_CONFIGURE_ARGS) $(call library_ldflags,$(MTDEV_LINKS))
    $(eval $(call library_common,MTDEV))

    # Only the library's own folder is built: SUBDIRS=src keeps make out of a
    # package's test programs (mtdev's test/), which nothing runs, as no
    # vendor package's tests are built or run here.
    define CONFIGURE_SCRIPT
here=$$(pwd) src=$$1; shift; cd "$$STORE_BUILD" && "$$here/$$src/configure" "$$@" >/dev/null && $(MAKE) install-strip SUBDIRS=src DESTDIR="$$DESTDIR" >/dev/null
    endef

    $(call stamped,mtdev): $(call library_inputs,MTDEV)
	mkdir -p $(MTDEV_WORK) $(BUNDLES)/$(MTDEV_BUNDLE) $(DIGESTS) $(dir $@)
	$(call target_build,mtdev,$(call pin_of,$(MTDEV_SRC)) \
		$(MTDEV_SRC_DIR)/build.mk $(SETTINGS)/mtdev $(DIGESTS)/toolchain \
		$(call link_digests,$(MTDEV_LINKS)),$(CLANG) $(CROSS_COMPILE)strip \
		$(CROSS_COMPILE)ld make) sh -c '$(CONFIGURE_SCRIPT)' sh $(MTDEV_SRC) \
		$(MTDEV_CONFIGURE_ARGS) --prefix=$(MTDEV_PREFIX) \
		STRIP=$(CROSS_COMPILE)strip LD=$(BINUTILS_LD) \
		CC="$(CLANG) --config=$(CURDIR)/$(SETTINGS)/target-c.cfg -Qunused-arguments \
		$(call library_ldflags,$(MTDEV_LINKS))"
	$(call install_library,MTDEV)

    # ── libunibreak (toolkit-demo R7) ─────────────────────────────────────────
    # Configured and built as mtdev is: the target compiler, out of tree.
    LIBUNIBREAK_SETTINGS = $(LIBUNIBREAK_CONFIGURE_ARGS) $(call library_ldflags,$(LIBUNIBREAK_LINKS))
    $(eval $(call library_common,LIBUNIBREAK))

    $(call stamped,libunibreak): $(call library_inputs,LIBUNIBREAK)
	mkdir -p $(LIBUNIBREAK_WORK) $(BUNDLES)/$(LIBUNIBREAK_BUNDLE) $(DIGESTS) $(dir $@)
	$(call target_build,libunibreak,$(call pin_of,$(LIBUNIBREAK_SRC)) \
		$(LIBUNIBREAK_SRC_DIR)/build.mk $(SETTINGS)/libunibreak \
		$(DIGESTS)/toolchain $(call link_digests,$(LIBUNIBREAK_LINKS)),$(CLANG) \
		$(CROSS_COMPILE)strip $(CROSS_COMPILE)ld make) \
		sh -c '$(CONFIGURE_SCRIPT)' sh $(LIBUNIBREAK_SRC) \
		$(LIBUNIBREAK_CONFIGURE_ARGS) --prefix=$(LIBUNIBREAK_PREFIX) \
		STRIP=$(CROSS_COMPILE)strip LD=$(BINUTILS_LD) \
		CC="$(CLANG) --config=$(CURDIR)/$(SETTINGS)/target-c.cfg -Qunused-arguments \
		$(call library_ldflags,$(LIBUNIBREAK_LINKS))"
	$(call install_library,LIBUNIBREAK)

    # ── SheenBidi (toolkit-demo R7) ───────────────────────────────────────────
    # Its unity source compiled with the toolchain into the one shared library;
    # the headers go into the prefix for the digest, as the others' do.
    SHEENBIDI_LINK_LIBS ?=
    SHEENBIDI_SETTINGS = $(SHEENBIDI_CFLAGS) $(call library_ldflags,$(SHEENBIDI_LINKS))
    $(eval $(call library_common,SHEENBIDI))

    # Compiled into the entry's prefix: the library, stripped, and the headers.
    define SHEENBIDI_SCRIPT
src=$$1 strip=$$2 lib=$$3; shift 3; p="$$DESTDIR$$STORE_PREFIX"; mkdir -p "$$p/lib" "$$p/include" && "$$@" -o "$$p/lib/$$lib" "$$src/Source/SheenBidi.c" && "$$strip" --strip-unneeded "$$p/lib/$$lib" && cp -R "$$src/Headers/SheenBidi" "$$p/include/"
    endef

    $(call stamped,sheenbidi): $(call library_inputs,SHEENBIDI)
	mkdir -p $(SHEENBIDI_WORK) $(BUNDLES)/$(SHEENBIDI_BUNDLE) $(DIGESTS) $(dir $@)
	$(call target_build,sheenbidi,$(call pin_of,$(SHEENBIDI_SRC)) \
		$(SHEENBIDI_SRC_DIR)/build.mk $(SETTINGS)/sheenbidi $(DIGESTS)/toolchain \
		$(call link_digests,$(SHEENBIDI_LINKS)),$(CLANG) $(CROSS_COMPILE)strip \
		$(CROSS_COMPILE)ld) sh -c '$(SHEENBIDI_SCRIPT)' sh $(SHEENBIDI_SRC) \
		$(CROSS_COMPILE)strip $(SHEENBIDI_LIB) $(CLANG) \
		--config=$(CURDIR)/$(SETTINGS)/target-c.cfg $(SHEENBIDI_CFLAGS) \
		-I$(SHEENBIDI_SRC)/Headers -I$(SHEENBIDI_SRC)/Source -shared \
		$(call library_ldflags,$(SHEENBIDI_LINKS)) -Wl,-soname,$(SHEENBIDI_LIB) \
		$(SHEENBIDI_LINK_LIBS)
	$(call install_library,SHEENBIDI)

    # ── Native libunibreak and SheenBidi (toolkit-demo R7) ────────────────────
    # The same sources, compiled by the build image's Clang into a static
    # archive each, for the native test programs that segment and order text.
    # Like the native FreeType, each waits for its pin and fragment and is made
    # by its own goal only: nothing in _compile depends on them.
    LIBUNIBREAK_NATIVE_WORK   := $(OBJ)/libunibreak-native
    LIBUNIBREAK_NATIVE_PREFIX := $(CURDIR)/$(LIBUNIBREAK_NATIVE_WORK)/prefix
    LIBUNIBREAK_NATIVE_LIB    := $(LIBUNIBREAK_NATIVE_PREFIX)/lib/libunibreak.a
    SHEENBIDI_NATIVE_WORK     := $(OBJ)/sheenbidi-native
    SHEENBIDI_NATIVE_PREFIX   := $(CURDIR)/$(SHEENBIDI_NATIVE_WORK)/prefix
    SHEENBIDI_NATIVE_LIB      := $(SHEENBIDI_NATIVE_PREFIX)/lib/libSheenBidi.a

    # Each archive is made in the store's stage and installed under its
    # DESTDIR (shared-store R19). The arguments are the C compiler, the
    # sources' folder and, for SheenBidi, its flags.
    define LIBUNIBREAK_NATIVE_SCRIPT
cc=$$1 src=$$2; mkdir -p "$$STORE_BUILD" "$$DESTDIR$$STORE_PREFIX/lib" && for f in "$$src"/src/*.c; do case "$$f" in */tests.c) continue ;; esac; "$$cc" -O2 -fPIC -c "$$f" -o "$$STORE_BUILD/$$(basename "$$f" .c).o" || exit 1; done && ar rcsD "$$DESTDIR$$STORE_PREFIX/lib/libunibreak.a" "$$STORE_BUILD"/*.o
    endef

    define SHEENBIDI_NATIVE_SCRIPT
cc=$$1 src=$$2; shift 2; mkdir -p "$$STORE_BUILD" "$$DESTDIR$$STORE_PREFIX/lib" && "$$cc" "$$@" -I"$$src/Headers" -I"$$src/Source" -c -o "$$STORE_BUILD/SheenBidi.o" "$$src/Source/SheenBidi.c" && ar rcsD "$$DESTDIR$$STORE_PREFIX/lib/libSheenBidi.a" "$$STORE_BUILD/SheenBidi.o"
    endef

    $(call stamped,libunibreak-native): $(LIBUNIBREAK_SRC)/.get-version \
        $(LIBUNIBREAK_SRC_DIR)/build.mk $(call missing,$(LIBUNIBREAK_NATIVE_LIB))
	mkdir -p $(dir $@)
	$(STORE_BUILD) --name libunibreak-native --prefix $(LIBUNIBREAK_NATIVE_PREFIX) --stamp $@ \
		--input $(call pin_of,$(LIBUNIBREAK_SRC)) --input $(LIBUNIBREAK_SRC_DIR)/build.mk \
		--tool $(CLANG) --tool ar -- sh -c '$(LIBUNIBREAK_NATIVE_SCRIPT)' sh \
		$(CLANG) $(LIBUNIBREAK_SRC)

    $(call stamped,sheenbidi-native): $(SHEENBIDI_SRC)/.get-version \
        $(SHEENBIDI_SRC_DIR)/build.mk $(call missing,$(SHEENBIDI_NATIVE_LIB))
	mkdir -p $(dir $@)
	$(STORE_BUILD) --name sheenbidi-native --prefix $(SHEENBIDI_NATIVE_PREFIX) --stamp $@ \
		--input $(call pin_of,$(SHEENBIDI_SRC)) --input $(SHEENBIDI_SRC_DIR)/build.mk \
		--tool $(CLANG) --tool ar -- sh -c '$(SHEENBIDI_NATIVE_SCRIPT)' sh \
		$(CLANG) $(SHEENBIDI_SRC) $(SHEENBIDI_CFLAGS)

    .PHONY: _libunibreak-native _sheenbidi-native _unicode-native
    _libunibreak-native: $(call stamped,libunibreak-native)
    _sheenbidi-native: $(call stamped,sheenbidi-native)
    _unicode-native: _libunibreak-native _sheenbidi-native

    # ── Fuzzers (display-core Q2) ──────────────────────────────────────────────
    # Placed after the native libraries it links: a harness reads its archives
    # when it is defined, so the native Unicode ones must be defined first.
    # Each harness is compiled with Clang's fuzzer instrumentation and the
    # sanitizers and linked with the driver's libFuzzer archive. The archive is
    # built against libstdc++, so the GNU C++ library comes after it: with
    # -fsanitize=fuzzer alone the link against libc++ fails with undefined
    # std::__cxx11 symbols. Nothing here runs a harness: the audit's fuzz
    # runner (tools/fuzzcheck) builds them through _fuzz-programs and lists them
    # through _print-fuzz-harnesses.
    FUZZ_OBJ     := $(OBJ)/fuzz
    FUZZ_ARCH    := $(shell uname -m)
    # Once a read: each of the 21 harnesses' rules expanded it, a compiler
    # run each, 0.14 s of every make's 0.95 s read (2026-12-29).
    FUZZ_RUNTIME := $(shell $(TEST_CXX) -print-resource-dir)/lib/linux/libclang_rt.fuzzer-$(FUZZ_ARCH).a
    FUZZ_STDCXX_ABI := 6
    FUZZ_STDCXX  := /usr/lib/$(FUZZ_ARCH)-linux-gnu/libstdc++.so.$(FUZZ_STDCXX_ABI)
    FUZZ_CPPFLAGS = -I$(SERVICE_KIT_SRC_DIR)
    FUZZ_FLAGS    = --config=$(CURDIR)/$(SETTINGS)/native-cxx.cfg $(CXX_LANGUAGE) \
        $(CXX_WARNINGS) -g -fsanitize=fuzzer-no-link,address,undefined \
        -fno-sanitize-recover=undefined $(FUZZ_CPPFLAGS)

    # fuzz_program <name>,<harness and sources>,<include folders>,<bundle of the
    # harness>,<headers it follows>,<pin files of the vendor libraries it links>
    define fuzz_program
    # The sources are units of the harness's own folder, whose include folders
    # they take; the archives among them are linked as they are.
    $(1)_UNITS := $$(patsubst %.cc,$(FUZZ_OBJ)/$(1).objs/%.key,$$(filter %.cc,$(2)))
    $(1)_ARCHIVES := $$(filter-out %.cc,$(2))
    $(1)_PINS := $(6)
    $(1)_CPPFLAGS = $$(FUZZ_CPPFLAGS) $(3)

    $(FUZZ_OBJ)/$(1).objs/%.key: %.cc $(5) $(NATIVE_CXX_DEPS)
	$$(unit_compile) $(TEST_CXX) $(FUZZ_FLAGS) $(3) -c -o $$(@:.key=.o) $$<

    -include $$(wildcard $(FUZZ_OBJ)/$(1).objs/*.d $(FUZZ_OBJ)/$(1).objs/*/*.d \
        $(FUZZ_OBJ)/$(1).objs/*/*/*.d $(FUZZ_OBJ)/$(1).objs/*/*/*/*.d \
        $(FUZZ_OBJ)/$(1).objs/*/*/*/*/*.d)

    # An archive is no prerequisite: the native ones have no rule of their own,
    # their stamps are among the headers each unit follows ($(5)), and the
    # link's key covers the archive's bytes.
    $$(call stamped,fuzz-$(1)).key: $$($(1)_UNITS) \
        $$(call missing,$(FUZZ_OBJ)/$(1))
	$$(call program_link,$$@,$(FUZZ_OBJ)/$(1)) $(TEST_CXX) $(FUZZ_FLAGS) $$($(1)_UNITS) \
		$$($(1)_ARCHIVES) -fsanitize=address,undefined $(TEST_CXX_LINK) \
		$(FUZZ_RUNTIME) $(FUZZ_STDCXX)

    # The fuzz runner builds every harness with `make -k _fuzz-programs`: a
    # harness whose link succeeds adds its name to the file FUZZ_BUILT names.
    $(1)_SEEDS := $(call src_dir,$(strip $(4)))/tests/fuzz/corpus/$(1)

    .PHONY: _fuzz-built-$(1)
    _fuzz-built-$(1): $$(call stamped,fuzz-$(1)).key
	echo $(1) >> $$(FUZZ_BUILT)

    endef
    # One harness for each generated decoder (scene-workers Q2): the harness, the
    # shared transport and the interface's generated codec.
    define codec_fuzzer
    $(eval $(call fuzz_program,fuzz_$(1)_from_$(2),\
        $(DISPLAY_SRC_DIR)/tests/fuzz/fuzz_$(1)_from_$(2).cc \
        $(DISPLAY_SRC_DIR)/shared/transport.cc $(PROTOGEN_DIR)/$(1).cc,\
        -I$(DISPLAY_SRC_DIR) -I$(DISPLAY_SRC_DIR)/tests/fuzz -I$(PROTOGEN_OUT),\
        $(DISPLAY_BUNDLE),$(wildcard $(DISPLAY_SRC_DIR)/shared/*.h \
        $(DISPLAY_SRC_DIR)/tests/fuzz/*.h) $(PROTOGEN_DIR)/$(1).h))
    endef
    CODEC_FUZZERS := devices_from_core devices_from_helper processes_from_core \
        processes_from_helper \
        worker_from_core worker_from_worker app_from_app app_from_worker
    $(foreach f,$(CODEC_FUZZERS),$(eval $(call codec_fuzzer,$(firstword $(subst _from_, ,$(f))),$(lastword $(subst _from_, ,$(f))))))
    $(eval $(call fuzz_program,fuzz_parse,\
        $(KDL_SRC_DIR)/tests/fuzz/fuzz_parse.cc \
        $(wildcard $(KDL_SRC_DIR)/core/*.cc),-I$(KDL_SRC_DIR),\
        $(KDL_BUNDLE),$(wildcard $(KDL_SRC_DIR)/*.h \
        $(KDL_SRC_DIR)/core/*.h)))

    $(eval $(call fuzz_program,fuzz_kdl_round_trip,\
        $(KDL_SRC_DIR)/tests/fuzz/fuzz_kdl_round_trip.cc \
        $(wildcard $(KDL_SRC_DIR)/core/*.cc),-I$(KDL_SRC_DIR),\
        $(KDL_BUNDLE),$(wildcard $(KDL_SRC_DIR)/*.h \
        $(KDL_SRC_DIR)/core/*.h $(KDL_SRC_DIR)/tests/equal.h)))

    # The pinned-places service's decoder of what a client sends (pinned-folders
    # Q2): the core's wire over the schema's generated codec.
    $(eval $(call fuzz_program,fuzz_pins_from_client,\
        $(PINNED_PLACES_SRC_DIR)/tests/fuzz/fuzz_pins_from_client.cc \
        $(wildcard $(PINNED_PLACES_SRC_DIR)/core/*.cc) $(PROTOGEN_DIR)/pins.cc,\
        -I$(PINNED_PLACES_SRC_DIR) -I$(PROTOGEN_OUT),\
        $(PINNED_PLACES_BUNDLE),$(wildcard $(PINNED_PLACES_SRC_DIR)/core/*.h) \
        $(PROTOGEN_DIR)/pins.h))

    $(eval $(call fuzz_program,fuzz_client_message,\
        $(CONFIG_SRC_DIR)/tests/fuzz/fuzz_client_message.cc \
        $(wildcard $(CONFIG_SRC_DIR)/core/*.cc),-I$(CONFIG_SRC_DIR),\
        $(CONFIG_BUNDLE),$(wildcard $(CONFIG_SRC_DIR)/core/*.h)))

    # The device helper's check of an `open` path, over what the devices decoder
    # accepts (scene-workers Q2, R15). It starts from the seeds of
    # fuzz_devices_from_core, which hold an `open`.
    $(eval $(call fuzz_program,fuzz_devices_open_path,\
        $(DISPLAY_SRC_DIR)/tests/fuzz/fuzz_devices_open_path.cc \
        $(DISPLAY_SRC_DIR)/shared/transport.cc $(PROTOGEN_DIR)/devices.cc \
        $(DISPLAY_SRC_DIR)/shared/devices.cc \
        $(DISPLAY_SRC_DIR)/device-helper/core/policy.cc,\
        -I$(DISPLAY_SRC_DIR) -I$(DISPLAY_SRC_DIR)/tests/fuzz -I$(PROTOGEN_OUT),\
        $(DISPLAY_BUNDLE),$(wildcard $(DISPLAY_SRC_DIR)/shared/*.h \
        $(DISPLAY_SRC_DIR)/device-helper/core/*.h \
        $(DISPLAY_SRC_DIR)/tests/fuzz/*.h) $(PROTOGEN_DIR)/devices.h))

    # The scene's value parsers (toolkit-demo Q2): every number they give is
    # finite and in range, over any input of 64 bytes or fewer.
    $(eval $(call fuzz_program,fuzz_property_values,\
        $(DISPLAY_SRC_DIR)/tests/fuzz/fuzz_property_values.cc \
        $(filter-out $(addprefix $(DISPLAY_SRC_DIR)/scene/,\
        text_layout.cc text_paragraph.cc area_layout.cc area_layout_lines.cc \
        field_editor.cc area_editor.cc),\
        $(wildcard $(DISPLAY_SRC_DIR)/scene/*.cc)),\
        -I$(DISPLAY_SRC_DIR),$(DISPLAY_BUNDLE),\
        $(wildcard $(DISPLAY_SRC_DIR)/scene/*.h)))

    # The text layouter over the real libunibreak and SheenBidi (toolkit-demo
    # Q2): any UTF-8 of at most 4,096 bytes through R16 to R19.
    $(eval $(call fuzz_program,fuzz_text_layout,\
        $(DISPLAY_SRC_DIR)/tests/display-worker/fuzz/fuzz_text_layout.cc \
        $(DISPLAY_SRC_DIR)/scene/text_layout.cc \
        $(DISPLAY_SRC_DIR)/scene/text_paragraph.cc \
        $(DISPLAY_SRC_DIR)/scene/text_lines.cc \
        $(DISPLAY_SRC_DIR)/text/unicode.cc \
        $$(NATIVE_UNICODE_LIBS),\
        -I$(DISPLAY_SRC_DIR) -I$(DISPLAY_SRC_DIR)/display-worker \
        -I$(PROTOGEN_OUT) $$(NATIVE_UNICODE_INCLUDES),$(DISPLAY_BUNDLE),\
        $(wildcard $(DISPLAY_SRC_DIR)/display-worker/core/*.h \
        $(DISPLAY_SRC_DIR)/scene/*.h) \
        $(DISPLAY_SRC_DIR)/text/unicode.h \
        $(PROTOGEN_DIR)/app.h $(CXX_DEPS_unicode),$$(NATIVE_UNICODE_PINS)))

    # A text area in the worker's core (text-editor Q2): up to 64 KiB of text,
    # then keys, pointer events and scrolls, over the real libunibreak and
    # SheenBidi and the tests' fake shaper and sample theme.
    $(eval $(call fuzz_program,fuzz_text_area,\
        $(DISPLAY_SRC_DIR)/tests/display-worker/fuzz/fuzz_text_area.cc \
        $(wildcard $(DISPLAY_SRC_DIR)/display-worker/core/*.cc \
        $(DISPLAY_SRC_DIR)/drawing/*.cc $(DISPLAY_SRC_DIR)/scene/*.cc \
        $(DISPLAY_SRC_DIR)/shared/*.cc $(KDL_SRC_DIR)/core/*.cc) \
        $(PROTOGEN_DIR)/app.cc $(PROTOGEN_DIR)/worker.cc \
        $(DISPLAY_SRC_DIR)/text/unicode.cc \
        $$(NATIVE_UNICODE_LIBS),\
        -I$(DISPLAY_SRC_DIR) -I$(DISPLAY_SRC_DIR)/display-worker \
        -I$(KDL_SRC_DIR) -I$(PROTOGEN_OUT) $$(NATIVE_UNICODE_INCLUDES),\
        $(DISPLAY_BUNDLE),\
        $(wildcard $(DISPLAY_SRC_DIR)/display-worker/core/*.h \
        $(DISPLAY_SRC_DIR)/drawing/*.h $(DISPLAY_SRC_DIR)/scene/*.h \
        $(DISPLAY_SRC_DIR)/shared/*.h $(DISPLAY_SRC_DIR)/tests/drawing/*.h \
        $(DISPLAY_SRC_DIR)/tests/display-worker/core/placed.h) \
        $(DISPLAY_SRC_DIR)/text/unicode.h \
        $(PROTOGEN_DIR)/app.h $(PROTOGEN_DIR)/worker.h $(CXX_DEPS_unicode),\
        $$(NATIVE_UNICODE_PINS)))

    # A file Text Editor reads (text-editor Q2): up to 64 KiB through the
    # core's reader and writer.
    $(eval $(call fuzz_program,fuzz_document,\
        $(TEXT_EDITOR_SRC_DIR)/tests/fuzz/fuzz_document.cc \
        $(TEXT_EDITOR_SRC_DIR)/core/document_text.cc \
        $(APP_FRAMEWORK_SRC_DIR)/api/document_files.cc \
        $(APP_FRAMEWORK_SRC_DIR)/core/text_bytes.cc \
        $(DISPLAY_SRC_DIR)/scene/text_check.cc,\
        -I$(TEXT_EDITOR_SRC_DIR) -I$(APP_FRAMEWORK_SRC_DIR) \
        $(APP_FRAMEWORK_INCLUDES) -I$(DISPLAY_SRC_DIR),\
        $(TEXT_EDITOR_BUNDLE),\
        $(TEXT_EDITOR_SRC_DIR)/core/document_text.h \
        $(APP_FRAMEWORK_SRC_DIR)/core/text_bytes.h \
        $(DISPLAY_SRC_DIR)/scene/text_check.h))

    # A formula and a CSV file Spreadsheet reads (spreadsheet Q2): up to 64 KiB
    # through the core's parser and evaluator, and its reader and writer. Their
    # seeds are kept by hand.
    SPREADSHEET_CORE_SOURCES = $(wildcard $(SPREADSHEET_SRC_DIR)/core/*.cc)
    SPREADSHEET_CORE_HEADERS = $(wildcard $(SPREADSHEET_SRC_DIR)/core/*.h)
    $(eval $(call fuzz_program,fuzz_formula,\
        $(SPREADSHEET_SRC_DIR)/tests/fuzz/fuzz_formula.cc \
        $(SPREADSHEET_CORE_SOURCES),\
        -I$(SPREADSHEET_SRC_DIR) -I$(TOOLKIT_SRC_DIR)/include \
        $(MEMORY_INCLUDES),$(SPREADSHEET_BUNDLE),\
        $(SPREADSHEET_CORE_HEADERS)))
    $(eval $(call fuzz_program,fuzz_csv,\
        $(SPREADSHEET_SRC_DIR)/tests/fuzz/fuzz_csv.cc \
        $(SPREADSHEET_CORE_SOURCES),\
        -I$(SPREADSHEET_SRC_DIR) -I$(TOOLKIT_SRC_DIR)/include \
        $(MEMORY_INCLUDES),$(SPREADSHEET_BUNDLE),\
        $(SPREADSHEET_CORE_HEADERS)))

    # An app's manifest (desktop Q2): any bytes of at most 4 KiB through the
    # core's reader, over our KDL parser. Its seeds are kept by hand.
    $(eval $(call fuzz_program,fuzz_manifest,\
        $(DISPLAY_SRC_DIR)/tests/fuzz/fuzz_manifest.cc \
        $(DISPLAY_SRC_DIR)/display-core/core/manifest.cc \
        $(DISPLAY_SRC_DIR)/scene/menus.cc \
        $(wildcard $(KDL_SRC_DIR)/core/*.cc),\
        -I$(KDL_SRC_DIR) -I$(DISPLAY_SRC_DIR) \
        -I$(DISPLAY_SRC_DIR)/display-core,$(DISPLAY_BUNDLE),\
        $(DISPLAY_SRC_DIR)/display-core/core/manifest.h \
        $(wildcard $(DISPLAY_SRC_DIR)/scene/*.h $(KDL_SRC_DIR)/*.h \
        $(KDL_SRC_DIR)/core/*.h)))

    # An icon file (desktop Q2): any bytes of at most 40 KiB through the
    # toolkit's PAM decoder. Its seeds are kept by hand.
    $(eval $(call fuzz_program,fuzz_icon,\
        $(TOOLKIT_SRC_DIR)/tests/fuzz/fuzz_icon.cc \
        $(TOOLKIT_SRC_DIR)/core/icons.cc,\
        -I$(TOOLKIT_SRC_DIR) -I$(TOOLKIT_SRC_DIR)/include \
        -I$(DISPLAY_SRC_DIR) -I$(PROTOGEN_OUT),$(TOOLKIT_BUNDLE),\
        $(TOOLKIT_SRC_DIR)/core/icons.h $(TOOLKIT_SRC_DIR)/core/ports.h \
        $(PROTOGEN_DIR)/app.h))

    # The harnesses, in the order they run: both goals below use this one list.
    FUZZ_HARNESSES := $(addprefix fuzz_,$(CODEC_FUZZERS)) fuzz_devices_open_path \
        fuzz_property_values fuzz_text_layout fuzz_text_area fuzz_document \
        fuzz_formula fuzz_csv fuzz_parse fuzz_kdl_round_trip \
        fuzz_client_message fuzz_pins_from_client fuzz_manifest fuzz_icon
    FUZZ_BUILT   ?= $(FUZZ_OBJ)/built

    .PHONY: _fuzz-programs _fuzz-link _print-fuzz-harnesses
    _fuzz-programs: $(addprefix _fuzz-built-,$(FUZZ_HARNESSES))

    # The gate's `fuzz builds` links every harness, so a change that breaks
    # one fails at commit, not in the next audit's fuzz check (W106).
    _fuzz-link: $(foreach harness,$(FUZZ_HARNESSES),$(call stamped,fuzz-$(harness)).key)

    # One line a harness: <harness> <program> <key file> <seed corpus folder>
    # <header list>... [-- <pin file>...]: a header list for each unit, as the
    # compile writes it beside the unit's key file.
    _print-fuzz-harnesses:
	@$(foreach harness,$(FUZZ_HARNESSES),echo '$(harness) $(FUZZ_OBJ)/$(harness) $(call stamped,fuzz-$(harness)).key $($(harness)_SEEDS) $(patsubst %.key,%.d,$($(harness)_UNITS))$(if $($(harness)_PINS), -- $($(harness)_PINS))';)

    # ── text-area-speed (text-editor Q3) ──────────────────────────────────────
    # A native program, optimised and unsanitised, that times a text area over
    # the worker's core and the toolkit's copy of its text; the audit runs it
    # through `make _text-area-speed` (and text-app-speed through `make
    # _text-app-speed`) and a figure over its limit fails the run. Nothing here
    # is in the gate.
    SPEED_OBJ     := $(OBJ)/speed
    # Every speed program runs with malloc keeping the pages it frees, so a
    # warm-up faults them in and the timed runs measure the code, not the
    # VM's first-touch faults (steadier-speed-checks R23).
    SPEED_MALLOC  := glibc.malloc.mmap_max=0:glibc.malloc.trim_threshold=68719476736
    SPEED_ENV     := GLIBC_TUNABLES=$(SPEED_MALLOC)
    # The worker's core, the shared units and the generated codecs, which both
    # programs of this section are made of.
    SPEED_COMMON_SOURCES = $(wildcard $(DISPLAY_SRC_DIR)/display-worker/core/*.cc \
        $(DISPLAY_SRC_DIR)/drawing/*.cc $(DISPLAY_SRC_DIR)/scene/*.cc \
        $(DISPLAY_SRC_DIR)/shared/*.cc $(DISPLAY_SRC_DIR)/text/*.cc \
        $(DISPLAY_SRC_DIR)/render/*.cc $(KDL_SRC_DIR)/core/*.cc) \
        $(PROTOGEN_DIR)/app.cc $(PROTOGEN_DIR)/worker.cc
    SPEED_SOURCES  = $(SPEED_COMMON_SOURCES) \
        $(TOOLKIT_SRC_DIR)/core/area_copy.cc \
        $(TOOLKIT_SRC_DIR)/core/area_text_body.cc \
        $(DISPLAY_SRC_DIR)/tests/speed/text_area_speed.cc
    # sheet-speed adds the toolkit's copy of a grid's cells and Spreadsheet's
    # core (spreadsheet Q3).
    SHEET_SPEED_SOURCES = $(SPEED_COMMON_SOURCES) \
        $(TOOLKIT_SRC_DIR)/core/grid_copy.cc \
        $(wildcard $(SPREADSHEET_SRC_DIR)/core/*.cc) \
        $(DISPLAY_SRC_DIR)/tests/speed/sheet_speed.cc
    # text-app-speed adds the toolkit, which the worker answers over an `app`
    # connection held in memory (file-tracking Q5), and the undo library its
    # text fields and areas keep their steps in.
    TEXT_APP_UNDO_SOURCES = $(wildcard $(UNDO_SRC_DIR)/core/*.cc \
        $(UNDO_SRC_DIR)/api/*.cc)
    TEXT_APP_SPEED_SOURCES = $(SPEED_COMMON_SOURCES) \
        $(wildcard $(TOOLKIT_SRC_DIR)/core/*.cc $(TOOLKIT_SRC_DIR)/api/*.cc \
        $(TOOLKIT_SRC_DIR)/sys/*.cc) $(TEXT_APP_UNDO_SOURCES) \
        $(DISPLAY_SRC_DIR)/tests/speed/text_app_speed.cc
    TEXT_APP_UNDO_UNITS = $(patsubst %.cc,$(SPEED_OBJ)/units/%.key,$(TEXT_APP_UNDO_SOURCES))
    TEXT_APP_SPEED_UNITS = $(patsubst %.cc,$(SPEED_OBJ)/units/%.key,$(TEXT_APP_SPEED_SOURCES))
    SPEED_UNITS    = $(patsubst %.cc,$(SPEED_OBJ)/units/%.key,$(SPEED_SOURCES))
    SHEET_SPEED_UNITS = $(patsubst %.cc,$(SPEED_OBJ)/units/%.key,$(SHEET_SPEED_SOURCES))
    SPEED_HEADERS  = $(wildcard $(DISPLAY_SRC_DIR)/display-worker/core/*.h \
        $(DISPLAY_SRC_DIR)/drawing/*.h $(DISPLAY_SRC_DIR)/scene/*.h \
        $(DISPLAY_SRC_DIR)/shared/*.h $(DISPLAY_SRC_DIR)/text/*.h \
        $(DISPLAY_SRC_DIR)/render/*.h $(TOOLKIT_SRC_DIR)/core/*.h \
        $(DISPLAY_SRC_DIR)/tests/drawing/*.h $(DISPLAY_SRC_DIR)/tests/text/*.h \
        $(DISPLAY_SRC_DIR)/tests/render/*.h tests/support/check.h \
        $(DISPLAY_SRC_DIR)/tests/display-worker/core/placed.h \
        $(DISPLAY_SRC_DIR)/tests/display-worker/core/shown_text.h \
        $(SPREADSHEET_SRC_DIR)/core/*.h $(TOOLKIT_SRC_DIR)/api/*.h \
        $(TOOLKIT_SRC_DIR)/sys/*.h $(TOOLKIT_SRC_DIR)/tests/*.h \
        $(TOOLKIT_SRC_DIR)/include/solibre/toolkit/*.h \
        $(UNDO_SRC_DIR)/include/solibre/undo/*.h \
        $(DISPLAY_SRC_DIR)/tests/speed/*.h) $(PATHS_H) \
        $(PROTOGEN_DIR)/app.h $(PROTOGEN_DIR)/worker.h $(CXX_DEPS_unicode) \
        $(CXX_DEPS_display-text)
    # The toolkit's folder is searched before the worker's: the program names
    # core/area_copy.h and core/scene_tree.h, which are in one each.
    SPEED_CPPFLAGS = -I$(SERVICE_KIT_SRC_DIR) \
        -I$(DISPLAY_SRC_DIR) -I$(TOOLKIT_SRC_DIR) \
        -I$(TOOLKIT_SRC_DIR)/include $(MEMORY_INCLUDES) $(UNDO_INCLUDES) \
        -I$(DISPLAY_SRC_DIR)/display-worker \
        -I$(KDL_SRC_DIR) -I$(PROTOGEN_OUT) $(NATIVE_UNICODE_INCLUDES) \
        $(NATIVE_TEXT_INCLUDES) -I$(SPREADSHEET_SRC_DIR) \
        -I$(TOOLKIT_SRC_DIR)/tests -I$(OBJ)/include
    SPEED_FLAGS    = --config=$(CURDIR)/$(SETTINGS)/native-cxx.cfg $(CXX_LANGUAGE) \
        $(CXX_WARNINGS) -O2 -g -DNDEBUG $(SPEED_CPPFLAGS)

    $(SPEED_OBJ)/units/%.key: %.cc $(SPEED_HEADERS) $(NATIVE_CXX_DEPS)
	$(unit_compile) $(TEST_CXX) $(SPEED_FLAGS) -c -o $(@:.key=.o) $<

    # The undo library's units name `core/undo_steps.h` from its own folder.
    $(TEXT_APP_UNDO_UNITS): $(SPEED_OBJ)/units/%.key: %.cc $(SPEED_HEADERS) $(NATIVE_CXX_DEPS)
	$(unit_compile) $(TEST_CXX) $(SPEED_FLAGS) -I$(UNDO_SRC_DIR) -c -o $(@:.key=.o) $<

    -include $(wildcard $(SPEED_OBJ)/units/*/*/*/*.d $(SPEED_OBJ)/units/*/*/*/*/*.d \
        $(SPEED_OBJ)/units/*/*/*/*/*/*.d $(SPEED_OBJ)/units/*/*/*/*/*/*/*.d)

    $(call stamped,speed-text-area-speed).key: $(SPEED_UNITS) \
        $(call missing,$(SPEED_OBJ)/text-area-speed)
	$(call program_link,$@,$(SPEED_OBJ)/text-area-speed) $(TEST_CXX) $(SPEED_FLAGS) \
		$(SPEED_UNITS) $(NATIVE_UNICODE_LIBS) $(NATIVE_TEXT_LIBS) $(TEST_CXX_LINK)

    $(call stamped,speed-text-app-speed).key: $(TEXT_APP_SPEED_UNITS) \
        $(call missing,$(SPEED_OBJ)/text-app-speed)
	$(call program_link,$@,$(SPEED_OBJ)/text-app-speed) $(TEST_CXX) $(SPEED_FLAGS) \
		$(TEXT_APP_SPEED_UNITS) $(NATIVE_UNICODE_LIBS) $(NATIVE_TEXT_LIBS) $(TEST_CXX_LINK)

    # Builds the programs alone, so the audit builds them with every processor
    # before it runs them at the timed check's priority.
    .PHONY: _text-area-speed-build
    _text-area-speed-build: $(call stamped,speed-text-area-speed).key \
        $(call stamped,speed-text-app-speed).key

    # The worker alone (text-editor Q3): one over its limit fails the program.
    # Each program has its own goal, so the audit gives it its own wait, run
    # and retry (steadier-speed-checks R4).
    .PHONY: _text-area-speed
    _text-area-speed: $(call stamped,speed-text-area-speed).key
	$(SPEED_ENV) $(SPEED_OBJ)/text-area-speed

    # The toolkit and the worker together (Q5).
    .PHONY: _text-app-speed
    _text-app-speed: $(call stamped,speed-text-app-speed).key
	$(SPEED_ENV) $(SPEED_OBJ)/text-app-speed

    # A run of the joined program on small texts, to show it works.
    .PHONY: _text-app-speed-quick
    _text-app-speed-quick: $(call stamped,speed-text-app-speed).key
	$(SPEED_OBJ)/text-app-speed --quick

    # ── sheet-speed (spreadsheet Q3) ──────────────────────────────────────────
    # The same native program, built the same way, that times Spreadsheet's core
    # and a grid in the worker's core; the audit runs it through
    # `make _sheet-speed`, and a figure over its target fails the run. Nothing
    # here is in the gate.
    $(call stamped,speed-sheet-speed).key: $(SHEET_SPEED_UNITS) \
        $(call missing,$(SPEED_OBJ)/sheet-speed)
	$(call program_link,$@,$(SPEED_OBJ)/sheet-speed) $(TEST_CXX) $(SPEED_FLAGS) \
		$(SHEET_SPEED_UNITS) $(NATIVE_UNICODE_LIBS) $(NATIVE_TEXT_LIBS) $(TEST_CXX_LINK)

    .PHONY: _sheet-speed-build
    _sheet-speed-build: $(call stamped,speed-sheet-speed).key

    .PHONY: _sheet-speed
    _sheet-speed: $(call stamped,speed-sheet-speed).key
	$(SPEED_ENV) $(SPEED_OBJ)/sheet-speed

    # ── slider-speed (canvas-slider Q1) ───────────────────────────────────────
    # The toolkit and the worker as text-app-speed builds them, timing a drag
    # of a slider's knob; the audit runs it through `make _slider-speed`.
    # Nothing here is in the gate.
    SLIDER_SPEED_SOURCES = $(filter-out %/text_app_speed.cc, \
        $(TEXT_APP_SPEED_SOURCES)) $(DISPLAY_SRC_DIR)/tests/speed/slider_speed.cc
    SLIDER_SPEED_UNITS = \
        $(patsubst %.cc,$(SPEED_OBJ)/units/%.key,$(SLIDER_SPEED_SOURCES))

    $(call stamped,speed-slider-speed).key: $(SLIDER_SPEED_UNITS) \
        $(call missing,$(SPEED_OBJ)/slider-speed)
	$(call program_link,$@,$(SPEED_OBJ)/slider-speed) $(TEST_CXX) \
		$(SPEED_FLAGS) $(SLIDER_SPEED_UNITS) $(NATIVE_UNICODE_LIBS) \
		$(NATIVE_TEXT_LIBS) $(TEST_CXX_LINK)

    .PHONY: _slider-speed-build
    _slider-speed-build: $(call stamped,speed-slider-speed).key

    .PHONY: _slider-speed
    _slider-speed: $(call stamped,speed-slider-speed).key
	$(SPEED_ENV) $(SPEED_OBJ)/slider-speed

    # ── controls-speed (controls-state-in-app-part-1 Q1, Q2) ──────────────────
    # The toolkit and the worker as text-app-speed builds them, timing a click
    # of a switch and a drag of a split view's divider, whose state the app
    # holds; the audit runs it through `make _controls-speed`. Nothing here is
    # in the gate.
    CONTROLS_SPEED_SOURCES = $(filter-out %/text_app_speed.cc, \
        $(TEXT_APP_SPEED_SOURCES)) \
        $(DISPLAY_SRC_DIR)/tests/speed/controls_speed.cc
    CONTROLS_SPEED_UNITS = \
        $(patsubst %.cc,$(SPEED_OBJ)/units/%.key,$(CONTROLS_SPEED_SOURCES))

    $(call stamped,speed-controls-speed).key: $(CONTROLS_SPEED_UNITS) \
        $(call missing,$(SPEED_OBJ)/controls-speed)
	$(call program_link,$@,$(SPEED_OBJ)/controls-speed) $(TEST_CXX) \
		$(SPEED_FLAGS) $(CONTROLS_SPEED_UNITS) $(NATIVE_UNICODE_LIBS) \
		$(NATIVE_TEXT_LIBS) $(TEST_CXX_LINK)

    .PHONY: _controls-speed-build
    _controls-speed-build: $(call stamped,speed-controls-speed).key

    .PHONY: _controls-speed
    _controls-speed: $(call stamped,speed-controls-speed).key
	$(SPEED_ENV) $(SPEED_OBJ)/controls-speed

    # ── image-pieces-speed (canvas-slider Q2) ─────────────────────────────────
    # The worker's core alone, as text-area-speed builds it, timing scrolled
    # frames of an image of pieces; the audit runs it through
    # `make _image-pieces-speed`. Nothing here is in the gate.
    IMAGE_PIECES_SPEED_SOURCES = $(SPEED_COMMON_SOURCES) \
        $(DISPLAY_SRC_DIR)/tests/speed/image_pieces_speed.cc
    IMAGE_PIECES_SPEED_UNITS = \
        $(patsubst %.cc,$(SPEED_OBJ)/units/%.key,$(IMAGE_PIECES_SPEED_SOURCES))

    $(call stamped,speed-image-pieces-speed).key: $(IMAGE_PIECES_SPEED_UNITS) \
        $(call missing,$(SPEED_OBJ)/image-pieces-speed)
	$(call program_link,$@,$(SPEED_OBJ)/image-pieces-speed) $(TEST_CXX) \
		$(SPEED_FLAGS) $(IMAGE_PIECES_SPEED_UNITS) $(NATIVE_UNICODE_LIBS) \
		$(NATIVE_TEXT_LIBS) $(TEST_CXX_LINK)

    .PHONY: _image-pieces-speed-build
    _image-pieces-speed-build: $(call stamped,speed-image-pieces-speed).key

    .PHONY: _image-pieces-speed
    _image-pieces-speed: $(call stamped,speed-image-pieces-speed).key
	$(SPEED_ENV) $(SPEED_OBJ)/image-pieces-speed

    # ── libinput (R11, R12, R28, R37) ─────────────────────────────────────────
    # Built unmodified against our libudev, libevdev and mtdev, by the Meson
    # template. Its library folder, and its data and settings folders, lie
    # outside the prefix, so the install goes through the staging folder and
    # nothing lands outside build/obj. The quirks files are copied from its
    # source, one rule each, which is also why a release that adds one needs
    # no edit here (R37).
    $(eval $(call meson_library,LIBINPUT))
    LIBINPUT_QUIRKS := $(notdir $(wildcard $(LIBINPUT_SRC)/quirks/*.quirks))
    LIBINPUT_QUIRK_DIR := $(BUNDLES)/$(LIBINPUT_BUNDLE)/libinput
    LIBINPUT_QUIRK_FILES := $(addprefix $(LIBINPUT_QUIRK_DIR)/,$(LIBINPUT_QUIRKS))
    $(foreach q,$(LIBINPUT_QUIRKS),$(eval $(call copy_file,$(LIBINPUT_QUIRK_DIR)/$(q),\
        $(LIBINPUT_SRC)/quirks/$(q),$(LIBINPUT_SRC)/.get-version)))
    LIBINPUT_FILES += $(addprefix libinput/,$(addsuffix :0644,$(LIBINPUT_QUIRKS)))
    $(LIBINPUT_BUNDLE)_FILES := $(LIBINPUT_FILES)

    # ── xkeyboard-config ──────────────────────────────────────────────────────
    # The keymap data, installed by its own Meson build (it has no compiled
    # parts, so no cross file) and synced into the xkbcommon bundle's xkb
    # folder with each symlink there followed. Its options are in a fragment of
    # their own, so they rebuild the data and not the library (R14). Its
    # digest lists the folder's files with their hashes (R37).
    XKBDATA_SRC    := $(VENDOR_LIBRARIES)/$(XKBDATA_PACKAGE)/src
    XKBDATA_WORK   := $(OBJ)/xkeyboard-config
    XKBDATA_PREFIX := $(CURDIR)/$(XKBDATA_WORK)/prefix
    XKBDATA_TREE   := $(BUNDLES)/$(XKBCOMMON_BUNDLE)/xkb

    include $(XKBCOMMON_SRC_DIR)/xkeyboard-config.mk

    $(SETTINGS)/xkeyboard-config: FORCE | $(SETTINGS)
	$(file >$@.new,$(XKBDATA_OPTIONS) $(XKBDATA_BASE))
	$(INSTALL_NEW)

    $(DIGESTS)/xkb-data: $(call stamped,xkeyboard-config)
	$(NO_COMMAND)

    define XKBDATA_SCRIPT
src=$$1 meson=$$2; shift 2; "$$meson" setup "$$STORE_BUILD/build" "$$src" --buildtype=release --prefix="$$STORE_PREFIX" "$$@" >/dev/null && "$$meson" install -C "$$STORE_BUILD/build" --quiet --destdir "$$DESTDIR"
    endef

    $(call stamped,xkeyboard-config): $(XKBDATA_SRC)/.get-version \
        $(XKBCOMMON_SRC_DIR)/xkeyboard-config.mk $(SETTINGS)/xkeyboard-config \
        $(call missing,$(DIGESTS)/xkb-data)
	mkdir -p $(XKBDATA_WORK) $(XKBDATA_TREE) $(DIGESTS) $(dir $@)
	$(call target_build,xkeyboard-config,$(call pin_of,$(XKBDATA_SRC)) \
		$(XKBCOMMON_SRC_DIR)/xkeyboard-config.mk $(SETTINGS)/xkeyboard-config,\
		$(MESON) ninja) sh -c '$(XKBDATA_SCRIPT)' sh $(XKBDATA_SRC) $(MESON) \
		$(XKBDATA_OPTIONS)
	rsync -rL --checksum --delete $(XKBDATA_PREFIX)/$(XKBDATA_BASE)/ $(XKBDATA_TREE)/
	cp $(XKBDATA_SRC)/COPYING $(XKBDATA_TREE)/COPYING
	(cd $(XKBDATA_TREE) && find . -type f | LC_ALL=C sort | xargs sha256sum) \
		>$(DIGESTS)/xkb-data.new
	$(call INSTALL_TO,$(DIGESTS)/xkb-data)

    .PHONY: _libraries
    _libraries: $(DIGESTS)/xkb-data $(LIBINPUT_QUIRK_FILES) $(foreach id,$(LIBRARIES),\
        $(DIGESTS)/$($(id)_NAME) $($(id)_FILE) $(call licence_files,$(id)) \
        $(BUNDLES)/$($(id)_BUNDLE)/manifest.kdl)

    # ── Fonts ─────────────────────────────────────────────────────────────────
    # Each font bundle's fragment lists its files as <vendor package>:<path in
    # its src/>:<name in the bundle> words, the licences included, so the list
    # is the bundle's exact contents (R33). One stamp rule per bundle copies
    # each file when its content changed, removes any file the list doesn't
    # name, and installs a digest of the listed files, which changes only when
    # a byte does (R14). Every name is quoted in the shell: Noto's are
    # NotoSansArabic[wdth,wght].ttf.
    VENDOR_FONTS := vendor/fonts
    FONTS_WORK   := $(OBJ)/fonts

    include $(INTER_FONT_SRC_DIR)/build.mk
    include $(NOTOSANS_FONT_SRC_DIR)/build.mk
    include $(EMOJI_FONT_SRC_DIR)/build.mk
    include $(MONO_FONT_SRC_DIR)/build.mk

    FONT_BUNDLES := INTER NOTOSANS EMOJI MONO

    font_package = $(word 1,$(subst :, ,$(1)))
    font_path    = $(word 2,$(subst :, ,$(1)))
    font_name    = $(word 3,$(subst :, ,$(1)))
    font_pins    = $(foreach p,$(sort $(foreach w,$($(1)_FONT_FILES),\
        $(call font_package,$(w)))),$(VENDOR_FONTS)/$(p)/src/.get-version)
    font_pin_files = $(foreach p,$(sort $(foreach w,$($(1)_FONT_FILES),\
        $(call font_package,$(w)))),$(VENDOR_FONTS)/$(p)/get.sh)
    font_quoted  = $(foreach w,$($(1)_FONT_FILES),"$(call font_name,$(w))")
    font_folder  = $(BUNDLES)/$($(1)_FONT_BUNDLE)
    font_prefix  = $(CURDIR)/$(FONTS_WORK)/$($(1)_FONT_BUNDLE)/prefix
    font_pairs   = $(foreach w,$($(1)_FONT_FILES),\
        "$(VENDOR_FONTS)/$(call font_package,$(w))/src/$(call font_path,$(w))" \
        "$(call font_name,$(w))")
    font_copies  = $(foreach w,$($(1)_FONT_FILES),\
        cp "$(call font_prefix,$(1))/$(call font_name,$(w))" \
        "$(call font_folder,$(1))/$(call font_name,$(w)).new" && \
        $(call INSTALL_TO,"$(call font_folder,$(1))/$(call font_name,$(w))") &&) true
    font_prune   = cd $(call font_folder,$(1)) && for f in *; do \
        case "$$f" in $(foreach w,$($(1)_FONT_FILES),\
        "$(call font_name,$(w))"|)manifest.kdl|manifest.kdl.new) ;; \
        *) rm -rf -- "$$f" ;; esac; done

    # Each listed file is the entry's, under its name in the bundle (R42).
    define FONT_SCRIPT
dest="$$DESTDIR$$STORE_PREFIX"; mkdir -p "$$dest"; while test $$# -gt 0; do cp "$$1" "$$dest/$$2" || exit 1; shift 2; done
    endef

    define font_bundle_rule
    $$(DIGESTS)/font-$$($(1)_FONT_BUNDLE): $$(call stamped,font-$$($(1)_FONT_BUNDLE))
	$$(NO_COMMAND)

    $$(call stamped,font-$$($(1)_FONT_BUNDLE)): $$($(1)_FONT_SRC_DIR)/build.mk \
        $$(call font_pins,$(1)) $$(call missing,$$(DIGESTS)/font-$$($(1)_FONT_BUNDLE)) \
        | $$(BUNDLES)/$$($(1)_FONT_BUNDLE)/manifest.kdl
	mkdir -p $$(FONTS_WORK)/$$($(1)_FONT_BUNDLE) $$(call font_folder,$(1)) \
		$$(DIGESTS) $$(dir $$@)
	$$(call target_build,font-$$($(1)_FONT_BUNDLE),\
		$$(call font_pin_files,$(1)) $$($(1)_FONT_SRC_DIR)/build.mk,,,\
		$$(call font_prefix,$(1))) sh -c '$$(FONT_SCRIPT)' sh $$(call font_pairs,$(1))
	$$(call font_copies,$(1))
	$$(call font_prune,$(1))
	cd $$(call font_folder,$(1)) && sha256sum -- $$(call font_quoted,$(1)) \
		>$$(CURDIR)/$$(FONTS_WORK)/$$($(1)_FONT_BUNDLE)/digest
	cp $$(FONTS_WORK)/$$($(1)_FONT_BUNDLE)/digest \
		$$(DIGESTS)/font-$$($(1)_FONT_BUNDLE).new
	$$(call INSTALL_TO,$$(DIGESTS)/font-$$($(1)_FONT_BUNDLE))
    endef

    $(foreach f,$(FONT_BUNDLES),$(eval $(call font_bundle_rule,$(f))))

    FONT_DIGESTS   := $(foreach f,$(FONT_BUNDLES),$(DIGESTS)/font-$($(f)_FONT_BUNDLE))
    FONT_MANIFESTS := $(foreach f,$(FONT_BUNDLES),\
        $(BUNDLES)/$($(f)_FONT_BUNDLE)/manifest.kdl)

    .PHONY: _fonts
    _fonts: $(FONT_DIGESTS) $(FONT_MANIFESTS)

    # A target build's folder holds only its prefix link now (a font bundle's
    # also its digest): what the base's layout kept there, its build tree and
    # outputs, goes (R29). The sysroot's folder holds the sysroot link alone.
    TARGET_WORKS = $(MUSL_WORK) $(BASH_WORK) $(TOYBOX_WORK) $(KOBJ) \
        $(OBJ)/kernel-headers $(LIBCXX_WORK) $(foreach id,$(LIBRARIES),$($(id)_WORK)) \
        $(XKBDATA_WORK) $(foreach f,$(FONT_BUNDLES),$(FONTS_WORK)/$($(f)_FONT_BUNDLE))
    PRUNE_OLD_TARGETS = for d in $(TARGET_WORKS); do test ! -d $$d || find $$d \
        -mindepth 1 -maxdepth 1 ! -name prefix ! -name digest -exec rm -rf {} +; \
        done; test ! -d $(TOOLCHAIN) || find $(TOOLCHAIN) -mindepth 1 -maxdepth 1 \
        ! -name sysroot -exec rm -rf {} +

    # The folders of our bundles held an object for each source, and the archives
    # and programs as files; now they hold key files, header lists and links
    # (R29, R46).
    BUNDLE_WORKS = $(BUILD_INIT) $(BUILD_SANDBOX) $(SANDBOX_MUSL_WORK) $(UDEV_WORK) \
        $(KDL_WORK) $(KIT_WORK) $(CONFIG_WORK) $(PINNED_PLACES_WORK) $(GUICHECK_WORK) $(DISPLAY_WORK) \
        $(GRAPHICS_WORK) $(WORKER_WORK) $(CLIENT_WORK) $(TOOLKIT_WORK) $(DEMO_WORK) \
        $(DESKTOP_WORK) $(FILES_WORK) $(TEXT_EDITOR_WORK) $(SPREADSHEET_WORK) $(SYSTEM_SETTINGS_WORK) $(OBJ)/device-helper $(OBJ)/process-helper \
        $(FUZZ_OBJ)
    PRUNE_OLD_BUNDLES = for d in $(BUNDLE_WORKS); do test ! -d $$d || find $$d \
        \( -name '*.o' -o -name '*.new' \) -exec rm -f {} +; done

    .PHONY: _prune-bundles
    _prune-bundles:
	@$(PRUNE_OLD_BUNDLES)

    .PHONY: _prune-targets
    _prune-targets:
	@$(PRUNE_OLD_TARGETS)

    # ── gui-check (R29 to R32, R35, R36, R40) ─────────────────────────────────
    # Compiled object by object with the target's C++ flags and a macro for the
    # bundle and the file of each case font, then linked against the library
    # files of its Links in build/obj/bundles/, with the runpath of their
    # bundles. libevdev and mtdev are only for the linker to check what libinput
    # needs. Its objects follow the digests of the toolchain and of the
    # libraries, whose headers they read, and a flags file installed only when
    # the flags change.
    GUICHECK_WORK     := $(OBJ)/gui-check
    GUICHECK_COMMAND  := gui-check
    GUICHECK_FILES    := $(GUICHECK_COMMAND):0755 manifest.kdl:0644
    GUICHECK_FILE     := $(BUNDLES)/$(GUICHECK_BUNDLE)/$(GUICHECK_COMMAND)
    GUICHECK_LINKS    := $(UDEV_BUNDLE) $(LIBINPUT_BUNDLE) $(XKBCOMMON_BUNDLE) \
        $(FREETYPE_BUNDLE) $(HARFBUZZ_BUNDLE) $(LIBCXX_BUNDLE)
    # What libinput needs in turn, which the linker finds but gui-check does not
    # link.
    GUICHECK_LINK_ONLY := $(LIBEVDEV_BUNDLE) $(MTDEV_BUNDLE)
    # The libraries by file: all the Links but libc++, which the link names with
    # -l and which a test replaces with its own.
    GUICHECK_LIBRARIES = $(foreach b,$(filter-out $(LIBCXX_BUNDLE),$(GUICHECK_LINKS)),\
        $(BUNDLES)/$(b)/$(call list_file,$(firstword $($(b)_FILES))))
    GUICHECK_LINK_LIBS ?= -nostdlib++ -lc++
    GUICHECK_SOURCES  := $(wildcard $(GUICHECK_SRC_DIR)/*.cc) \
        $(call src_wildcard,$(GUICHECK_SRC_DIR)/*/*.cc)
    GUICHECK_OBJECTS  := $(GUICHECK_SOURCES:$(GUICHECK_SRC_DIR)/%.cc=$(GUICHECK_WORK)/%.key)

    # The bundle and the file of each font a case reads, from the fonts'
    # fragments: SOLIBRE_GUI_FONT_<font>_BUNDLE and _FILE.
    GUICHECK_FONT_FLAGS = $(foreach f,$(FONT_BUNDLES),\
        -DSOLIBRE_GUI_FONT_$(f)_BUNDLE='"$($(f)_FONT_BUNDLE)"' \
        -DSOLIBRE_GUI_FONT_$(f)_FILE='"$($(f)_CASE_FONT)"')
    # The prefixes' include folders of the libraries whose headers it reads.
    GUICHECK_LIBRARY_INCLUDES = $(UDEV_PREFIX)/include $(LIBINPUT_PREFIX)/include \
        $(XKBCOMMON_PREFIX)/include $(FREETYPE_PREFIX)/include/freetype2 \
        $(HARFBUZZ_PREFIX)/include/harfbuzz
    GUICHECK_CXXFLAGS = -I$(GUICHECK_SRC_DIR) -I$(OBJ)/include \
        $(addprefix -isystem ,$(GUICHECK_LIBRARY_INCLUDES)) $(GUICHECK_FONT_FLAGS)
    GUICHECK_FLAGS_FILE := $(OBJ)/gui-check-flags
    GUICHECK_DIGESTS  = $(DIGESTS)/toolchain $(call link_digests,$(GUICHECK_LINKS))

    $(GUICHECK_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(GUICHECK_CXXFLAGS))
	$(INSTALL_NEW)

    # Lints each source given with clang-tidy, as many at once as the
    # processors and the free memory allow (scripts/lib/jobs-by-memory.sh), through the
    # gate's cache script, which skips a source found clean before with the
    # same inputs when TIDY_CACHE names the cache. The compiler's arguments
    # follow the call. A function of $(call), so expanded when called.
    edge_tidy = printf '%s\n' $(1) | xargs -P "$$(sh scripts/lib/jobs-by-memory.sh tidy)" -I{} \
        sh scripts/lib/clang-tidy-with-cache.sh {}

    # The audit's lint of gui-check's edges, every source outside core/, which
    # read the libraries' headers and which the gate cannot compile natively:
    # clang-tidy with the flags every object gets and the target's config,
    # and Cppcheck with the include folders. The core is linted by the gate.
    GUICHECK_EDGE_SOURCES = $(filter-out $(GUICHECK_SRC_DIR)/core/%,$(GUICHECK_SOURCES))
    GUICHECK_TIDY = $(call edge_tidy,$(GUICHECK_EDGE_SOURCES)) \
        --config=$(CURDIR)/$(SETTINGS)/target-cxx.cfg $(CXX_LANGUAGE) \
        $(CXX_WARNINGS) -O2 $(GUICHECK_CXXFLAGS)
    GUICHECK_CPPCHECK = cppcheck --std=c++20 --language=c++ --quiet \
        --enable=warning,portability,unusedFunction --inline-suppr \
        --error-exitcode=1 -I$(GUICHECK_SRC_DIR) -I$(OBJ)/include \
        $(addprefix -I,$(GUICHECK_LIBRARY_INCLUDES)) $(GUICHECK_EDGE_SOURCES)

    .PHONY: _lint-gui-check
    _lint-gui-check:
	$(GUICHECK_TIDY)
	$(GUICHECK_CPPCHECK)

    GUICHECK_OBJECT_DEPS = $(GUICHECK_FLAGS_FILE) $(GUICHECK_DIGESTS)

    GUICHECK_ORDER := $(PATHS_H) $(IDENTITIES_H)
    $(GUICHECK_WORK)/%.key: $(GUICHECK_SRC_DIR)/%.cc $(GUICHECK_OBJECT_DEPS) | $(GUICHECK_ORDER)
	$(unit_compile) $(CXX_TARGET) $(GUICHECK_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(GUICHECK_WORK)/*.d $(GUICHECK_WORK)/*/*.d)

    $(GUICHECK_FILE): $(call stamped,gui-check)
	$(NO_COMMAND)

    GUICHECK_KEY := $(call stamped,gui-check).key
    GUICHECK_PROGRAM := $(GUICHECK_WORK)/gui-check

    $(call stamped,gui-check).key: $(GUICHECK_OBJECTS) $(GUICHECK_DIGESTS) \
        $(call missing,$(GUICHECK_PROGRAM))
	$(call program_link,$@,$(GUICHECK_PROGRAM),$(call digest_text,$(GUICHECK_DIGESTS))) \
		$(CXX_TARGET_DRIVER) $(call library_ldflags,$(GUICHECK_LINKS),$(GUICHECK_LINK_ONLY)) \
		$(GUICHECK_OBJECTS) $(GUICHECK_LIBRARIES) $(GUICHECK_LINK_LIBS)

    $(call stamped,gui-check): $(GUICHECK_KEY) $(call missing,$(GUICHECK_FILE))
	mkdir -p $(BUNDLES)/$(GUICHECK_BUNDLE) $(dir $@)
	cp -L $(GUICHECK_PROGRAM) $(GUICHECK_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(GUICHECK_FILE).new
	$(call INSTALL_TO,$(GUICHECK_FILE)) && touch $@

    .PHONY: _gui-check
    _gui-check: $(GUICHECK_FILE) $(BUNDLES)/$(GUICHECK_BUNDLE)/manifest.kdl

    # ── The display core (display-core R9 to R20, R29 to R31) ─────────────────
    # Compiled object by object with the target's C++ flags, from its own
    # sources and the shared facts', and linked with the KDL parser's archive
    # and the library files of its Links, with the runpath of their bundles.
    # libevdev and mtdev are only for the linker to check what libinput
    # needs. Its objects follow the toolchain's digest and a flags file
    # installed only when the flags change, and the headers they read, the
    # libraries' and libc++'s included, through their dependency files, so a
    # library that is remade to the same bytes recompiles nothing, and are
    # compiled after the libraries are made. The link follows the libraries'
    # digests.
    DISPLAY_CORE_SRC_DIR := $(DISPLAY_SRC_DIR)/display-core
    DISPLAY_WORK      := $(OBJ)/display
    DISPLAY_FILE      := $(BUNDLES)/$(DISPLAY_BUNDLE)/$(DISPLAY_CORE_COMMAND)
    DISPLAY_LINKS     := $(UDEV_BUNDLE) $(LIBINPUT_BUNDLE) $(XKBCOMMON_BUNDLE) \
        $(FREETYPE_BUNDLE) $(HARFBUZZ_BUNDLE) $(LIBCXX_BUNDLE)
    # What libinput needs in turn, which the linker finds but the core does not
    # link.
    DISPLAY_LINK_ONLY := $(LIBEVDEV_BUNDLE) $(MTDEV_BUNDLE)
    # The libraries by file: all the Links but libc++, which the link names with
    # -l and which a test replaces with its own.
    DISPLAY_LIBRARIES = $(foreach b,$(filter-out $(LIBCXX_BUNDLE),$(DISPLAY_LINKS)),\
        $(BUNDLES)/$(b)/$(call list_file,$(firstword $($(b)_FILES))))
    DISPLAY_LINK_LIBS ?= -nostdlib++ -lc++
    DISPLAY_SOURCES   := $(wildcard $(DISPLAY_CORE_SRC_DIR)/*.cc) \
        $(call src_wildcard,$(DISPLAY_CORE_SRC_DIR)/*/*.cc)
    DISPLAY_SHARED    := $(wildcard $(SHARED_SRC_DIR)/*.cc)
    # The generated codecs of the interfaces it speaks, for those that have a schema.
    DISPLAY_CODECS    := $(filter worker devices processes,$(PROTOCOLS))
    DISPLAY_OBJECTS   := $(patsubst $(DISPLAY_CORE_SRC_DIR)/%.cc,$(DISPLAY_WORK)/%.key,$(DISPLAY_SOURCES)) \
        $(patsubst $(SHARED_SRC_DIR)/%.cc,$(DISPLAY_WORK)/shared/%.key,$(DISPLAY_SHARED)) \
        $(DISPLAY_WORK)/scene/menus.key $(DISPLAY_WORK)/scene/kept_messages.key \
        $(DISPLAY_WORK)/scene/item_list.key \
        $(addprefix $(DISPLAY_WORK)/protocol/,$(addsuffix .key,$(DISPLAY_CODECS)))
    # The prefixes' include folders of the libraries whose headers it reads.
    DISPLAY_LIBRARY_INCLUDES = $(UDEV_PREFIX)/include $(LIBINPUT_PREFIX)/include \
        $(XKBCOMMON_PREFIX)/include $(FREETYPE_PREFIX)/include/freetype2 \
        $(HARFBUZZ_PREFIX)/include/harfbuzz
    DISPLAY_CXXFLAGS = -I$(DISPLAY_CORE_SRC_DIR) -I$(DISPLAY_SRC_DIR) \
        -I$(SERVICE_KIT_SRC_DIR) -I$(KDL_SRC_DIR) -I$(OBJ)/include \
        -I$(PROTOGEN_OUT) -I$(CONFIG_SRC_DIR) \
        $(addprefix -isystem ,$(DISPLAY_LIBRARY_INCLUDES))
    DISPLAY_FLAGS_FILE := $(OBJ)/display-flags
    DISPLAY_DIGESTS   = $(DIGESTS)/toolchain $(call link_digests,$(DISPLAY_LINKS))

    $(DISPLAY_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(DISPLAY_CXXFLAGS))
	$(INSTALL_NEW)

    # The audit's lint of the core's edges: the composition and the device
    # libraries, which read the libraries' headers and which the gate cannot
    # compile natively. Clang-tidy with the flags every object gets and the
    # target's config, and Cppcheck with the include folders.
    DISPLAY_EDGE_SOURCES = $(DISPLAY_CORE_SRC_DIR)/main.cc $(DISPLAY_CORE_SRC_DIR)/display.cc \
        $(wildcard $(DISPLAY_CORE_SRC_DIR)/devices/*.cc)
    DISPLAY_TIDY = $(call edge_tidy,$(DISPLAY_EDGE_SOURCES)) \
        --config=$(CURDIR)/$(SETTINGS)/target-cxx.cfg $(CXX_LANGUAGE) \
        $(CXX_WARNINGS) -O2 $(DISPLAY_CXXFLAGS)
    # Cppcheck's check for functions nothing calls reads the whole program, which
    # the edges alone are not: the gate runs it over the whole tree.
    DISPLAY_CPPCHECK = cppcheck --std=c++20 --language=c++ --quiet \
        --enable=warning,portability --inline-suppr \
        --error-exitcode=1 -I$(DISPLAY_CORE_SRC_DIR) -I$(DISPLAY_SRC_DIR) \
        -I$(SERVICE_KIT_SRC_DIR) -I$(KDL_SRC_DIR) -I$(OBJ)/include \
        $(addprefix -I,$(DISPLAY_LIBRARY_INCLUDES)) $(DISPLAY_EDGE_SOURCES)

    .PHONY: _lint-display
    _lint-display:
	$(DISPLAY_TIDY)
	$(DISPLAY_CPPCHECK)

    DISPLAY_OBJECT_DEPS = $(DISPLAY_FLAGS_FILE) $(DIGESTS)/toolchain

    # The libraries' digests come before an object without making it again: the
    # headers it reads must be in place, and any that change are found in the
    # dependency files.
    DISPLAY_ORDER := $(PATHS_H) $(IDENTITIES_H) $(PROTOGEN_HEADERS) \
        $(call link_digests,$(DISPLAY_LINKS))
    $(DISPLAY_WORK)/%.key: $(DISPLAY_CORE_SRC_DIR)/%.cc $(DISPLAY_OBJECT_DEPS) | $(DISPLAY_ORDER)
	$(unit_compile) $(CXX_TARGET) $(DISPLAY_CXXFLAGS) -c -o $(@:.key=.o) $<

    # The drawing, render and text layers are built once, into an archive that
    # each program links (scene-workers R26, R36), with the flags they need alone:
    # the bundle's folder, the KDL parser's header and the FreeType and
    # HarfBuzz headers. Its objects follow the toolchain's digest and the
    # libraries' (whose headers they read), and a flags file installed only
    # when the flags change. The archive is written again only when an object
    # changed.
    GRAPHICS_WORK    := $(OBJ)/display-graphics
    GRAPHICS_LIB     := $(GRAPHICS_WORK)/libdisplay-graphics.a
    GRAPHICS_SOURCES := $(wildcard $(addprefix $(DISPLAY_SRC_DIR)/,\
        $(addsuffix /*.cc,drawing render text)))
    GRAPHICS_OBJECTS := $(patsubst $(DISPLAY_SRC_DIR)/%.cc,$(GRAPHICS_WORK)/%.key,\
        $(GRAPHICS_SOURCES))
    GRAPHICS_CXXFLAGS = -I$(DISPLAY_SRC_DIR) -I$(SERVICE_KIT_SRC_DIR) -I$(KDL_SRC_DIR) \
        $(addprefix -isystem ,$(FREETYPE_PREFIX)/include/freetype2 \
        $(HARFBUZZ_PREFIX)/include/harfbuzz $(LIBUNIBREAK_PREFIX)/include \
        $(SHEENBIDI_PREFIX)/include)
    GRAPHICS_FLAGS_FILE := $(OBJ)/display-graphics-flags
    GRAPHICS_ORDER  := $(call link_digests,$(FREETYPE_BUNDLE) $(HARFBUZZ_BUNDLE) \
        $(LIBUNIBREAK_BUNDLE) $(SHEENBIDI_BUNDLE) $(LIBCXX_BUNDLE))

    $(GRAPHICS_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(GRAPHICS_CXXFLAGS))
	$(INSTALL_NEW)

    $(GRAPHICS_WORK)/%.key: $(DISPLAY_SRC_DIR)/%.cc $(GRAPHICS_FLAGS_FILE) $(DIGESTS)/toolchain | $(GRAPHICS_ORDER)
	$(unit_compile) $(CXX_TARGET) $(GRAPHICS_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(GRAPHICS_WORK)/*/*.d)

    GRAPHICS_KEY := $(GRAPHICS_WORK)/libdisplay-graphics.key

    $(GRAPHICS_KEY): $(GRAPHICS_OBJECTS) $(call missing,$(GRAPHICS_LIB))
	$(call program_link,$@,$(GRAPHICS_LIB),--archive) $(CROSS_COMPILE)ar rcsD $(GRAPHICS_OBJECTS)

    .PHONY: _display-graphics
    _display-graphics: $(GRAPHICS_KEY)

    $(DISPLAY_WORK)/shared/%.key: $(SHARED_SRC_DIR)/%.cc $(DISPLAY_OBJECT_DEPS) | $(DISPLAY_ORDER)
	$(unit_compile) $(CXX_TARGET) $(DISPLAY_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(DISPLAY_WORK)/scene/menus.key: $(DISPLAY_SRC_DIR)/scene/menus.cc $(DISPLAY_OBJECT_DEPS) | $(DISPLAY_ORDER)
	$(unit_compile) $(CXX_TARGET) $(DISPLAY_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(DISPLAY_WORK)/scene/kept_messages.key: $(DISPLAY_SRC_DIR)/scene/kept_messages.cc $(DISPLAY_OBJECT_DEPS) | $(DISPLAY_ORDER)
	$(unit_compile) $(CXX_TARGET) $(DISPLAY_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(DISPLAY_WORK)/scene/item_list.key: $(DISPLAY_SRC_DIR)/scene/item_list.cc $(DISPLAY_OBJECT_DEPS) | $(DISPLAY_ORDER)
	$(unit_compile) $(CXX_TARGET) $(DISPLAY_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(DISPLAY_WORK)/protocol/%.key: $(PROTOGEN_DIR)/%.cc $(DISPLAY_OBJECT_DEPS) | $(DISPLAY_ORDER)
	$(unit_compile) $(CXX_TARGET) $(DISPLAY_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(DISPLAY_WORK)/*.d $(DISPLAY_WORK)/*/*.d)

    $(DISPLAY_FILE): $(call stamped,display-core)
	$(NO_COMMAND)

    DISPLAY_KEY := $(call stamped,display-core).key
    DISPLAY_PROGRAM := $(DISPLAY_WORK)/display-core

    $(call stamped,display-core).key: $(DISPLAY_OBJECTS) $(GRAPHICS_KEY) $(KDL_KEY) $(CONFIG_KEY) \
        $(KIT_KEY) $(DISPLAY_DIGESTS) $(call missing,$(DISPLAY_PROGRAM))
	$(call program_link,$@,$(DISPLAY_PROGRAM),$(call digest_text,$(DISPLAY_DIGESTS))) \
		$(CXX_TARGET_DRIVER) $(call library_ldflags,$(DISPLAY_LINKS),$(DISPLAY_LINK_ONLY)) \
		$(DISPLAY_OBJECTS) $(GRAPHICS_LIB) $(KDL_LIB) $(CONFIG_LIB) $(KIT_LIB) \
		$(DISPLAY_LIBRARIES) \
		$(DISPLAY_LINK_LIBS)

    $(call stamped,display-core): $(DISPLAY_KEY) $(call missing,$(DISPLAY_FILE))
	mkdir -p $(dir $(DISPLAY_FILE)) $(dir $@)
	cp -L $(DISPLAY_PROGRAM) $(DISPLAY_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(DISPLAY_FILE).new
	$(call INSTALL_TO,$(DISPLAY_FILE)) && touch $@

    .PHONY: _display-core
    _display-core: $(DISPLAY_FILE)

    # ── The scene worker (scene-workers R21 to R33) ────────────────────────────
    # Built from its own sources, the shared facts and
    # the generated codecs of its two interfaces, and linked with the graphics
    # archive, the KDL parser's, the sandbox's for musl, FreeType and
    # HarfBuzz, and libc++. Its objects follow the toolchain's and libc++'s
    # digests and a flags file installed only when the flags change.
    WORKER_SRC_DIR    := $(DISPLAY_SRC_DIR)/display-worker
    WORKER_WORK       := $(OBJ)/display-worker
    WORKER_FILE       := $(BUNDLES)/$(DISPLAY_BUNDLE)/$(DISPLAY_WORKER_COMMAND)
    WORKER_LINKS      := $(FREETYPE_BUNDLE) $(HARFBUZZ_BUNDLE) $(LIBUNIBREAK_BUNDLE) \
        $(SHEENBIDI_BUNDLE) $(LIBCXX_BUNDLE)
    WORKER_LIBRARIES   = $(foreach b,$(filter-out $(LIBCXX_BUNDLE),$(WORKER_LINKS)),\
        $(BUNDLES)/$(b)/$(call list_file,$(firstword $($(b)_FILES))))
    WORKER_LINK_LIBS ?= -nostdlib++ -lc++
    WORKER_SOURCES    := $(WORKER_SRC_DIR)/main.cc $(wildcard $(WORKER_SRC_DIR)/core/*.cc \
        $(WORKER_SRC_DIR)/sys/*.cc)
    WORKER_CODECS     := $(filter worker app,$(PROTOCOLS))
    WORKER_OBJECTS    := $(patsubst $(WORKER_SRC_DIR)/%.cc,$(WORKER_WORK)/%.key,$(WORKER_SOURCES)) \
        $(patsubst $(SHARED_SRC_DIR)/%.cc,$(WORKER_WORK)/shared/%.key,$(wildcard $(SHARED_SRC_DIR)/*.cc)) \
        $(patsubst $(SCENE_SRC_DIR)/%.cc,$(WORKER_WORK)/scene/%.key,$(wildcard $(SCENE_SRC_DIR)/*.cc)) \
        $(addprefix $(WORKER_WORK)/protocol/,$(addsuffix .key,$(WORKER_CODECS)))
    WORKER_CXXFLAGS   := -I$(WORKER_SRC_DIR) -I$(DISPLAY_SRC_DIR) \
        -I$(SERVICE_KIT_SRC_DIR) -I$(KDL_SRC_DIR) \
        -I$(SANDBOX_SRC_DIR) -I$(OBJ)/include -I$(PROTOGEN_OUT) \
        -isystem $(LIBUNIBREAK_PREFIX)/include -isystem $(SHEENBIDI_PREFIX)/include
    WORKER_FLAGS_FILE := $(OBJ)/display-worker-flags

    $(WORKER_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(WORKER_CXXFLAGS))
	$(INSTALL_NEW)

    WORKER_OBJECT_DEPS := $(WORKER_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST) \
        $(call link_digests,$(LIBUNIBREAK_BUNDLE) $(SHEENBIDI_BUNDLE))

    $(WORKER_WORK)/%.key: $(WORKER_SRC_DIR)/%.cc $(WORKER_OBJECT_DEPS) | $(PATHS_H) $(IDENTITIES_H) $(PROTOGEN_HEADERS)
	$(unit_compile) $(CXX_TARGET) $(WORKER_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(WORKER_WORK)/shared/%.key: $(SHARED_SRC_DIR)/%.cc $(WORKER_OBJECT_DEPS) | $(PATHS_H) $(IDENTITIES_H) $(PROTOGEN_HEADERS)
	$(unit_compile) $(CXX_TARGET) $(WORKER_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(WORKER_WORK)/scene/%.key: $(SCENE_SRC_DIR)/%.cc $(WORKER_OBJECT_DEPS) | $(PATHS_H) $(IDENTITIES_H) $(PROTOGEN_HEADERS)
	$(unit_compile) $(CXX_TARGET) $(WORKER_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(WORKER_WORK)/protocol/%.key: $(PROTOGEN_DIR)/%.cc $(WORKER_OBJECT_DEPS) | $(PATHS_H) $(IDENTITIES_H) $(PROTOGEN_HEADERS)
	$(unit_compile) $(CXX_TARGET) $(WORKER_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(WORKER_WORK)/*.d $(WORKER_WORK)/*/*.d)

    $(WORKER_FILE): $(call stamped,display-worker)
	$(NO_COMMAND)

    WORKER_KEY := $(call stamped,display-worker).key
    WORKER_PROGRAM := $(WORKER_WORK)/display-worker

    $(call stamped,display-worker).key: $(WORKER_OBJECTS) $(GRAPHICS_KEY) $(KDL_KEY) $(SANDBOX_MUSL_KEY) \
        $(call link_digests,$(WORKER_LINKS)) $(call missing,$(WORKER_PROGRAM))
	$(call program_link,$@,$(WORKER_PROGRAM),$(call digest_text,$(call link_digests,$(WORKER_LINKS)))) \
		$(CXX_TARGET_DRIVER) $(call library_ldflags,$(WORKER_LINKS)) \
		$(WORKER_OBJECTS) $(GRAPHICS_LIB) $(KDL_LIB) \
		$(SANDBOX_MUSL_LIB) $(WORKER_LIBRARIES) $(WORKER_LINK_LIBS)

    $(call stamped,display-worker): $(WORKER_KEY) $(call missing,$(WORKER_FILE))
	mkdir -p $(dir $(WORKER_FILE)) $(dir $@)
	cp -L $(WORKER_PROGRAM) $(WORKER_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(WORKER_FILE).new
	$(call INSTALL_TO,$(WORKER_FILE)) && touch $@

    .PHONY: _display-worker
    _display-worker: $(WORKER_FILE)

    # ── The test client (scene-workers R49, R50) ────────────────────────────────
    # Built from its own sources, the shared facts and
    # the generated codec of the app interface, and linked with libc++ alone.
    # Its objects follow the toolchain's and libc++'s digests and a flags file
    # installed only when the flags change.
    CLIENT_SRC_DIR    := $(DISPLAY_SRC_DIR)/test-client
    CLIENT_WORK       := $(OBJ)/test-client
    CLIENT_FILE       := $(BUNDLES)/$(DISPLAY_BUNDLE)/$(TEST_CLIENT_COMMAND)
    CLIENT_LINKS      := $(LIBCXX_BUNDLE)
    CLIENT_LINK_LIBS ?= -nostdlib++ -lc++
    CLIENT_SOURCES    := $(CLIENT_SRC_DIR)/main.cc $(wildcard $(CLIENT_SRC_DIR)/core/*.cc \
        $(CLIENT_SRC_DIR)/sys/*.cc)
    CLIENT_CODECS     := $(filter app,$(PROTOCOLS))
    CLIENT_OBJECTS    := $(patsubst $(CLIENT_SRC_DIR)/%.cc,$(CLIENT_WORK)/%.key,$(CLIENT_SOURCES)) \
        $(patsubst $(SHARED_SRC_DIR)/%.cc,$(CLIENT_WORK)/shared/%.key,$(wildcard $(SHARED_SRC_DIR)/*.cc)) \
        $(addprefix $(CLIENT_WORK)/protocol/,$(addsuffix .key,$(CLIENT_CODECS)))
    CLIENT_CXXFLAGS   := -I$(CLIENT_SRC_DIR) -I$(DISPLAY_SRC_DIR) \
        -I$(SERVICE_KIT_SRC_DIR) \
        -I$(OBJ)/include -I$(PROTOGEN_OUT)
    CLIENT_FLAGS_FILE := $(OBJ)/test-client-flags

    $(CLIENT_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(CLIENT_CXXFLAGS))
	$(INSTALL_NEW)

    CLIENT_OBJECT_DEPS := $(CLIENT_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(CLIENT_WORK)/%.key: $(CLIENT_SRC_DIR)/%.cc $(CLIENT_OBJECT_DEPS) | $(PATHS_H) $(IDENTITIES_H) $(PROTOGEN_HEADERS)
	$(unit_compile) $(CXX_TARGET) $(CLIENT_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(CLIENT_WORK)/shared/%.key: $(SHARED_SRC_DIR)/%.cc $(CLIENT_OBJECT_DEPS) | $(PATHS_H) $(IDENTITIES_H) $(PROTOGEN_HEADERS)
	$(unit_compile) $(CXX_TARGET) $(CLIENT_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(CLIENT_WORK)/protocol/%.key: $(PROTOGEN_DIR)/%.cc $(CLIENT_OBJECT_DEPS) | $(PATHS_H) $(IDENTITIES_H) $(PROTOGEN_HEADERS)
	$(unit_compile) $(CXX_TARGET) $(CLIENT_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(CLIENT_WORK)/*.d $(CLIENT_WORK)/*/*.d)

    $(CLIENT_FILE): $(call stamped,test-client)
	$(NO_COMMAND)

    CLIENT_KEY := $(call stamped,test-client).key
    CLIENT_PROGRAM := $(CLIENT_WORK)/test-client

    $(call stamped,test-client).key: $(CLIENT_OBJECTS) $(call link_digests,$(CLIENT_LINKS)) \
        $(call missing,$(CLIENT_PROGRAM))
	$(call program_link,$@,$(CLIENT_PROGRAM),$(call digest_text,$(call link_digests,$(CLIENT_LINKS)))) \
		$(CXX_TARGET_DRIVER) $(call library_ldflags,$(CLIENT_LINKS)) \
		$(CLIENT_OBJECTS) $(CLIENT_LINK_LIBS)

    $(call stamped,test-client): $(CLIENT_KEY) $(call missing,$(CLIENT_FILE))
	mkdir -p $(dir $(CLIENT_FILE)) $(dir $@)
	cp -L $(CLIENT_PROGRAM) $(CLIENT_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(CLIENT_FILE).new
	$(call INSTALL_TO,$(CLIENT_FILE)) && touch $@

    .PHONY: _test-client
    _test-client: $(CLIENT_FILE)

    # ── The toolkit (toolkit-demo R3, R61, R62) ───────────────────────────────
    # A shared library of our own, built as libudev is: each C++ source with the
    # target's flags, position independent and with hidden symbols, linked with
    # a version script that exports solibre::toolkit::* and nothing in its
    # detail. It holds the toolkit's own layers, the scene's rules, and the
    # shared transport, sealed memory and runtime layout and the app
    # interface's codec, which the display's programs compile as well, for
    # itself. Its objects follow the toolchain's and libc++'s digests, which
    # -MMD leaves out, and a flags file installed only when the flags change. Its
    # digest, which a program that links it waits for, is the library's own and
    # its public headers', and changes only when they do.
    TOOLKIT_WORK      := $(OBJ)/toolkit
    TOOLKIT_ABI_MAJOR := 0
    TOOLKIT_LIB       := libsolibre-toolkit.so.$(TOOLKIT_ABI_MAJOR)
    # It links the text libraries the worker's text layer reads (file-tracking
    # R44), as the worker does, for the layout the app places the caret by.
    TOOLKIT_LINKS     := $(FREETYPE_BUNDLE) $(HARFBUZZ_BUNDLE) \
        $(LIBUNIBREAK_BUNDLE) $(SHEENBIDI_BUNDLE) $(LIBCXX_BUNDLE) $(UNDO_BUNDLE)
    # A program that links the toolkit finds these in their build folders to
    # check what the toolkit needs in turn (rpath-link only).
    TOOLKIT_TEXT_BUNDLES := $(FREETYPE_BUNDLE) $(HARFBUZZ_BUNDLE) \
        $(LIBUNIBREAK_BUNDLE) $(SHEENBIDI_BUNDLE)
    TOOLKIT_LIBRARIES  = $(foreach b,$(filter-out $(LIBCXX_BUNDLE) $(UNDO_BUNDLE),$(TOOLKIT_LINKS)),\
        $(BUNDLES)/$(b)/$(call list_file,$(firstword $($(b)_FILES))))
    TOOLKIT_FILE      := $(BUNDLES)/$(TOOLKIT_BUNDLE)/$(TOOLKIT_LIB)
    TOOLKIT_FILES     := $(TOOLKIT_LIB):0755 manifest.kdl:0644
    $(TOOLKIT_BUNDLE)_ABI_MAJOR := $(TOOLKIT_ABI_MAJOR)
    $(TOOLKIT_BUNDLE)_DIGEST    := $(DIGESTS)/toolkit
    $(TOOLKIT_BUNDLE)_FILES     := $(TOOLKIT_FILES)

    TOOLKIT_SHARED   := runtime_layout sealed transport
    TOOLKIT_SOURCES  := $(wildcard $(TOOLKIT_SRC_DIR)/core/*.cc \
        $(TOOLKIT_SRC_DIR)/api/*.cc $(TOOLKIT_SRC_DIR)/sys/*.cc)
    # The worker's text layer and theme, and the parser of the theme's KDL,
    # compiled again position independent for this library: the display's
    # archive is not, and the library must not export them.
    TOOLKIT_TEXT_OBJECTS := \
        $(patsubst $(DISPLAY_SRC_DIR)/%.cc,$(TOOLKIT_WORK)/display/%.key,\
        $(wildcard $(addprefix $(DISPLAY_SRC_DIR)/,drawing/*.cc text/*.cc))) \
        $(patsubst $(KDL_SRC_DIR)/%.cc,$(TOOLKIT_WORK)/kdl/%.key,$(KDL_SOURCES))
    TOOLKIT_OBJECTS  := $(patsubst $(TOOLKIT_SRC_DIR)/%.cc,$(TOOLKIT_WORK)/%.key,$(TOOLKIT_SOURCES)) \
        $(addprefix $(TOOLKIT_WORK)/shared/,$(addsuffix .key,$(TOOLKIT_SHARED))) \
        $(patsubst $(SCENE_SRC_DIR)/%.cc,$(TOOLKIT_WORK)/scene/%.key,$(wildcard $(SCENE_SRC_DIR)/*.cc)) \
        $(addprefix $(TOOLKIT_WORK)/protocol/,$(addsuffix .key,$(filter app,$(PROTOCOLS)))) \
        $(TOOLKIT_TEXT_OBJECTS)
    TOOLKIT_CXXFLAGS := -fPIC -fvisibility=hidden -I$(TOOLKIT_SRC_DIR) \
        -I$(TOOLKIT_SRC_DIR)/include $(MEMORY_INCLUDES) $(UNDO_INCLUDES) \
        -I$(DISPLAY_SRC_DIR) -I$(SERVICE_KIT_SRC_DIR) -I$(OBJ)/include \
        -I$(PROTOGEN_OUT)
    TOOLKIT_FLAGS_FILE := $(OBJ)/toolkit-flags
    TOOLKIT_LINK_LIBS ?= -nostdlib++ -lc++

    $(TOOLKIT_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(TOOLKIT_CXXFLAGS))
	$(INSTALL_NEW)

    TOOLKIT_OBJECT_DEPS := $(TOOLKIT_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(TOOLKIT_WORK)/%.key: $(TOOLKIT_SRC_DIR)/%.cc $(TOOLKIT_OBJECT_DEPS) | $(PATHS_H) $(PROTOGEN_HEADERS)
	$(unit_compile) $(CXX_TARGET) $(TOOLKIT_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(TOOLKIT_WORK)/shared/%.key: $(SHARED_SRC_DIR)/%.cc $(TOOLKIT_OBJECT_DEPS) | $(PATHS_H) $(PROTOGEN_HEADERS)
	$(unit_compile) $(CXX_TARGET) $(TOOLKIT_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(TOOLKIT_WORK)/scene/%.key: $(SCENE_SRC_DIR)/%.cc $(TOOLKIT_OBJECT_DEPS) | $(PATHS_H) $(PROTOGEN_HEADERS)
	$(unit_compile) $(CXX_TARGET) $(TOOLKIT_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(TOOLKIT_WORK)/protocol/%.key: $(PROTOGEN_DIR)/%.cc $(TOOLKIT_OBJECT_DEPS) | $(PATHS_H) $(PROTOGEN_HEADERS)
	$(unit_compile) $(CXX_TARGET) $(TOOLKIT_CXXFLAGS) -c -o $(@:.key=.o) $<

    # The text layer reads the text libraries' headers and the KDL parser's,
    # so its objects wait for those libraries as the display's graphics do.
    TOOLKIT_TEXT_CXXFLAGS = $(TOOLKIT_CXXFLAGS) -I$(KDL_SRC_DIR) \
        $(addprefix -isystem ,$(FREETYPE_PREFIX)/include/freetype2 \
        $(HARFBUZZ_PREFIX)/include/harfbuzz $(LIBUNIBREAK_PREFIX)/include \
        $(SHEENBIDI_PREFIX)/include)
    TOOLKIT_TEXT_FLAGS_FILE := $(OBJ)/toolkit-text-flags

    $(TOOLKIT_TEXT_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(TOOLKIT_TEXT_CXXFLAGS))
	$(INSTALL_NEW)

    $(TOOLKIT_WORK)/display/%.key: $(DISPLAY_SRC_DIR)/%.cc $(TOOLKIT_TEXT_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST) | $(GRAPHICS_ORDER) $(PATHS_H) $(PROTOGEN_HEADERS)
	$(unit_compile) $(CXX_TARGET) $(TOOLKIT_TEXT_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(TOOLKIT_WORK)/kdl/%.key: $(KDL_SRC_DIR)/%.cc $(TOOLKIT_TEXT_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)
	$(unit_compile) $(CXX_TARGET) $(TOOLKIT_TEXT_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(TOOLKIT_WORK)/*.d $(TOOLKIT_WORK)/*/*.d)

    $(DIGESTS)/toolkit: $(call stamped,toolkit)
	$(NO_COMMAND)

    $(TOOLKIT_FILE): $(call stamped,toolkit)
	$(NO_COMMAND)

    TOOLKIT_KEY := $(call stamped,toolkit).key
    TOOLKIT_PROGRAM := $(TOOLKIT_WORK)/libsolibre-toolkit

    $(call stamped,toolkit).key: $(TOOLKIT_OBJECTS) $(TOOLKIT_SRC_DIR)/toolkit.map \
        $(DIGESTS)/toolchain $(LIBCXX_DIGEST) $(DIGESTS)/undo \
        $(GRAPHICS_ORDER) $(call missing,$(TOOLKIT_PROGRAM))
	$(call program_link,$@,$(TOOLKIT_PROGRAM),$(call digest_text,\
		$(TOOLKIT_SRC_DIR)/toolkit.map $(DIGESTS)/toolchain $(LIBCXX_DIGEST) \
		$(DIGESTS)/undo)) \
		$(CXX_TARGET_DRIVER) -shared -Wl,-soname,$(TOOLKIT_LIB) \
		-Wl,--version-script=$(TOOLKIT_SRC_DIR)/toolkit.map $(TARGET_LDFLAGS) \
		$(call runpath_flags,$(TOOLKIT_LINKS)) $(TOOLKIT_OBJECTS) $(UNDO_FILE) \
		$(TOOLKIT_LIBRARIES) \
		$(TOOLKIT_LINK_LIBS)

    $(call stamped,toolkit): $(TOOLKIT_KEY) $(call missing,$(TOOLKIT_FILE)) \
        $(call missing,$(DIGESTS)/toolkit)
	mkdir -p $(BUNDLES)/$(TOOLKIT_BUNDLE) $(DIGESTS) $(dir $@)
	cp -L $(TOOLKIT_PROGRAM) $(TOOLKIT_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(TOOLKIT_FILE).new
	$(call INSTALL_TO,$(TOOLKIT_FILE))
	{ sha256sum <$(TOOLKIT_FILE); $(call tree_digest,$(TOOLKIT_SRC_DIR),include); } \
		| sha256sum | cut -d' ' -f1 >$(DIGESTS)/toolkit.new
	$(call INSTALL_TO,$(DIGESTS)/toolkit) && touch $@

    # ── The memory library (app-framework R31) ────────────────────────────────
    # Header-only: its bundle holds its manifest alone, copied by the kind
    # map's rule, and its folder in the image is ABI 0 as the other libraries'.
    MEMORY_ABI_MAJOR := 0
    MEMORY_FILES     := manifest.kdl:0644
    $(MEMORY_BUNDLE)_ABI_MAJOR := $(MEMORY_ABI_MAJOR)

    .PHONY: _memory
    _memory: $(BUNDLES)/$(MEMORY_BUNDLE)/manifest.kdl

    # ── The undo library (app-framework R1) ───────────────────────────────────
    # A shared library of our own, ABI 0 as the toolkit's, public: it links the
    # C++ runtime alone (R3). Built with hidden symbols, which its version
    # script exports by name.
    UNDO_ABI_MAJOR := 0
    UNDO_LINKS     := $(LIBCXX_BUNDLE)
    UNDO_WORK      := $(OBJ)/undo
    UNDO_LIB       := libsolibre-undo.so.$(UNDO_ABI_MAJOR)
    UNDO_FILE      := $(BUNDLES)/$(UNDO_BUNDLE)/$(UNDO_LIB)
    UNDO_FILES     := $(UNDO_LIB):0755 manifest.kdl:0644
    $(UNDO_BUNDLE)_ABI_MAJOR := $(UNDO_ABI_MAJOR)
    $(UNDO_BUNDLE)_DIGEST    := $(DIGESTS)/undo

    UNDO_SOURCES  := $(wildcard $(UNDO_SRC_DIR)/core/*.cc $(UNDO_SRC_DIR)/api/*.cc)
    UNDO_OBJECTS  := $(patsubst $(UNDO_SRC_DIR)/%.cc,$(UNDO_WORK)/%.key,$(UNDO_SOURCES))
    UNDO_CXXFLAGS := -fPIC -fvisibility=hidden -I$(UNDO_SRC_DIR) \
        $(UNDO_INCLUDES) $(MEMORY_INCLUDES)
    UNDO_FLAGS_FILE := $(OBJ)/undo-flags
    UNDO_LINK_LIBS ?= -nostdlib++ -lc++

    $(UNDO_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(UNDO_CXXFLAGS))
	$(INSTALL_NEW)

    UNDO_OBJECT_DEPS := $(UNDO_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(UNDO_WORK)/%.key: $(UNDO_SRC_DIR)/%.cc $(UNDO_OBJECT_DEPS)
	$(unit_compile) $(CXX_TARGET) $(UNDO_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(UNDO_WORK)/*/*.d)

    $(DIGESTS)/undo: $(call stamped,undo)
	$(NO_COMMAND)

    $(UNDO_FILE): $(call stamped,undo)
	$(NO_COMMAND)

    UNDO_KEY := $(call stamped,undo).key
    UNDO_PROGRAM := $(UNDO_WORK)/libsolibre-undo

    $(call stamped,undo).key: $(UNDO_OBJECTS) $(UNDO_SRC_DIR)/undo.map \
        $(DIGESTS)/toolchain $(LIBCXX_DIGEST) $(call missing,$(UNDO_PROGRAM))
	$(call program_link,$@,$(UNDO_PROGRAM),$(call digest_text,\
		$(UNDO_SRC_DIR)/undo.map $(DIGESTS)/toolchain $(LIBCXX_DIGEST))) \
		$(CXX_TARGET_DRIVER) -shared -Wl,-soname,$(UNDO_LIB) \
		-Wl,--version-script=$(UNDO_SRC_DIR)/undo.map $(TARGET_LDFLAGS) \
		$(call runpath_flags,$(UNDO_LINKS)) $(UNDO_OBJECTS) $(UNDO_LINK_LIBS)

    $(call stamped,undo): $(UNDO_KEY) $(call missing,$(UNDO_FILE)) \
        $(call missing,$(DIGESTS)/undo)
	mkdir -p $(BUNDLES)/$(UNDO_BUNDLE) $(DIGESTS) $(dir $@)
	cp -L $(UNDO_PROGRAM) $(UNDO_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(UNDO_FILE).new
	$(call INSTALL_TO,$(UNDO_FILE))
	{ sha256sum <$(UNDO_FILE); $(call tree_digest,$(UNDO_SRC_DIR),include); } \
		| sha256sum | cut -d' ' -f1 >$(DIGESTS)/undo.new
	$(call INSTALL_TO,$(DIGESTS)/undo) && touch $@

    .PHONY: _undo
    _undo: $(UNDO_FILE) $(BUNDLES)/$(UNDO_BUNDLE)/manifest.kdl

    # The same sources as one archive for the tests of every program that
    # compiles the toolkit's sources, which call the library: an entry of the
    # store keyed by the sources, headers and flags, as file-operations'
    # archive is. A test links it with the sanitizers' flags.
    UNDO_NATIVE_WORK   := $(OBJ)/undo-native
    UNDO_NATIVE_PREFIX := $(CURDIR)/$(UNDO_NATIVE_WORK)/prefix
    UNDO_NATIVE_LIB    := $(UNDO_NATIVE_PREFIX)/lib/libundo.a
    UNDO_NATIVE_LIBS    = $(UNDO_NATIVE_LIB) $(CXX_SANITIZE)
    UNDO_NATIVE_STAMP  := $(call stamped,undo-native)
    UNDO_NATIVE_INPUTS  = $(UNDO_SOURCES) \
        $(wildcard $(UNDO_SRC_DIR)/include/solibre/undo/*.h \
        $(UNDO_SRC_DIR)/core/*.h $(MEMORY_SRC_DIR)/include/solibre/memory/*.h)

    define UNDO_NATIVE_SCRIPT
cxx=$$1; shift; mkdir -p "$$STORE_BUILD" "$$DESTDIR$$STORE_PREFIX/lib" && objs=; for f in "$$@"; do o="$$STORE_BUILD/$$(echo "$$f" | tr / _).o"; "$$cxx" --config=$(CURDIR)/$(SETTINGS)/native-cxx.cfg $(CXX_LANGUAGE) $(CXX_WARNINGS) $(CXX_TEST_DEBUG) $(CXX_SANITIZE) -I$(UNDO_SRC_DIR) $(UNDO_INCLUDES) $(MEMORY_INCLUDES) -c -o "$$o" "$$f" || exit 1; objs="$$objs $$o"; done; ar rcsD "$$DESTDIR$$STORE_PREFIX/lib/libundo.a" $$objs
    endef

    $(call stamped,undo-native): $(UNDO_NATIVE_INPUTS) $(NATIVE_CXX_DEPS) \
        $(call missing,$(UNDO_NATIVE_LIB))
	mkdir -p $(dir $@)
	$(STORE_BUILD) --name undo-native --prefix $(UNDO_NATIVE_PREFIX) --stamp $@ \
		$(foreach f,$(UNDO_NATIVE_INPUTS),--input $(f)) \
		--input $(SETTINGS)/native-cxx.cfg --after $(call stamped,libcxx-native) \
		--tool $(TEST_CXX) --tool ar -- sh -c '$(UNDO_NATIVE_SCRIPT)' sh \
		$(TEST_CXX) $(UNDO_SOURCES)

    .PHONY: _undo-native
    _undo-native: $(UNDO_NATIVE_STAMP)

    # ── The file libraries (file-libraries R13, R14, R22) ─────────────────────
    # Two shared libraries of our own, ABI 0 as the toolkit is. File-operations
    # links the C++ runtime alone; the file-chooser links the toolkit,
    # file-operations and the C++ runtime.
    FILE_OPERATIONS_ABI_MAJOR := 0
    FILE_CHOOSER_ABI_MAJOR    := 0
    FILE_OPERATIONS_LINKS     := $(LIBCXX_BUNDLE)
    FILE_CHOOSER_LINKS        := $(TOOLKIT_BUNDLE) $(FILE_OPERATIONS_BUNDLE) \
        $(LIBCXX_BUNDLE)
    FILE_OPERATIONS_WORK      := $(OBJ)/file-operations
    FILE_OPERATIONS_LIB       := libsolibre-file-operations.so.$(FILE_OPERATIONS_ABI_MAJOR)
    FILE_OPERATIONS_FILE      := $(BUNDLES)/$(FILE_OPERATIONS_BUNDLE)/$(FILE_OPERATIONS_LIB)
    FILE_OPERATIONS_FILES     := $(FILE_OPERATIONS_LIB):0755 manifest.kdl:0644
    FILE_CHOOSER_WORK         := $(OBJ)/file-chooser
    FILE_CHOOSER_LIB          := libsolibre-file-chooser.so.$(FILE_CHOOSER_ABI_MAJOR)
    FILE_CHOOSER_FILE         := $(BUNDLES)/$(FILE_CHOOSER_BUNDLE)/$(FILE_CHOOSER_LIB)
    FILE_CHOOSER_FILES        := $(FILE_CHOOSER_LIB):0755 manifest.kdl:0644
    $(FILE_OPERATIONS_BUNDLE)_ABI_MAJOR := $(FILE_OPERATIONS_ABI_MAJOR)
    $(FILE_OPERATIONS_BUNDLE)_DIGEST    := $(DIGESTS)/file-operations
    $(FILE_CHOOSER_BUNDLE)_ABI_MAJOR    := $(FILE_CHOOSER_ABI_MAJOR)
    $(FILE_CHOOSER_BUNDLE)_DIGEST       := $(DIGESTS)/file-chooser

    # The library's own units, and the KDL parser's, which its Trash records
    # read, all hidden by the version script but the names it exports. They read the
    # built-in user's name and the paths' header as the toolkit's units do.
    FILE_OPERATIONS_SOURCES := $(wildcard $(FILE_OPERATIONS_SRC_DIR)/core/*.cc \
        $(FILE_OPERATIONS_SRC_DIR)/sys/*.cc)
    FILE_OPERATIONS_OBJECTS := $(patsubst $(FILE_OPERATIONS_SRC_DIR)/%.cc,$(FILE_OPERATIONS_WORK)/%.key,\
        $(FILE_OPERATIONS_SOURCES)) \
        $(patsubst $(KDL_SRC_DIR)/%.cc,$(FILE_OPERATIONS_WORK)/kdl/%.key,$(KDL_SOURCES))
    FILE_OPERATIONS_CXXFLAGS := -fPIC -I$(FILE_OPERATIONS_SRC_DIR) \
        $(FILE_OPERATIONS_INCLUDES) -I$(KDL_SRC_DIR) -I$(SERVICE_KIT_SRC_DIR) \
        -I$(OBJ)/include -DSOLIBRE_BUILT_IN_USER='"$(BUILT_IN_USER)"'
    FILE_OPERATIONS_FLAGS_FILE := $(OBJ)/file-operations-flags
    FILE_OPERATIONS_LINK_LIBS ?= -nostdlib++ -lc++

    $(FILE_OPERATIONS_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(FILE_OPERATIONS_CXXFLAGS))
	$(INSTALL_NEW)

    FILE_OPERATIONS_OBJECT_DEPS := $(FILE_OPERATIONS_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(FILE_OPERATIONS_WORK)/kdl/%.key: $(KDL_SRC_DIR)/%.cc $(FILE_OPERATIONS_OBJECT_DEPS) | $(PATHS_H)
	$(unit_compile) $(CXX_TARGET) $(FILE_OPERATIONS_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(FILE_OPERATIONS_WORK)/%.key: $(FILE_OPERATIONS_SRC_DIR)/%.cc $(FILE_OPERATIONS_OBJECT_DEPS) | $(PATHS_H)
	$(unit_compile) $(CXX_TARGET) $(FILE_OPERATIONS_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(FILE_OPERATIONS_WORK)/*/*.d $(FILE_OPERATIONS_WORK)/kdl/*/*.d)

    $(DIGESTS)/file-operations: $(call stamped,file-operations)
	$(NO_COMMAND)

    $(FILE_OPERATIONS_FILE): $(call stamped,file-operations)
	$(NO_COMMAND)

    FILE_OPERATIONS_KEY := $(call stamped,file-operations).key
    FILE_OPERATIONS_PROGRAM := $(FILE_OPERATIONS_WORK)/libsolibre-file-operations

    $(call stamped,file-operations).key: $(FILE_OPERATIONS_OBJECTS) $(FILE_OPERATIONS_SRC_DIR)/file-operations.map \
        $(DIGESTS)/toolchain $(LIBCXX_DIGEST) $(call missing,$(FILE_OPERATIONS_PROGRAM))
	$(call program_link,$@,$(FILE_OPERATIONS_PROGRAM),$(call digest_text,\
		$(FILE_OPERATIONS_SRC_DIR)/file-operations.map $(DIGESTS)/toolchain $(LIBCXX_DIGEST))) \
		$(CXX_TARGET_DRIVER) -shared -Wl,-soname,$(FILE_OPERATIONS_LIB) \
		-Wl,--version-script=$(FILE_OPERATIONS_SRC_DIR)/file-operations.map $(TARGET_LDFLAGS) \
		$(call runpath_flags,$(FILE_OPERATIONS_LINKS)) $(FILE_OPERATIONS_OBJECTS) $(FILE_OPERATIONS_LINK_LIBS)

    $(call stamped,file-operations): $(FILE_OPERATIONS_KEY) $(call missing,$(FILE_OPERATIONS_FILE)) \
        $(call missing,$(DIGESTS)/file-operations)
	mkdir -p $(BUNDLES)/$(FILE_OPERATIONS_BUNDLE) $(DIGESTS) $(dir $@)
	cp -L $(FILE_OPERATIONS_PROGRAM) $(FILE_OPERATIONS_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(FILE_OPERATIONS_FILE).new
	$(call INSTALL_TO,$(FILE_OPERATIONS_FILE))
	{ sha256sum <$(FILE_OPERATIONS_FILE); $(call tree_digest,$(FILE_OPERATIONS_SRC_DIR),include); } \
		| sha256sum | cut -d' ' -f1 >$(DIGESTS)/file-operations.new
	$(call INSTALL_TO,$(DIGESTS)/file-operations) && touch $@

    .PHONY: _file-operations
    _file-operations: $(FILE_OPERATIONS_FILE) $(BUNDLES)/$(FILE_OPERATIONS_BUNDLE)/manifest.kdl

    # The same sources as one archive for the tests of the programs that use
    # the library, which run on the host under the sanitizers (file-libraries
    # R28): an entry of the store keyed by the sources, headers and flags, as
    # the sandbox's is. A test links it with the sanitizers' flags, so a
    # coverage build of the test's own units still links.
    FILE_OPERATIONS_NATIVE_WORK   := $(OBJ)/file-operations-native
    FILE_OPERATIONS_NATIVE_PREFIX := $(CURDIR)/$(FILE_OPERATIONS_NATIVE_WORK)/prefix
    FILE_OPERATIONS_NATIVE_LIB    := $(FILE_OPERATIONS_NATIVE_PREFIX)/lib/libfileoperations.a
    FILE_OPERATIONS_NATIVE_LIBS    = $(FILE_OPERATIONS_NATIVE_LIB) $(CXX_SANITIZE)
    FILE_OPERATIONS_NATIVE_STAMP  := $(call stamped,file-operations-native)
    FILE_OPERATIONS_NATIVE_INPUTS  = $(FILE_OPERATIONS_SOURCES) $(KDL_SOURCES) \
        $(wildcard $(FILE_OPERATIONS_SRC_DIR)/include/solibre/file-operations/*.h \
        $(FILE_OPERATIONS_SRC_DIR)/core/*.h $(FILE_OPERATIONS_SRC_DIR)/sys/*.h \
        $(KDL_SRC_DIR)/*.h $(KDL_SRC_DIR)/core/*.h $(SERVICE_KIT_SRC_DIR)/kit/*.h)

    define FILE_OPERATIONS_NATIVE_SCRIPT
cxx=$$1; shift; mkdir -p "$$STORE_BUILD" "$$DESTDIR$$STORE_PREFIX/lib" && objs=; for f in "$$@"; do o="$$STORE_BUILD/$$(echo "$$f" | tr / _).o"; "$$cxx" --config=$(CURDIR)/$(SETTINGS)/native-cxx.cfg $(CXX_LANGUAGE) $(CXX_WARNINGS) $(CXX_TEST_DEBUG) $(CXX_SANITIZE) -I$(FILE_OPERATIONS_SRC_DIR) $(FILE_OPERATIONS_INCLUDES) -I$(KDL_SRC_DIR) -I$(SERVICE_KIT_SRC_DIR) -I$(OBJ)/include -DSOLIBRE_BUILT_IN_USER=\"$(BUILT_IN_USER)\" -c -o "$$o" "$$f" || exit 1; objs="$$objs $$o"; done; ar rcsD "$$DESTDIR$$STORE_PREFIX/lib/libfileoperations.a" $$objs
    endef

    $(call stamped,file-operations-native): $(FILE_OPERATIONS_NATIVE_INPUTS) $(NATIVE_CXX_DEPS) \
        $(call missing,$(FILE_OPERATIONS_NATIVE_LIB)) | $(PATHS_H)
	mkdir -p $(dir $@)
	$(STORE_BUILD) --name file-operations-native --prefix $(FILE_OPERATIONS_NATIVE_PREFIX) --stamp $@ \
		$(foreach f,$(FILE_OPERATIONS_NATIVE_INPUTS) $(PATHS_H),--input $(f)) \
		--input $(SETTINGS)/native-cxx.cfg --after $(call stamped,libcxx-native) \
		--tool $(TEST_CXX) --tool ar -- sh -c '$(FILE_OPERATIONS_NATIVE_SCRIPT)' sh \
		$(TEST_CXX) $(FILE_OPERATIONS_SOURCES) $(KDL_SOURCES)

    .PHONY: _file-operations-native
    _file-operations-native: $(FILE_OPERATIONS_NATIVE_STAMP)

    # The file-chooser's own units, hidden by the version script but the names
    # it exports. It links the toolkit and file-operations, which its views and
    # its core name.
    FILE_CHOOSER_SOURCES := $(wildcard $(FILE_CHOOSER_SRC_DIR)/core/*.cc \
        $(FILE_CHOOSER_SRC_DIR)/views/*.cc)
    FILE_CHOOSER_OBJECTS := $(patsubst $(FILE_CHOOSER_SRC_DIR)/%.cc,$(FILE_CHOOSER_WORK)/%.key,\
        $(FILE_CHOOSER_SOURCES))
    FILE_CHOOSER_CXXFLAGS := -fPIC -I$(FILE_CHOOSER_SRC_DIR) \
        $(FILE_CHOOSER_INCLUDES) $(FILE_OPERATIONS_INCLUDES) \
        -I$(TOOLKIT_SRC_DIR)/include $(MEMORY_INCLUDES) -I$(OBJ)/include
    FILE_CHOOSER_FLAGS_FILE := $(OBJ)/file-chooser-flags
    FILE_CHOOSER_LINK_LIBS ?= -nostdlib++ -lc++

    $(FILE_CHOOSER_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(FILE_CHOOSER_CXXFLAGS))
	$(INSTALL_NEW)

    FILE_CHOOSER_OBJECT_DEPS := $(FILE_CHOOSER_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(FILE_CHOOSER_WORK)/%.key: $(FILE_CHOOSER_SRC_DIR)/%.cc $(FILE_CHOOSER_OBJECT_DEPS) | $(PATHS_H)
	$(unit_compile) $(CXX_TARGET) $(FILE_CHOOSER_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(FILE_CHOOSER_WORK)/*/*.d)

    $(DIGESTS)/file-chooser: $(call stamped,file-chooser)
	$(NO_COMMAND)

    $(FILE_CHOOSER_FILE): $(call stamped,file-chooser)
	$(NO_COMMAND)

    FILE_CHOOSER_KEY := $(call stamped,file-chooser).key
    FILE_CHOOSER_PROGRAM := $(FILE_CHOOSER_WORK)/libsolibre-file-chooser

    $(call stamped,file-chooser).key: $(FILE_CHOOSER_OBJECTS) $(FILE_CHOOSER_SRC_DIR)/file-chooser.map \
        $(DIGESTS)/toolchain $(LIBCXX_DIGEST) $(DIGESTS)/toolkit $(DIGESTS)/undo $(DIGESTS)/file-operations \
        $(call missing,$(FILE_CHOOSER_PROGRAM))
	$(call program_link,$@,$(FILE_CHOOSER_PROGRAM),$(call digest_text,\
		$(FILE_CHOOSER_SRC_DIR)/file-chooser.map $(DIGESTS)/toolchain $(LIBCXX_DIGEST) \
		$(DIGESTS)/toolkit $(DIGESTS)/file-operations)) \
		$(CXX_TARGET_DRIVER) -shared -Wl,-soname,$(FILE_CHOOSER_LIB) \
		-Wl,--version-script=$(FILE_CHOOSER_SRC_DIR)/file-chooser.map $(TARGET_LDFLAGS) \
		$(call runpath_flags,$(FILE_CHOOSER_LINKS)) \
		$(call rpath_link_flags,$(UNDO_BUNDLE)) $(FILE_CHOOSER_OBJECTS) \
		$(TOOLKIT_FILE) $(FILE_OPERATIONS_FILE) $(FILE_CHOOSER_LINK_LIBS)

    $(call stamped,file-chooser): $(FILE_CHOOSER_KEY) $(call missing,$(FILE_CHOOSER_FILE)) \
        $(call missing,$(DIGESTS)/file-chooser)
	mkdir -p $(BUNDLES)/$(FILE_CHOOSER_BUNDLE) $(DIGESTS) $(dir $@)
	cp -L $(FILE_CHOOSER_PROGRAM) $(FILE_CHOOSER_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(FILE_CHOOSER_FILE).new
	$(call INSTALL_TO,$(FILE_CHOOSER_FILE))
	{ sha256sum <$(FILE_CHOOSER_FILE); $(call tree_digest,$(FILE_CHOOSER_SRC_DIR),include); } \
		| sha256sum | cut -d' ' -f1 >$(DIGESTS)/file-chooser.new
	$(call INSTALL_TO,$(DIGESTS)/file-chooser) && touch $@

    .PHONY: _file-chooser
    _file-chooser: $(FILE_CHOOSER_FILE) $(BUNDLES)/$(FILE_CHOOSER_BUNDLE)/manifest.kdl

    # The same sources as one archive for the tests of the programs that use
    # the library, as file-operations' is (file-libraries R28): the sanitizers'
    # flags, no coverage. The library calls file-operations, so a test links
    # that archive after it.
    FILE_CHOOSER_NATIVE_WORK   := $(OBJ)/file-chooser-native
    FILE_CHOOSER_NATIVE_PREFIX := $(CURDIR)/$(FILE_CHOOSER_NATIVE_WORK)/prefix
    FILE_CHOOSER_NATIVE_LIB    := $(FILE_CHOOSER_NATIVE_PREFIX)/lib/libfilechooser.a
    FILE_CHOOSER_NATIVE_LIBS    = $(FILE_CHOOSER_NATIVE_LIB) $(FILE_OPERATIONS_NATIVE_LIBS)
    FILE_CHOOSER_NATIVE_STAMP  := $(call stamped,file-chooser-native)
    FILE_CHOOSER_NATIVE_DEPS    = $(FILE_CHOOSER_NATIVE_STAMP) $(FILE_OPERATIONS_NATIVE_STAMP)
    FILE_CHOOSER_NATIVE_INPUTS  = $(FILE_CHOOSER_SOURCES) \
        $(wildcard $(FILE_CHOOSER_SRC_DIR)/include/solibre/file-chooser/*.h \
        $(FILE_CHOOSER_SRC_DIR)/core/*.h $(FILE_CHOOSER_SRC_DIR)/views/*.h \
        $(FILE_OPERATIONS_SRC_DIR)/include/solibre/file-operations/*.h \
        $(TOOLKIT_SRC_DIR)/include/solibre/toolkit/*.h)

    define FILE_CHOOSER_NATIVE_SCRIPT
cxx=$$1; shift; mkdir -p "$$STORE_BUILD" "$$DESTDIR$$STORE_PREFIX/lib" && objs=; for f in "$$@"; do o="$$STORE_BUILD/$$(echo "$$f" | tr / _).o"; "$$cxx" --config=$(CURDIR)/$(SETTINGS)/native-cxx.cfg $(CXX_LANGUAGE) $(CXX_WARNINGS) $(CXX_TEST_DEBUG) $(CXX_SANITIZE) -I$(FILE_CHOOSER_SRC_DIR) $(FILE_CHOOSER_INCLUDES) $(FILE_OPERATIONS_INCLUDES) -I$(TOOLKIT_SRC_DIR)/include $(MEMORY_INCLUDES) -I$(OBJ)/include -c -o "$$o" "$$f" || exit 1; objs="$$objs $$o"; done; ar rcsD "$$DESTDIR$$STORE_PREFIX/lib/libfilechooser.a" $$objs
    endef

    $(call stamped,file-chooser-native): $(FILE_CHOOSER_NATIVE_INPUTS) $(NATIVE_CXX_DEPS) \
        $(call missing,$(FILE_CHOOSER_NATIVE_LIB)) | $(PATHS_H)
	mkdir -p $(dir $@)
	$(STORE_BUILD) --name file-chooser-native --prefix $(FILE_CHOOSER_NATIVE_PREFIX) --stamp $@ \
		$(foreach f,$(FILE_CHOOSER_NATIVE_INPUTS) $(PATHS_H),--input $(f)) \
		--input $(SETTINGS)/native-cxx.cfg --after $(call stamped,libcxx-native) \
		--tool $(TEST_CXX) --tool ar -- sh -c '$(FILE_CHOOSER_NATIVE_SCRIPT)' sh \
		$(TEST_CXX) $(FILE_CHOOSER_SOURCES)

    .PHONY: _file-chooser-native
    _file-chooser-native: $(FILE_CHOOSER_NATIVE_STAMP)

    # ── The app framework (app-framework R7) ──────────────────────────────────
    # A shared library of our own, ABI 0 as the toolkit's, public: it links the
    # toolkit, the undo library, the two file libraries and the C++ runtime.
    # Built with hidden symbols, which its version script exports by name. It
    # compiles the display's text validator in as the toolkit does, for the
    # text a document reads and saves (design, App framework core).
    APP_FRAMEWORK_ABI_MAJOR := 0
    APP_FRAMEWORK_LINKS     := $(TOOLKIT_BUNDLE) $(UNDO_BUNDLE) \
        $(FILE_OPERATIONS_BUNDLE) $(FILE_CHOOSER_BUNDLE) $(LIBCXX_BUNDLE)
    APP_FRAMEWORK_WORK      := $(OBJ)/app-framework
    APP_FRAMEWORK_LIB       := libsolibre-app-framework.so.$(APP_FRAMEWORK_ABI_MAJOR)
    APP_FRAMEWORK_FILE      := $(BUNDLES)/$(APP_FRAMEWORK_BUNDLE)/$(APP_FRAMEWORK_LIB)
    APP_FRAMEWORK_FILES     := $(APP_FRAMEWORK_LIB):0755 manifest.kdl:0644
    $(APP_FRAMEWORK_BUNDLE)_ABI_MAJOR := $(APP_FRAMEWORK_ABI_MAJOR)
    $(APP_FRAMEWORK_BUNDLE)_DIGEST    := $(DIGESTS)/app-framework

    APP_FRAMEWORK_SOURCES  := $(wildcard $(APP_FRAMEWORK_SRC_DIR)/core/*.cc \
        $(APP_FRAMEWORK_SRC_DIR)/sys/*.cc $(APP_FRAMEWORK_SRC_DIR)/api/*.cc)
    APP_FRAMEWORK_OBJECTS  := $(patsubst $(APP_FRAMEWORK_SRC_DIR)/%.cc,$(APP_FRAMEWORK_WORK)/%.key,\
        $(APP_FRAMEWORK_SOURCES)) $(APP_FRAMEWORK_WORK)/scene/text_check.key \
        $(APP_FRAMEWORK_WORK)/kit/edition.key \
        $(patsubst $(KDL_SRC_DIR)/%.cc,$(APP_FRAMEWORK_WORK)/kdl/%.key,$(KDL_SOURCES))
    APP_FRAMEWORK_CXXFLAGS := -fPIC -fvisibility=hidden \
        -I$(APP_FRAMEWORK_SRC_DIR) $(APP_FRAMEWORK_INCLUDES) \
        -I$(TOOLKIT_SRC_DIR)/include $(MEMORY_INCLUDES) $(UNDO_INCLUDES) \
        $(FILE_OPERATIONS_INCLUDES) $(FILE_CHOOSER_INCLUDES) \
        -I$(DISPLAY_SRC_DIR) -I$(SERVICE_KIT_SRC_DIR) -I$(KDL_SRC_DIR) \
        -I$(OBJ)/include -DSOLIBRE_BUILT_IN_USER='"$(BUILT_IN_USER)"'
    APP_FRAMEWORK_FLAGS_FILE := $(OBJ)/app-framework-flags
    APP_FRAMEWORK_LINK_LIBS ?= -nostdlib++ -lc++

    $(APP_FRAMEWORK_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(APP_FRAMEWORK_CXXFLAGS))
	$(INSTALL_NEW)

    APP_FRAMEWORK_OBJECT_DEPS := $(APP_FRAMEWORK_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(APP_FRAMEWORK_WORK)/scene/%.key: $(DISPLAY_SRC_DIR)/scene/%.cc $(APP_FRAMEWORK_OBJECT_DEPS)
	$(unit_compile) $(CXX_TARGET) $(APP_FRAMEWORK_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(APP_FRAMEWORK_WORK)/kit/%.key: $(SERVICE_KIT_SRC_DIR)/kit/%.cc $(APP_FRAMEWORK_OBJECT_DEPS)
	$(unit_compile) $(CXX_TARGET) $(APP_FRAMEWORK_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(APP_FRAMEWORK_WORK)/kdl/%.key: $(KDL_SRC_DIR)/%.cc $(APP_FRAMEWORK_OBJECT_DEPS)
	$(unit_compile) $(CXX_TARGET) $(APP_FRAMEWORK_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(APP_FRAMEWORK_WORK)/%.key: $(APP_FRAMEWORK_SRC_DIR)/%.cc $(APP_FRAMEWORK_OBJECT_DEPS)
	$(unit_compile) $(CXX_TARGET) $(APP_FRAMEWORK_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(APP_FRAMEWORK_WORK)/*/*.d $(APP_FRAMEWORK_WORK)/kdl/*/*.d)

    $(DIGESTS)/app-framework: $(call stamped,app-framework)
	$(NO_COMMAND)

    $(APP_FRAMEWORK_FILE): $(call stamped,app-framework)
	$(NO_COMMAND)

    APP_FRAMEWORK_KEY := $(call stamped,app-framework).key
    APP_FRAMEWORK_PROGRAM := $(APP_FRAMEWORK_WORK)/libsolibre-app-framework

    $(call stamped,app-framework).key: $(APP_FRAMEWORK_OBJECTS) \
        $(APP_FRAMEWORK_SRC_DIR)/app-framework.map $(DIGESTS)/toolchain \
        $(LIBCXX_DIGEST) $(DIGESTS)/toolkit $(DIGESTS)/undo \
        $(DIGESTS)/file-operations $(DIGESTS)/file-chooser \
        $(call missing,$(APP_FRAMEWORK_PROGRAM))
	$(call program_link,$@,$(APP_FRAMEWORK_PROGRAM),$(call digest_text,\
		$(APP_FRAMEWORK_SRC_DIR)/app-framework.map $(DIGESTS)/toolchain \
		$(LIBCXX_DIGEST) $(DIGESTS)/toolkit $(DIGESTS)/undo \
		$(DIGESTS)/file-operations $(DIGESTS)/file-chooser)) \
		$(CXX_TARGET_DRIVER) -shared -Wl,-soname,$(APP_FRAMEWORK_LIB) \
		-Wl,--version-script=$(APP_FRAMEWORK_SRC_DIR)/app-framework.map \
		$(TARGET_LDFLAGS) $(call runpath_flags,$(APP_FRAMEWORK_LINKS)) \
		$(APP_FRAMEWORK_OBJECTS) $(TOOLKIT_FILE) $(UNDO_FILE) \
		$(FILE_OPERATIONS_FILE) $(FILE_CHOOSER_FILE) $(APP_FRAMEWORK_LINK_LIBS)

    $(call stamped,app-framework): $(APP_FRAMEWORK_KEY) \
        $(call missing,$(APP_FRAMEWORK_FILE)) \
        $(call missing,$(DIGESTS)/app-framework)
	mkdir -p $(BUNDLES)/$(APP_FRAMEWORK_BUNDLE) $(DIGESTS) $(dir $@)
	cp -L $(APP_FRAMEWORK_PROGRAM) $(APP_FRAMEWORK_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(APP_FRAMEWORK_FILE).new
	$(call INSTALL_TO,$(APP_FRAMEWORK_FILE))
	{ sha256sum <$(APP_FRAMEWORK_FILE); $(call tree_digest,$(APP_FRAMEWORK_SRC_DIR),include); } \
		| sha256sum | cut -d' ' -f1 >$(DIGESTS)/app-framework.new
	$(call INSTALL_TO,$(DIGESTS)/app-framework) && touch $@

    .PHONY: _app-framework
    _app-framework: $(APP_FRAMEWORK_FILE) $(BUNDLES)/$(APP_FRAMEWORK_BUNDLE)/manifest.kdl

    # The same sources, without the validator, as one archive for the tests of
    # the programs that call the library, which run on the host under the
    # sanitizers: they compile the display's scene themselves. An entry of the
    # store keyed by the sources, headers and flags, as the undo library's is.
    APP_FRAMEWORK_NATIVE_WORK   := $(OBJ)/app-framework-native
    APP_FRAMEWORK_NATIVE_PREFIX := $(CURDIR)/$(APP_FRAMEWORK_NATIVE_WORK)/prefix
    APP_FRAMEWORK_NATIVE_LIB    := $(APP_FRAMEWORK_NATIVE_PREFIX)/lib/libappframework.a
    APP_FRAMEWORK_NATIVE_LIBS    = $(APP_FRAMEWORK_NATIVE_LIB) $(CXX_SANITIZE)
    APP_FRAMEWORK_NATIVE_STAMP  := $(call stamped,app-framework-native)
    APP_FRAMEWORK_NATIVE_SOURCES = $(APP_FRAMEWORK_SOURCES) $(KDL_SOURCES) \
        $(SERVICE_KIT_SRC_DIR)/kit/edition.cc
    APP_FRAMEWORK_NATIVE_INPUTS  = $(APP_FRAMEWORK_NATIVE_SOURCES) \
        $(KDL_SRC_DIR)/kdl.h \
        $(wildcard $(APP_FRAMEWORK_SRC_DIR)/include/solibre/app-framework/*.h \
        $(APP_FRAMEWORK_SRC_DIR)/core/*.h $(APP_FRAMEWORK_SRC_DIR)/sys/*.h \
        $(APP_FRAMEWORK_SRC_DIR)/api/*.h \
        $(FILE_CHOOSER_SRC_DIR)/include/solibre/file-chooser/*.h \
        $(FILE_OPERATIONS_SRC_DIR)/include/solibre/file-operations/*.h \
        $(UNDO_SRC_DIR)/include/solibre/undo/*.h \
        $(MEMORY_SRC_DIR)/include/solibre/memory/*.h \
        $(TOOLKIT_SRC_DIR)/include/solibre/toolkit/*.h \
        $(DISPLAY_SRC_DIR)/scene/text_check.h \
        $(SERVICE_KIT_SRC_DIR)/kit/*.h)

    define APP_FRAMEWORK_NATIVE_SCRIPT
cxx=$$1; shift; mkdir -p "$$STORE_BUILD" "$$DESTDIR$$STORE_PREFIX/lib" && objs=; for f in "$$@"; do o="$$STORE_BUILD/$$(echo "$$f" | tr / _).o"; "$$cxx" --config=$(CURDIR)/$(SETTINGS)/native-cxx.cfg $(CXX_LANGUAGE) $(CXX_WARNINGS) $(CXX_TEST_DEBUG) $(CXX_SANITIZE) -I$(APP_FRAMEWORK_SRC_DIR) $(APP_FRAMEWORK_INCLUDES) -I$(TOOLKIT_SRC_DIR)/include $(MEMORY_INCLUDES) $(UNDO_INCLUDES) $(FILE_OPERATIONS_INCLUDES) $(FILE_CHOOSER_INCLUDES) -I$(DISPLAY_SRC_DIR) -I$(SERVICE_KIT_SRC_DIR) -I$(KDL_SRC_DIR) -I$(OBJ)/include -DSOLIBRE_BUILT_IN_USER=\"$(BUILT_IN_USER)\" -c -o "$$o" "$$f" || exit 1; objs="$$objs $$o"; done; ar rcsD "$$DESTDIR$$STORE_PREFIX/lib/libappframework.a" $$objs
    endef

    $(call stamped,app-framework-native): $(APP_FRAMEWORK_NATIVE_INPUTS) \
        $(NATIVE_CXX_DEPS) $(call missing,$(APP_FRAMEWORK_NATIVE_LIB))
	mkdir -p $(dir $@)
	$(STORE_BUILD) --name app-framework-native --prefix $(APP_FRAMEWORK_NATIVE_PREFIX) --stamp $@ \
		$(foreach f,$(APP_FRAMEWORK_NATIVE_INPUTS),--input $(f)) \
		--input $(SETTINGS)/native-cxx.cfg --after $(call stamped,libcxx-native) \
		--tool $(TEST_CXX) --tool ar -- sh -c '$(APP_FRAMEWORK_NATIVE_SCRIPT)' sh \
		$(TEST_CXX) $(APP_FRAMEWORK_NATIVE_SOURCES)

    .PHONY: _app-framework-native
    _app-framework-native: $(APP_FRAMEWORK_NATIVE_STAMP)

    # ── Icons (desktop R43, R44, R45, R61) ────────────────────────────────────
    # An icon is an SVG file in its bundle's icons/ folder. The build
    # rasterises it on the host, at 1x and 2x, with rsvg-convert to a PNG and
    # tools.icongen to the PAM the bundle ships, so no SVG code runs in the OS.
    # A list is `name:size` for each icon, the size in units. A raster's PAM
    # follows its stamp with an empty recipe, as other installed files do, so
    # an SVG touched to the same raster bytes leaves the PAM alone and the
    # image is not remade; the stamp follows the SVG and the tools alone.
    ICONGEN_SRC := $(wildcard tools/icongen/*.py tools/imagecmp/*.py)
    icon_name = $(word 1,$(subst :, ,$(1)))
    icon_size = $(word 2,$(subst :, ,$(1)))
    icon_files = $(foreach i,$(1),icons/$(call icon_name,$(i))-1x.pam:0644 \
        icons/$(call icon_name,$(i))-2x.pam:0644)

    # ICON_RASTER <bundle>,<name>,<1 or 2>,<pixels>,<folder in the bundle>,
    # <folder of the SVG>: the raster of the SVG, in the bundle's own folder (an
    # app's icons/, or the icon theme's root, as its layout says).
    define ICON_RASTER
    $(BUNDLES)/$(1)/$(5)$(2)-$(3)x.pam: $$(call stamped,icon-$(1)-$(2)-$(3)x)
	$$(NO_COMMAND)

    $$(call stamped,icon-$(1)-$(2)-$(3)x): $(6)/$(2).svg $$(ICONGEN_SRC) \
        $$(call missing,$(BUNDLES)/$(1)/$(5)$(2)-$(3)x.pam)
	mkdir -p $(BUNDLES)/$(1)/$(5) $(OBJ)/icons/$(1) $$(dir $$@)
	rsvg-convert --width $(4) --height $(4) $$< -o $(OBJ)/icons/$(1)/$(2)-$(3)x.png
	$(PYBIN)/python -m tools.icongen $(OBJ)/icons/$(1)/$(2)-$(3)x.png \
		$(BUNDLES)/$(1)/$(5)$(2)-$(3)x.pam.new \
		|| { rm -f $(BUNDLES)/$(1)/$(5)$(2)-$(3)x.pam.new; exit 1; }
	$$(call INSTALL_TO,$(BUNDLES)/$(1)/$(5)$(2)-$(3)x.pam) && touch $$@
    endef

    # ICON_RASTERS_OF <bundle>,<name:size>,<folder in the bundle>,<folder of
    # the SVG>: both rasters of an icon. ICON_RASTERS <bundle>,<name:size> is an
    # app's own, from and to its icons/ folder.
    define ICON_RASTERS_OF
    $(call ICON_RASTER,$(1),$(call icon_name,$(2)),1,$(call icon_size,$(2)),$(3),$(4))
    $(call ICON_RASTER,$(1),$(call icon_name,$(2)),2,$(shell expr $(call icon_size,$(2)) \* 2),$(3),$(4))
    endef

    define ICON_RASTERS
    $(call ICON_RASTERS_OF,$(1),$(2),icons/,$(call src_dir,$(1))/icons)
    endef

    DEMO_ICONS    := demo:48 about:16 text:16 controls:16 collections:16 layout:16 window-parts:16 windows:16 icons:16 behavior:16 placeholder:48
    TOOLKIT_ICONS := app:48
    # The kind icons are the default icon theme's, at the root of its bundle
    # (file-libraries R30), which apps reach through the toolkit's stock icons
    # (R31): Files' bundle holds its app icon alone.
    ICONS_ICONS   := folder:16 document:16 text:16 image:16 pdf:16 audio:16 video:16 archive:16 trash:16 sidebar:16 menu:16 search:16 chevron-right:16 chevron-down:16
    FILES_ICONS   := files:48
    $(foreach i,$(DEMO_ICONS),$(eval $(call ICON_RASTERS,$(DEMO_BUNDLE),$(i))))
    $(foreach i,$(TOOLKIT_ICONS),$(eval $(call ICON_RASTERS,$(TOOLKIT_BUNDLE),$(i))))
    # The toolkit's bundle holds the generic app icon (toolkit-parts R29).
    TOOLKIT_FILES += $(call icon_files,$(TOOLKIT_ICONS))
    $(TOOLKIT_BUNDLE)_FILES := $(TOOLKIT_FILES)
    .PHONY: _toolkit
    _toolkit: $(DIGESTS)/toolkit $(TOOLKIT_FILE) $(BUNDLES)/$(TOOLKIT_BUNDLE)/manifest.kdl $(foreach i,$(TOOLKIT_ICONS),$(foreach x,1 2,$(BUNDLES)/$(TOOLKIT_BUNDLE)/icons/$(call icon_name,$(i))-$(x)x.pam))
    $(foreach i,$(ICONS_ICONS),$(eval $(call ICON_RASTERS_OF,$(ICONS_BUNDLE),$(i),,$(ICONS_SRC_DIR))))
    ICONS_FILES := manifest.kdl:0644 $(foreach i,$(ICONS_ICONS),$(call icon_name,$(i))-1x.pam:0644 $(call icon_name,$(i))-2x.pam:0644)
    .PHONY: _icons
    _icons: $(BUNDLES)/$(ICONS_BUNDLE)/manifest.kdl $(foreach i,$(ICONS_ICONS),$(foreach x,1 2,$(BUNDLES)/$(ICONS_BUNDLE)/$(call icon_name,$(i))-$(x)x.pam))
    $(eval $(call ICON_RASTERS,$(FILES_BUNDLE),files:48))
    TEXT_EDITOR_ICONS := text-editor:48
    $(foreach i,$(TEXT_EDITOR_ICONS),$(eval $(call ICON_RASTERS,$(TEXT_EDITOR_BUNDLE),$(i))))
    SPREADSHEET_ICONS := spreadsheet:48
    $(foreach i,$(SPREADSHEET_ICONS),$(eval $(call ICON_RASTERS,$(SPREADSHEET_BUNDLE),$(i))))
    SYSTEM_SETTINGS_ICONS := system-settings:48
    $(foreach i,$(SYSTEM_SETTINGS_ICONS),$(eval $(call ICON_RASTERS,$(SYSTEM_SETTINGS_BUNDLE),$(i))))

    # ── The demo (toolkit-demo R4, R61, R62) ──────────────────────────────────
    # An app of the built-in application bundle that links the toolkit by its
    # bundle folder, so it relinks only when the toolkit's digest changes. Its
    # objects follow the toolchain's and libc++'s digests and a flags file, as
    # the toolkit's do; a change to a public header of the toolkit recompiles
    # what includes it through -MMD.
    DEMO_WORK        := $(OBJ)/demo
    DEMO_COMMAND     := demo
    DEMO_FILE        := $(BUNDLES)/$(DEMO_BUNDLE)/$(DEMO_COMMAND)
    DEMO_FILES       := $(DEMO_COMMAND):0755 manifest.kdl:0644 $(call icon_files,$(DEMO_ICONS))
    DEMO_LINKS       := $(TOOLKIT_BUNDLE) $(UNDO_BUNDLE) $(FILE_OPERATIONS_BUNDLE) \
        $(FILE_CHOOSER_BUNDLE) $(LIBCXX_BUNDLE)
    DEMO_SOURCES     := $(wildcard $(DEMO_SRC_DIR)/*.cc $(DEMO_SRC_DIR)/core/*.cc \
        $(DEMO_SRC_DIR)/pages/*.cc)
    DEMO_OBJECTS     := $(patsubst $(DEMO_SRC_DIR)/%.cc,$(DEMO_WORK)/%.key,$(DEMO_SOURCES))
    DEMO_CXXFLAGS    := -I$(DEMO_SRC_DIR) -I$(TOOLKIT_SRC_DIR)/include \
        $(MEMORY_INCLUDES) $(UNDO_INCLUDES) $(FILE_OPERATIONS_INCLUDES) \
        $(FILE_CHOOSER_INCLUDES) \
        -I$(CONFIG_SRC_DIR) -I$(SERVICE_KIT_SRC_DIR) -I$(KDL_SRC_DIR) \
        -I$(PINNED_PLACES_SRC_DIR) -I$(OBJ)/include
    DEMO_FLAGS_FILE  := $(OBJ)/demo-flags
    DEMO_LINK_LIBS   ?= -nostdlib++ -lc++

    $(DEMO_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(DEMO_CXXFLAGS))
	$(INSTALL_NEW)

    DEMO_OBJECT_DEPS := $(DEMO_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(DEMO_WORK)/%.key: $(DEMO_SRC_DIR)/%.cc $(DEMO_OBJECT_DEPS) | $(PATHS_H)
	$(unit_compile) $(CXX_TARGET) $(DEMO_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(DEMO_WORK)/*.d $(DEMO_WORK)/*/*.d)

    $(DEMO_FILE): $(call stamped,demo)
	$(NO_COMMAND)

    DEMO_KEY := $(call stamped,demo).key
    DEMO_PROGRAM := $(DEMO_WORK)/demo

    $(call stamped,demo).key: $(DEMO_OBJECTS) $(PINNED_PLACES_KEY) $(KIT_KEY) \
        $(DIGESTS)/toolkit $(DIGESTS)/undo $(DIGESTS)/file-operations \
        $(DIGESTS)/file-chooser \
        $(call link_digests,$(LIBCXX_BUNDLE)) $(call missing,$(DEMO_PROGRAM))
	$(call program_link,$@,$(DEMO_PROGRAM),$(call digest_text,$(DIGESTS)/toolkit \
		$(DIGESTS)/undo $(DIGESTS)/file-operations $(DIGESTS)/file-chooser \
		$(call link_digests,$(LIBCXX_BUNDLE)))) $(CXX_TARGET_DRIVER) \
		$(call library_ldflags,$(DEMO_LINKS),$(TOOLKIT_TEXT_BUNDLES)) $(DEMO_OBJECTS) $(PINNED_PLACES_LIB) \
		$(KIT_LIB) $(TOOLKIT_FILE) $(UNDO_FILE) $(FILE_CHOOSER_FILE) \
		$(FILE_OPERATIONS_FILE) $(DEMO_LINK_LIBS)

    $(call stamped,demo): $(DEMO_KEY) $(call missing,$(DEMO_FILE))
	mkdir -p $(dir $(DEMO_FILE)) $(dir $@)
	cp -L $(DEMO_PROGRAM) $(DEMO_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(DEMO_FILE).new
	$(call INSTALL_TO,$(DEMO_FILE)) && touch $@

    .PHONY: _demo
    _demo: $(DEMO_FILE) $(BUNDLES)/$(DEMO_BUNDLE)/manifest.kdl


    # ── The desktop (desktop R31, R60, R61) ───────────────────────────────────
    # A service of the built-in service bundles, built as the demo is and linked
    # to the toolkit by its bundle folder, so it relinks only when the toolkit's
    # digest changes. Its manifest is a comment, as display-core R50 says of a
    # service. Its icons are the apps', and the generic one the toolkit's.
    DESKTOP_WORK        := $(OBJ)/desktop
    DESKTOP_COMMAND     := desktop
    DESKTOP_FILE        := $(BUNDLES)/$(DESKTOP_BUNDLE)/$(DESKTOP_COMMAND)
    DESKTOP_FILES       := $(DESKTOP_COMMAND):0755 manifest.kdl:0644
    DESKTOP_LINKS       := $(TOOLKIT_BUNDLE) $(LIBCXX_BUNDLE)
    DESKTOP_SOURCES     := $(wildcard $(DESKTOP_SRC_DIR)/*.cc $(DESKTOP_SRC_DIR)/core/*.cc $(DESKTOP_SRC_DIR)/sys/*.cc)
    DESKTOP_OBJECTS     := $(patsubst $(DESKTOP_SRC_DIR)/%.cc,$(DESKTOP_WORK)/%.key,$(DESKTOP_SOURCES)) \
        $(DESKTOP_WORK)/kit/edition.key
    DESKTOP_CXXFLAGS    := -I$(DESKTOP_SRC_DIR) -I$(TOOLKIT_SRC_DIR)/include \
        $(MEMORY_INCLUDES) -I$(SERVICE_KIT_SRC_DIR) -I$(OBJ)/include
    DESKTOP_FLAGS_FILE  := $(OBJ)/desktop-flags
    DESKTOP_LINK_LIBS   ?= -nostdlib++ -lc++

    $(DESKTOP_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(DESKTOP_CXXFLAGS))
	$(INSTALL_NEW)

    DESKTOP_OBJECT_DEPS := $(DESKTOP_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(DESKTOP_WORK)/%.key: $(DESKTOP_SRC_DIR)/%.cc $(DESKTOP_OBJECT_DEPS) | $(PATHS_H)
	$(unit_compile) $(CXX_TARGET) $(DESKTOP_CXXFLAGS) -c -o $(@:.key=.o) $<

    $(DESKTOP_WORK)/kit/%.key: $(SERVICE_KIT_SRC_DIR)/kit/%.cc $(DESKTOP_OBJECT_DEPS)
	$(unit_compile) $(CXX_TARGET) $(DESKTOP_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(DESKTOP_WORK)/*.d $(DESKTOP_WORK)/*/*.d)

    $(DESKTOP_FILE): $(call stamped,desktop)
	$(NO_COMMAND)

    DESKTOP_KEY := $(call stamped,desktop).key
    DESKTOP_PROGRAM := $(DESKTOP_WORK)/desktop

    $(call stamped,desktop).key: $(DESKTOP_OBJECTS) $(DIGESTS)/toolkit $(DIGESTS)/undo \
        $(call link_digests,$(LIBCXX_BUNDLE)) $(call missing,$(DESKTOP_PROGRAM))
	$(call program_link,$@,$(DESKTOP_PROGRAM),$(call digest_text,$(DIGESTS)/toolkit \
		$(call link_digests,$(LIBCXX_BUNDLE)))) $(CXX_TARGET_DRIVER) \
		$(call library_ldflags,$(DESKTOP_LINKS),$(UNDO_BUNDLE) $(TOOLKIT_TEXT_BUNDLES)) $(DESKTOP_OBJECTS) $(TOOLKIT_FILE) \
		$(DESKTOP_LINK_LIBS)

    $(call stamped,desktop): $(DESKTOP_KEY) $(call missing,$(DESKTOP_FILE))
	mkdir -p $(dir $(DESKTOP_FILE)) $(dir $@)
	cp -L $(DESKTOP_PROGRAM) $(DESKTOP_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(DESKTOP_FILE).new
	$(call INSTALL_TO,$(DESKTOP_FILE)) && touch $@

    .PHONY: _desktop
    _desktop: $(DESKTOP_FILE) $(BUNDLES)/$(DESKTOP_BUNDLE)/manifest.kdl

    # ── Files (desktop R52, R60, R61) ─────────────────────────────────────────
    # An app of the built-in application bundle, built as the demo is, linked to
    # the toolkit by its bundle folder, and reading the built-in user's home
    # folder (its icons are rasterised from its SVGs).
    FILES_WORK        := $(OBJ)/files
    FILES_COMMAND     := files
    FILES_FILE        := $(BUNDLES)/$(FILES_BUNDLE)/$(FILES_COMMAND)
    FILES_FILES       := $(FILES_COMMAND):0755 manifest.kdl:0644 $(call icon_files,$(FILES_ICONS))
    FILES_LINKS       := $(TOOLKIT_BUNDLE) $(UNDO_BUNDLE) $(FILE_OPERATIONS_BUNDLE) \
        $(FILE_CHOOSER_BUNDLE) $(LIBCXX_BUNDLE)
    FILES_SOURCES     := $(wildcard $(FILES_SRC_DIR)/*.cc $(FILES_SRC_DIR)/core/*.cc \
        $(FILES_SRC_DIR)/sys/*.cc)
    FILES_OBJECTS     := $(patsubst $(FILES_SRC_DIR)/%.cc,$(FILES_WORK)/%.key,$(FILES_SOURCES))
    FILES_CXXFLAGS    := $(FILES_INCLUDES) -DSOLIBRE_CONFIG_BUNDLE='"$(CONFIG_BUNDLE)"' \
        -I$(OBJ)/include -DSOLIBRE_BUILT_IN_USER='"$(BUILT_IN_USER)"'
    FILES_FLAGS_FILE  := $(OBJ)/files-flags
    FILES_LINK_LIBS   ?= -nostdlib++ -lc++

    $(FILES_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(FILES_CXXFLAGS))
	$(INSTALL_NEW)

    FILES_OBJECT_DEPS := $(FILES_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(FILES_WORK)/%.key: $(FILES_SRC_DIR)/%.cc $(FILES_OBJECT_DEPS) | $(PATHS_H)
	$(unit_compile) $(CXX_TARGET) $(FILES_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(FILES_WORK)/*.d $(FILES_WORK)/*/*.d $(FILES_WORK)/*/*/*.d)

    $(FILES_FILE): $(call stamped,files)
	$(NO_COMMAND)

    FILES_KEY := $(call stamped,files).key
    FILES_PROGRAM := $(FILES_WORK)/files

    $(call stamped,files).key: $(FILES_OBJECTS) $(CONFIG_KEY) $(PINNED_PLACES_KEY) $(KDL_KEY) $(KIT_KEY) $(DIGESTS)/toolkit \
        $(DIGESTS)/undo $(DIGESTS)/file-operations $(DIGESTS)/file-chooser $(call link_digests,$(LIBCXX_BUNDLE)) $(call missing,$(FILES_PROGRAM))
	$(call program_link,$@,$(FILES_PROGRAM),$(call digest_text,$(DIGESTS)/toolkit \
		$(DIGESTS)/undo $(DIGESTS)/file-operations $(DIGESTS)/file-chooser $(call link_digests,$(LIBCXX_BUNDLE)))) $(CXX_TARGET_DRIVER) \
		$(call library_ldflags,$(FILES_LINKS),$(TOOLKIT_TEXT_BUNDLES)) $(FILES_OBJECTS) $(CONFIG_LIB) $(PINNED_PLACES_LIB) $(KDL_LIB) $(KIT_LIB) \
		$(TOOLKIT_FILE) $(UNDO_FILE) $(FILE_CHOOSER_FILE) $(FILE_OPERATIONS_FILE) $(FILES_LINK_LIBS)

    $(call stamped,files): $(FILES_KEY) $(call missing,$(FILES_FILE))
	mkdir -p $(dir $(FILES_FILE)) $(dir $@)
	cp -L $(FILES_PROGRAM) $(FILES_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(FILES_FILE).new
	$(call INSTALL_TO,$(FILES_FILE)) && touch $@

    .PHONY: _files
    _files: $(FILES_FILE) $(BUNDLES)/$(FILES_BUNDLE)/manifest.kdl $(foreach i,$(FILES_ICONS),$(foreach x,1 2,$(BUNDLES)/$(FILES_BUNDLE)/icons/$(call icon_name,$(i))-$(x)x.pam))

    # ── Text Editor (text-editor R18, R31, R32) ───────────────────────────────
    # An app of the built-in application bundle, built as Files is, linked to the
    # toolkit by its bundle folder.
    TEXT_EDITOR_WORK     := $(OBJ)/text-editor
    TEXT_EDITOR_COMMAND  := text-editor
    TEXT_EDITOR_FILE     := $(BUNDLES)/$(TEXT_EDITOR_BUNDLE)/$(TEXT_EDITOR_COMMAND)
    TEXT_EDITOR_FILES    := $(TEXT_EDITOR_COMMAND):0755 manifest.kdl:0644 \
        $(call icon_files,$(TEXT_EDITOR_ICONS))
    TEXT_EDITOR_LINKS    := $(TOOLKIT_BUNDLE) $(UNDO_BUNDLE) \
        $(APP_FRAMEWORK_BUNDLE) $(LIBCXX_BUNDLE)
    TEXT_EDITOR_SOURCES  := $(wildcard $(TEXT_EDITOR_SRC_DIR)/*.cc \
        $(TEXT_EDITOR_SRC_DIR)/core/*.cc)
    TEXT_EDITOR_OBJECTS  := $(patsubst $(TEXT_EDITOR_SRC_DIR)/%.cc,$(TEXT_EDITOR_WORK)/%.key,\
        $(TEXT_EDITOR_SOURCES))
    TEXT_EDITOR_CXXFLAGS := -I$(TEXT_EDITOR_SRC_DIR) \
        -I$(TOOLKIT_SRC_DIR)/include $(MEMORY_INCLUDES) $(UNDO_INCLUDES) \
        $(APP_FRAMEWORK_INCLUDES) \
        $(FILE_OPERATIONS_INCLUDES) $(FILE_CHOOSER_INCLUDES) \
        -I$(CONFIG_SRC_DIR) -I$(SERVICE_KIT_SRC_DIR) -I$(KDL_SRC_DIR) \
        -I$(PINNED_PLACES_SRC_DIR) -I$(OBJ)/include
    TEXT_EDITOR_FLAGS_FILE := $(OBJ)/text-editor-flags
    TEXT_EDITOR_LINK_LIBS ?= -nostdlib++ -lc++

    $(TEXT_EDITOR_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(TEXT_EDITOR_CXXFLAGS))
	$(INSTALL_NEW)

    TEXT_EDITOR_OBJECT_DEPS := $(TEXT_EDITOR_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(TEXT_EDITOR_WORK)/%.key: $(TEXT_EDITOR_SRC_DIR)/%.cc $(TEXT_EDITOR_OBJECT_DEPS) | $(PATHS_H)
	$(unit_compile) $(CXX_TARGET) $(TEXT_EDITOR_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(TEXT_EDITOR_WORK)/*.d $(TEXT_EDITOR_WORK)/*/*.d)

    $(TEXT_EDITOR_FILE): $(call stamped,text-editor)
	$(NO_COMMAND)

    TEXT_EDITOR_KEY := $(call stamped,text-editor).key
    TEXT_EDITOR_PROGRAM := $(TEXT_EDITOR_WORK)/text-editor

    $(call stamped,text-editor).key: $(TEXT_EDITOR_OBJECTS) $(PINNED_PLACES_KEY) $(KIT_KEY) $(DIGESTS)/toolkit \
        $(DIGESTS)/undo $(DIGESTS)/app-framework $(call link_digests,$(LIBCXX_BUNDLE)) $(call missing,$(TEXT_EDITOR_PROGRAM))
	$(call program_link,$@,$(TEXT_EDITOR_PROGRAM),$(call digest_text,$(DIGESTS)/toolkit \
		$(DIGESTS)/undo $(DIGESTS)/app-framework $(call link_digests,$(LIBCXX_BUNDLE)))) $(CXX_TARGET_DRIVER) \
		$(call library_ldflags,$(TEXT_EDITOR_LINKS),$(FILE_CHOOSER_BUNDLE) $(FILE_OPERATIONS_BUNDLE) $(TOOLKIT_TEXT_BUNDLES)) $(TEXT_EDITOR_OBJECTS) $(PINNED_PLACES_LIB) $(KIT_LIB) \
		$(TOOLKIT_FILE) $(UNDO_FILE) $(APP_FRAMEWORK_FILE) $(TEXT_EDITOR_LINK_LIBS)

    $(call stamped,text-editor): $(TEXT_EDITOR_KEY) $(call missing,$(TEXT_EDITOR_FILE))
	mkdir -p $(dir $(TEXT_EDITOR_FILE)) $(dir $@)
	cp -L $(TEXT_EDITOR_PROGRAM) $(TEXT_EDITOR_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(TEXT_EDITOR_FILE).new
	$(call INSTALL_TO,$(TEXT_EDITOR_FILE)) && touch $@

    .PHONY: _text-editor
    _text-editor: $(TEXT_EDITOR_FILE) $(BUNDLES)/$(TEXT_EDITOR_BUNDLE)/manifest.kdl $(foreach i,$(TEXT_EDITOR_ICONS),$(foreach x,1 2,$(BUNDLES)/$(TEXT_EDITOR_BUNDLE)/icons/$(call icon_name,$(i))-$(x)x.pam))

    # ── Spreadsheet (spreadsheet R25, R43, Q4) ───────────────────────────────
    # An app of the built-in application bundle, built as Text Editor is, linked
    # to the toolkit by its bundle folder.
    SPREADSHEET_WORK     := $(OBJ)/spreadsheet
    SPREADSHEET_COMMAND  := spreadsheet
    SPREADSHEET_FILE     := $(BUNDLES)/$(SPREADSHEET_BUNDLE)/$(SPREADSHEET_COMMAND)
    SPREADSHEET_FILES    := $(SPREADSHEET_COMMAND):0755 manifest.kdl:0644 \
        $(call icon_files,$(SPREADSHEET_ICONS))
    SPREADSHEET_LINKS    := $(TOOLKIT_BUNDLE) $(UNDO_BUNDLE) \
        $(APP_FRAMEWORK_BUNDLE) $(LIBCXX_BUNDLE)
    SPREADSHEET_SOURCES  := $(wildcard $(SPREADSHEET_SRC_DIR)/*.cc \
        $(SPREADSHEET_SRC_DIR)/core/*.cc $(SPREADSHEET_SRC_DIR)/sys/*.cc)
    # Spreadsheet shows the pinned folders (pinned-folders R41, adoption R1), so
    # it links the pinned-places client library, as Text Editor does.
    SPREADSHEET_OBJECTS  := $(patsubst $(SPREADSHEET_SRC_DIR)/%.cc,$(SPREADSHEET_WORK)/%.key,\
        $(SPREADSHEET_SOURCES))
    SPREADSHEET_CXXFLAGS := -I$(SPREADSHEET_SRC_DIR) $(MEMORY_INCLUDES) \
        $(UNDO_INCLUDES) $(APP_FRAMEWORK_INCLUDES) \
        -I$(TOOLKIT_SRC_DIR)/include \
        $(FILE_OPERATIONS_INCLUDES) $(FILE_CHOOSER_INCLUDES) \
        -I$(CONFIG_SRC_DIR) -I$(SERVICE_KIT_SRC_DIR) -I$(KDL_SRC_DIR) \
        -I$(PINNED_PLACES_SRC_DIR) -I$(OBJ)/include
    SPREADSHEET_FLAGS_FILE := $(OBJ)/spreadsheet-flags
    SPREADSHEET_LINK_LIBS ?= -nostdlib++ -lc++

    $(SPREADSHEET_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(SPREADSHEET_CXXFLAGS))
	$(INSTALL_NEW)

    SPREADSHEET_OBJECT_DEPS := $(SPREADSHEET_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(SPREADSHEET_WORK)/%.key: $(SPREADSHEET_SRC_DIR)/%.cc $(SPREADSHEET_OBJECT_DEPS) | $(PATHS_H)
	$(unit_compile) $(CXX_TARGET) $(SPREADSHEET_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(SPREADSHEET_WORK)/*.d $(SPREADSHEET_WORK)/*/*.d)

    $(SPREADSHEET_FILE): $(call stamped,spreadsheet)
	$(NO_COMMAND)

    SPREADSHEET_KEY := $(call stamped,spreadsheet).key
    SPREADSHEET_PROGRAM := $(SPREADSHEET_WORK)/spreadsheet

    $(call stamped,spreadsheet).key: $(SPREADSHEET_OBJECTS) $(PINNED_PLACES_KEY) $(KIT_KEY) $(DIGESTS)/toolkit \
        $(DIGESTS)/undo $(DIGESTS)/app-framework $(call link_digests,$(LIBCXX_BUNDLE)) $(call missing,$(SPREADSHEET_PROGRAM))
	$(call program_link,$@,$(SPREADSHEET_PROGRAM),$(call digest_text,$(DIGESTS)/toolkit \
		$(DIGESTS)/undo $(DIGESTS)/app-framework $(call link_digests,$(LIBCXX_BUNDLE)))) $(CXX_TARGET_DRIVER) \
		$(call library_ldflags,$(SPREADSHEET_LINKS),$(FILE_CHOOSER_BUNDLE) $(FILE_OPERATIONS_BUNDLE) $(TOOLKIT_TEXT_BUNDLES)) $(SPREADSHEET_OBJECTS) $(PINNED_PLACES_LIB) $(KIT_LIB) $(TOOLKIT_FILE) \
		$(UNDO_FILE) $(APP_FRAMEWORK_FILE) $(SPREADSHEET_LINK_LIBS)

    $(call stamped,spreadsheet): $(SPREADSHEET_KEY) $(call missing,$(SPREADSHEET_FILE))
	mkdir -p $(dir $(SPREADSHEET_FILE)) $(dir $@)
	cp -L $(SPREADSHEET_PROGRAM) $(SPREADSHEET_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(SPREADSHEET_FILE).new
	$(call INSTALL_TO,$(SPREADSHEET_FILE)) && touch $@

    .PHONY: _spreadsheet
    _spreadsheet: $(SPREADSHEET_FILE) $(BUNDLES)/$(SPREADSHEET_BUNDLE)/manifest.kdl $(foreach i,$(SPREADSHEET_ICONS),$(foreach x,1 2,$(BUNDLES)/$(SPREADSHEET_BUNDLE)/icons/$(call icon_name,$(i))-$(x)x.pam))

    # ── System Settings (system-settings R16, R21, R22) ───────────────────────
    # An app of the built-in application bundle, built as Text Editor is, linked
    # to the toolkit by its bundle folder, so an edit of the toolkit relinks it
    # and an edit of nothing it links rebuilds none of it.
    SYSTEM_SETTINGS_WORK     := $(OBJ)/system-settings
    SYSTEM_SETTINGS_COMMAND  := system-settings
    SYSTEM_SETTINGS_FILE     := $(BUNDLES)/$(SYSTEM_SETTINGS_BUNDLE)/$(SYSTEM_SETTINGS_COMMAND)
    SYSTEM_SETTINGS_FILES    := $(SYSTEM_SETTINGS_COMMAND):0755 manifest.kdl:0644 \
        $(call icon_files,$(SYSTEM_SETTINGS_ICONS))
    SYSTEM_SETTINGS_LINKS    := $(TOOLKIT_BUNDLE) $(LIBCXX_BUNDLE)
    SYSTEM_SETTINGS_SOURCES  := $(wildcard $(SYSTEM_SETTINGS_SRC_DIR)/*.cc)
    SYSTEM_SETTINGS_OBJECTS  := $(patsubst $(SYSTEM_SETTINGS_SRC_DIR)/%.cc,\
        $(SYSTEM_SETTINGS_WORK)/%.key,$(SYSTEM_SETTINGS_SOURCES))
    SYSTEM_SETTINGS_CXXFLAGS := -I$(SYSTEM_SETTINGS_SRC_DIR) \
        -I$(TOOLKIT_SRC_DIR)/include $(MEMORY_INCLUDES) -I$(OBJ)/include
    SYSTEM_SETTINGS_FLAGS_FILE := $(OBJ)/system-settings-flags
    SYSTEM_SETTINGS_LINK_LIBS ?= -nostdlib++ -lc++

    $(SYSTEM_SETTINGS_FLAGS_FILE): FORCE
	mkdir -p $(dir $@)
	$(file >$@.new,$(CXX_TARGET) $(SYSTEM_SETTINGS_CXXFLAGS))
	$(INSTALL_NEW)

    SYSTEM_SETTINGS_OBJECT_DEPS := $(SYSTEM_SETTINGS_FLAGS_FILE) $(DIGESTS)/toolchain $(LIBCXX_DIGEST)

    $(SYSTEM_SETTINGS_WORK)/%.key: $(SYSTEM_SETTINGS_SRC_DIR)/%.cc $(SYSTEM_SETTINGS_OBJECT_DEPS) | $(PATHS_H)
	$(unit_compile) $(CXX_TARGET) $(SYSTEM_SETTINGS_CXXFLAGS) -c -o $(@:.key=.o) $<

    -include $(wildcard $(SYSTEM_SETTINGS_WORK)/*.d)

    $(SYSTEM_SETTINGS_FILE): $(call stamped,system-settings)
	$(NO_COMMAND)

    SYSTEM_SETTINGS_KEY := $(call stamped,system-settings).key
    SYSTEM_SETTINGS_PROGRAM := $(SYSTEM_SETTINGS_WORK)/system-settings

    $(call stamped,system-settings).key: $(SYSTEM_SETTINGS_OBJECTS) $(DIGESTS)/toolkit $(DIGESTS)/undo \
        $(call link_digests,$(LIBCXX_BUNDLE)) $(call missing,$(SYSTEM_SETTINGS_PROGRAM))
	$(call program_link,$@,$(SYSTEM_SETTINGS_PROGRAM),$(call digest_text,$(DIGESTS)/toolkit \
		$(call link_digests,$(LIBCXX_BUNDLE)))) $(CXX_TARGET_DRIVER) \
		$(call library_ldflags,$(SYSTEM_SETTINGS_LINKS),$(UNDO_BUNDLE) $(TOOLKIT_TEXT_BUNDLES)) $(SYSTEM_SETTINGS_OBJECTS) $(TOOLKIT_FILE) \
		$(SYSTEM_SETTINGS_LINK_LIBS)

    $(call stamped,system-settings): $(SYSTEM_SETTINGS_KEY) $(call missing,$(SYSTEM_SETTINGS_FILE))
	mkdir -p $(dir $(SYSTEM_SETTINGS_FILE)) $(dir $@)
	cp -L $(SYSTEM_SETTINGS_PROGRAM) $(SYSTEM_SETTINGS_FILE).new
	$(CROSS_COMPILE)strip --strip-unneeded $(SYSTEM_SETTINGS_FILE).new
	$(call INSTALL_TO,$(SYSTEM_SETTINGS_FILE)) && touch $@

    .PHONY: _system-settings
    _system-settings: $(SYSTEM_SETTINGS_FILE) $(BUNDLES)/$(SYSTEM_SETTINGS_BUNDLE)/manifest.kdl $(foreach i,$(SYSTEM_SETTINGS_ICONS),$(foreach x,1 2,$(BUNDLES)/$(SYSTEM_SETTINGS_BUNDLE)/icons/$(call icon_name,$(i))-$(x)x.pam))

    # The display's bundle (R47, R50): both programs, the manifest and the
    # shipped theme. No probe is shipped.
    # (The manifest is copied by the rule for every bundle's.)
    DISPLAY_FILES := $(DEVICE_HELPER_COMMAND):0755 $(PROCESS_HELPER_COMMAND):0755 $(DISPLAY_CORE_COMMAND):0755 $(DISPLAY_WORKER_COMMAND):0755 $(TEST_CLIENT_COMMAND):0755 manifest.kdl:0644 themes/solibre.kdl:0644

    $(BUNDLES)/$(DISPLAY_BUNDLE)/themes/solibre.kdl: $(DISPLAY_SRC_DIR)/themes/solibre.kdl
	mkdir -p $(dir $@)
	cp $< $@.new
	$(INSTALL_NEW)

    .PHONY: _display
    _display: $(call bundle_inputs,$(DISPLAY_BUNDLE),$(DISPLAY_FILES))

    # ── Edition image ─────────────────────────────────────────────────────────
    # A fresh stage holds the edition's files; the timestamp and UUID are fixed,
    # so the same inputs give the same image (R14).
    EDITION_STAGE := $(OBJ)/edition
    EDITION_IMG   := $(OBJ)/editions/$(EDITION).img
    EROFS_ARGS    := --quiet -zlz4hc --all-root -T 0 \
        -U 00000000-0000-0000-0000-000000000000

    # The edition table: a word <kind>:<P> for each bundle the edition holds,
    # in the order they are staged. The kind is the folder of the hierarchy the
    # bundle installs under, which the gate compares with the kind map's (R31).
    # <P> keys the bundle's <P>_BUNDLE and its image file list <P>_FILES (an
    # app's folder is named by <P>_COMMAND); a font's is <P>_FONT_BUNDLE and its
    # list is made from the fragment's (R34).
    EDITION_BUNDLES := commands:INIT commands:BASH commands:TOYBOX
    EDITION_BUNDLES += commands:SANDBOX commands:GUICHECK
    EDITION_BUNDLES += libraries:MUSL libraries:LIBCXX libraries:UDEV
    EDITION_BUNDLES += libraries:TOOLKIT libraries:FREETYPE libraries:HARFBUZZ
    EDITION_BUNDLES += libraries:LIBEVDEV libraries:XKBCOMMON libraries:MTDEV
    EDITION_BUNDLES += libraries:LIBINPUT libraries:LIBUNIBREAK
    EDITION_BUNDLES += libraries:SHEENBIDI
    EDITION_BUNDLES += libraries:FILE_OPERATIONS libraries:FILE_CHOOSER
    EDITION_BUNDLES += libraries:MEMORY libraries:UNDO libraries:APP_FRAMEWORK
    EDITION_BUNDLES += services:DISPLAY services:DESKTOP services:CONFIG
    EDITION_BUNDLES += services:PINNED_PLACES
    EDITION_BUNDLES += applications:DEMO applications:FILES
    EDITION_BUNDLES += applications:TEXT_EDITOR applications:SYSTEM_SETTINGS
    EDITION_BUNDLES += applications:SPREADSHEET
    EDITION_BUNDLES += fonts:INTER fonts:NOTOSANS fonts:EMOJI fonts:MONO
    EDITION_BUNDLES += icons:ICONS
    edition_kind = $(word 1,$(subst :, ,$(1)))
    edition_id   = $(word 2,$(subst :, ,$(1)))

    # What the image is built from: the files of every bundle of the table, the
    # fonts' digests and manifests in place of their files, and the generated
    # paths. The fonts' lists name files no rule makes alone.
    edition_inputs = $(if $(filter fonts,$(call edition_kind,$(1))),\
        $(DIGESTS)/font-$($(call edition_id,$(1))_FONT_BUNDLE) \
        $(BUNDLES)/$($(call edition_id,$(1))_FONT_BUNDLE)/manifest.kdl,\
        $(call bundle_inputs,$($(call edition_id,$(1))_BUNDLE),\
        $($(call edition_id,$(1))_FILES)))
    EDITION_INPUTS = $(PATHS_MK) $(TOYBOX_APPLETS) $(DIGESTS)/xkb-data \
        scripts/during-make/edition-check-file-libraries-layout.sh \
        docs/specs/file-libraries/spec.md \
        $(foreach w,$(EDITION_BUNDLES),$(call edition_inputs,$(w)))

    # Each bundle is staged at its place in the hierarchy from its list of
    # files, libinput's quirks among them. One recipe line each, so a failed
    # copy stops the build. stage_<kind> <P>
    define NL


    endef
    edition_folder_commands = $(call command_bundle,$($(1)_BUNDLE))
    edition_folder_libraries = $(call library_bundle,$($(1)_BUNDLE),$($($(1)_BUNDLE)_ABI_MAJOR))
    edition_folder_services = $(subst {bundle},$($(1)_BUNDLE),$(SOLIBRE_PATH_SYSTEM_CURRENT_SERVICES_BUNDLE_FMT))
    edition_folder_applications = $(subst {app-name},$($(1)_COMMAND),$(SOLIBRE_PATH_SYSTEM_CURRENT_APPLICATIONS_APP_NAME_APP_FMT))
    stage_edition_bundle = $(call stage_bundle,$(EDITION_STAGE)/$(call edition_relative,$(call edition_folder_$(1),$(2))),$($(2)_BUNDLE),$($(2)_FILES))
    stage_commands = $(call stage_edition_bundle,commands,$(1))
    stage_libraries = $(call stage_edition_bundle,libraries,$(1))
    stage_services = $(call stage_edition_bundle,services,$(1))
    stage_applications = $(call stage_edition_bundle,applications,$(1))
    edition_folder_icons = $(subst {bundle},$($(1)_BUNDLE),$(SOLIBRE_PATH_SYSTEM_CURRENT_ICONS_BUNDLE_FMT))
    stage_icons = $(call stage_edition_bundle,icons,$(1))
    # The fonts: each bundle's list is its font files, as the fragment lists them
    # (so a name with brackets is quoted), and its manifest. The keymap data is
    # synced into the xkbcommon bundle's xkb folder with the modes of the image.
    FONT_DIR   := $(call edition_relative,$(SOLIBRE_PATH_SYSTEM_CURRENT_FONTS))
    FONT_FMT   := $(SOLIBRE_PATH_SYSTEM_CURRENT_FONTS_BUNDLE_FMT)
    font_bundle = $(call edition_relative,$(subst {bundle},$(1),$(FONT_FMT)))
    font_list  = $(foreach w,$($(1)_FONT_FILES),$(call font_name,$(w)):0644) manifest.kdl:0644
    font_stage = $(EDITION_STAGE)/$(call font_bundle,$($(1)_FONT_BUNDLE))
    stage_font = $(call stage_bundle,$(call font_stage,$(1)),$($(1)_FONT_BUNDLE),$(call font_list,$(1)))
    stage_fonts = install -d -m 0755 $(EDITION_STAGE)/$(FONT_DIR) && $(call stage_font,$(1))
    MUSL_STAGE   := $(EDITION_STAGE)/$(call edition_relative,\
        $(call library_bundle,$(MUSL_BUNDLE),$(MUSL_ABI_MAJOR)))
    TOYBOX_STAGE := $(EDITION_STAGE)/$(call edition_relative,\
        $(call command_bundle,$(TOYBOX_BUNDLE)))
    XKB_BUNDLE := $(call library_bundle,$(XKBCOMMON_BUNDLE),$(XKBCOMMON_ABI_MAJOR))
    XKB_DIR    := $(call edition_relative,$(XKB_BUNDLE))
    XKB_STAGE  := $(EDITION_STAGE)/$(XKB_DIR)/xkb

    define STAGE_EDITION :=
rm -rf $(EDITION_STAGE)
$(foreach w,$(EDITION_BUNDLES),$(call stage_$(call edition_kind,$(w)),$(call edition_id,$(w)))$(NL))
ln -s libc.so $(MUSL_STAGE)/ld-musl-$(ARCH).so.1
while read -r applet; do ln -s toybox $(TOYBOX_STAGE)/$$applet; done <$(TOYBOX_APPLETS)
rsync -r --chmod=D0755,F0644 $(XKBDATA_TREE)/ $(XKB_STAGE)/
sh scripts/during-make/edition-check-file-libraries-layout.sh docs/specs/file-libraries/spec.md $(EDITION_STAGE) $(CROSS_COMPILE)nm
    endef

    $(EDITION_IMG): $(EDITION_INPUTS)
	mkdir -p $(dir $@)
	$(STAGE_EDITION)
	mkfs.erofs $(EROFS_ARGS) $@.tmp $(EDITION_STAGE) \
		|| { rm -f $@.tmp; exit 1; }
	mv $@.tmp $@

    # ── Boot files and the UKI ────────────────────────────────────────────────
    # The boot files are written from make variables, so editing one rebuilds the
    # UKI and the disk only when its content changes (R16). Their folder is made
    # first, before any recipe's $(file) writes into it.
    BOOT_OBJ := $(OBJ)/boot
    BOOT_X64 := /opt/systemd-boot-x64
    UKI      := $(BOOT_OBJ)/$(EDITION).efi

    define OS_RELEASE :=
NAME="Solibre"
ID=solibre
PRETTY_NAME="Solibre $(EDITION)"
    endef

    define LOADER_CONF :=
default $(EDITION).efi
timeout 0
    endef

    $(BOOT_OBJ):
	mkdir -p $@

    # The UKI's command line has no newline.
    $(BOOT_OBJ)/cmdline: config/boot.cmdline FORCE | $(BOOT_OBJ)
	printf '%s' "$(BOOT_CMDLINE)" >$@.new || { rm -f $@.new; exit 1; }
	$(INSTALL_NEW)

    $(BOOT_OBJ)/os-release: FORCE | $(BOOT_OBJ)
	$(file >$@.new,$(OS_RELEASE))
	$(INSTALL_NEW)

    $(BOOT_OBJ)/loader.conf: FORCE | $(BOOT_OBJ)
	$(file >$@.new,$(LOADER_CONF))
	$(INSTALL_NEW)

    # The ukify arguments, in a file so that editing them rebuilds the UKI (R16).
    UKIFY_ARGS := build --efi-arch=x64 --stub=$(BOOT_X64)/linuxx64.efi.stub \
        --linux=build/bzImage --initrd=build/initramfs.cpio \
        --cmdline=@$(BOOT_OBJ)/cmdline --os-release=@$(BOOT_OBJ)/os-release

    $(BOOT_OBJ)/ukify-args: FORCE | $(BOOT_OBJ)
	$(file >$@.new,$(UKIFY_ARGS))
	$(INSTALL_NEW)

    # The boot loader and the UKI stub come from the image, and their times
    # are those of the image layer they came from, which a switch of branch
    # can set back. So the build goes by their content: a file with their
    # hashes, installed only when it changed.
    $(BOOT_OBJ)/boot-tools: FORCE | $(BOOT_OBJ)
	$(file >$@.new,$(shell sha256sum $(BOOT_X64)/systemd-bootx64.efi $(BOOT_X64)/linuxx64.efi.stub))
	$(INSTALL_NEW)

    UKI_INPUTS := build/bzImage build/initramfs.cpio $(BOOT_OBJ)/cmdline \
        $(BOOT_OBJ)/os-release $(BOOT_OBJ)/ukify-args $(BOOT_OBJ)/boot-tools

    $(UKI): $(call stamped,$(UKI))
	$(NO_COMMAND)

    $(call stamped,$(UKI)): $(UKI_INPUTS) $(call missing,$(UKI))
	mkdir -p $(dir $@)
	ukify $(UKIFY_ARGS) --output=$(UKI).new \
		|| { rm -f $(UKI).new; exit 1; }
	$(call INSTALL_TO,$(UKI)) && touch $@

    # ── The disk image ────────────────────────────────────────────────────────
    # build/solibre.img is rebuilt only when the content of an input changed, so
    # the data that earlier boots wrote to it survives (R20). The manifest lists
    # the hash of every input and the disk-build-gpt-image.sh arguments; it is
    # rewritten only when it changes, and the disk depends on it. The UKI
    # depends on the stub and on the ukify arguments, so hashing it covers
    # both.
    DISK_IMG     := build/solibre.img
    ESP_FILE_MAP := $(BOOT_OBJ)/esp.map
    MANIFEST     := $(OBJ)/solibre-img.sha256

    # Each line maps a file on the build side to its place in the boot partition.
    define ESP_MAP :=
$(BOOT_X64)/systemd-bootx64.efi EFI/BOOT/BOOTX64.EFI
$(UKI) EFI/Linux/$(EDITION).efi
$(BOOT_OBJ)/loader.conf loader/loader.conf
    endef

    # The machine settings the image ships: the display's and its startup file
    # (R57). Each line of the
    # map names a file on the build side and its place in the main partition.
    DISPLAY_SETTINGS_FOLDER := $(subst {bundle},$(DISPLAY_BUNDLE),\
        $(SOLIBRE_PATH_LIBRARY_SETTINGS_MACHINE_BUNDLE_FMT))
    DISPLAY_SETTINGS_SOURCE := $(DISPLAY_SRC_DIR)/display.kdl
    STARTUP_SOURCE := $(DISPLAY_SRC_DIR)/startup.kdl
    MAIN_FILE_MAP := $(BOOT_OBJ)/main.map
    define MAIN_MAP :=
$(DISPLAY_SETTINGS_SOURCE) $(patsubst /%,%,$(DISPLAY_SETTINGS_FOLDER))/display.kdl
$(STARTUP_SOURCE) $(patsubst /%,%,$(DISPLAY_SETTINGS_FOLDER))/startup.kdl
    endef

    # The folders of the main partition and the place of the edition image in it,
    # relative to its root.
    MAIN_DIRS := $(patsubst /%,%, \
        $(SOLIBRE_PATH_APPLICATIONS) \
        $(SOLIBRE_PATH_COMPONENTS) \
        $(SOLIBRE_PATH_LIBRARY) \
        $(SOLIBRE_PATH_LIBRARY_SETTINGS) \
        $(SOLIBRE_PATH_LIBRARY_SETTINGS_MACHINE) \
        $(DISPLAY_SETTINGS_FOLDER) \
        $(SOLIBRE_PATH_SYSTEM) \
        $(SOLIBRE_PATH_SYSTEM_BOOT) \
        $(SOLIBRE_PATH_SYSTEM_CURRENT) \
        $(SOLIBRE_PATH_SYSTEM_EDITIONS) \
        $(SOLIBRE_PATH_USERS) \
        $(SOLIBRE_PATH_VIRTUAL) \
        $(SOLIBRE_PATH_VIRTUAL_DEVICES) \
        $(SOLIBRE_PATH_VIRTUAL_PROCESSES) \
        $(SOLIBRE_PATH_VIRTUAL_KERNEL) \
        $(SOLIBRE_PATH_VIRTUAL_RUNTIME) \
        $(SOLIBRE_PATH_VOLUMES))
    EDITION_FMT  := $(SOLIBRE_PATH_SYSTEM_EDITIONS_EDITION_ID_IMG_FMT)
    EDITION_DEST := $(patsubst /%,%,$(subst {edition-id},$(EDITION),$(EDITION_FMT)))
    MKDISK_ARGS  := $(DISK_IMG) $(BOOT_PARTNAME) $(MAIN_PARTNAME) \
        $(ESP_FILE_MAP) $(MAIN_FILE_MAP) $(EDITION_IMG) $(EDITION_DEST) \
        $(MAIN_DIRS)
    DISK_INPUTS := \
        build/bzImage \
        build/initramfs.cpio \
        $(EDITION_IMG) \
        $(BOOT_X64)/systemd-bootx64.efi \
        $(BOOT_X64)/linuxx64.efi.stub \
        $(BOOT_OBJ)/loader.conf \
        $(BOOT_OBJ)/os-release \
        $(BOOT_OBJ)/cmdline \
        config/paths.kdl \
        scripts/during-make/disk-build-gpt-image.sh \
        $(UKI) \
        $(ESP_FILE_MAP) \
        $(MAIN_FILE_MAP) \
        $(DISPLAY_SETTINGS_SOURCE) $(STARTUP_SOURCE)

    $(ESP_FILE_MAP): FORCE | $(BOOT_OBJ)
	$(file >$@.new,$(ESP_MAP))
	$(INSTALL_NEW)

    $(MAIN_FILE_MAP): FORCE | $(BOOT_OBJ)
	$(file >$@.new,$(MAIN_MAP))
	$(INSTALL_NEW)

    $(MANIFEST): $(call stamped,$(MANIFEST))
	$(NO_COMMAND)

    $(call stamped,$(MANIFEST)): $(DISK_INPUTS) $(BOOT_OBJ)/boot-tools $(PATHS_MK) Makefile \
        $(call missing,$(MANIFEST))
	mkdir -p $(dir $@)
	{ sha256sum $(DISK_INPUTS) && echo "$(MKDISK_ARGS)"; } >$(MANIFEST).new \
		|| { rm -f $(MANIFEST).new; exit 1; }
	$(call INSTALL_TO,$(MANIFEST)) && touch $@

    $(DISK_IMG): $(MANIFEST) | $(EDITION_IMG) $(UKI) $(ESP_FILE_MAP) $(MAIN_FILE_MAP)
	sh scripts/during-make/disk-build-gpt-image.sh $(MKDISK_ARGS)

    .PHONY: _compile
    _compile: build/bzImage build/initramfs.cpio $(DISK_IMG) $(IDENTITIES_H) _fonts \
        $(DIGESTS)/toolchain _libcxx _libraries _udev _gui-check _display _config \
        _prune-targets _prune-bundles
	$(mark_build_used)

    # The seed tree's recipe (two-instances R9, R10), run by the shared
    # instance on a commit's files, offline: everything `make build` and
    # `scripts/on-commit/gate.bash --all` build before they run a test, so a checkout seeded
    # from it builds nothing more. That is the build's own targets, the gate's
    # prerequisites (the native libraries, headers and generated sources that
    # `c++ lint`, `_compile-fail` and `_step-imports` make) and the gate's test
    # programs, in TEST_OBJ, which is build/obj/tests/gate for every checkout.
    # It prunes nothing: Instance prunes the seed trees.
    .PHONY: _seed
    _seed: _compile _libcxx-native _harfbuzz-native _unicode-native _headers \
        _protogen _compile-fail _step-imports _c-test-programs \
        | _prune-tests _references $(TEST_SUMS)

    .PHONY: FORCE
    FORCE:

endif
