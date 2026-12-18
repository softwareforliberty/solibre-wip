# Prints the build description of each C and C++ test program, for the audit's
# scope step (mutation-scope-narrow R1, R3). It follows the Makefile it
# describes, `make -f Makefile -f
# scripts/on-audit/mutation/describe-test-programs.mk`, so one text, the
# branch's, describes the base's Makefile and the branch's alike. Needs GNU
# Make 4.3 or later.
#
# When:    the audit's C mutation tests, before they run.
# How:     make -f, in the dev container.
# Started: scripts/on-audit/audit.bash.
#
# _print-build-descriptions prints, for each program of TEST_PROGRAMS, lines
#
#     program <program>
#     own <program> <text>        its sources, flags, compile and link commands
#     needs <program> <target>    each target under OBJ it is made from
#
# and for each target any program needs, once, the commands make would run to
# make it from nothing, and each file those commands write while expanding a
# recipe, which `make --dry-run` still does for a `$(file)`:
#
#     made <target> <command>
#     wrote <target> <path> <sha256>
#
# Every program also needs _written, whose lines are the files the dry runs
# left under OBJ that no recipe names as its own `.new` file, so a file the
# description can't attribute still counts, for every program.
#
# Run it with OBJ and TEST_OBJ under a folder of its own, in a step that sees
# the repository read-only with a /tmp of its own: a recipe's literal $(MAKE)
# line runs even in a dry run, so a real build it starts fails at its first
# write, which fails the description (the audit then takes up every program).
# Use make's -j: each target's dry run is a make of its own.

describe_main := $(firstword $(MAKEFILE_LIST))
describe_file := $(lastword $(MAKEFILE_LIST))

# What the Makefile must define for the description. Stopping here, naming the
# first missing one, means a description is never made with a part missing.
describe_names := \
    OBJ \
    PATHS_H \
    PATHS_MK \
    TEST_OBJ \
    TEST_PROGRAMS \
    UNIT_ORDER_DEPS \
    test_flags \
    test_kind \
    test_program_link \
    test_sources \
    test_subject \
    test_unit_command \
    unit_key \
    unit_prereqs \
    unit_source
describe_missing := $(strip $(foreach name,$(describe_names),\
    $(if $(filter undefined,$(origin $(name))),$(name))))
ifneq ($(describe_missing),)
    $(error the Makefile does not define $(firstword $(describe_missing)))
endif

# Where each target's dry run is kept until the lines are printed. Outside OBJ,
# so the files left under OBJ are the dry runs' alone.
DESCRIBE_OUT ?= $(OBJ).describe

# A program's unit: the key file of a source, and its name in the unit rule.
describe_stem = $(patsubst $(TEST_OBJ)/%.key,%,\
    $(call unit_key,$(call test_kind,$(1)),$(2)))
describe_unit = $(call test_unit_command,$(call test_kind,$(1)),\
    $(call unit_source,$(call describe_stem,$(1),$(2))),\
    $(call unit_key,$(call test_kind,$(1)),$(2)))

# Every target under OBJ a program is made from, outside TEST_OBJ, whose
# flags and link files its own lines hold, and the reference images every
# program's run reads.
describe_prereqs = $(foreach s,$(call test_sources,$(1)),\
    $(call unit_prereqs,$(call describe_stem,$(1),$(s)))) \
    $(UNIT_ORDER_DEPS) $(PATHS_H) $(call test_sources,$(1))
describe_needs = $(sort $(filter $(OBJ)/%,\
    $(filter-out $(TEST_OBJ)/%,$(call describe_prereqs,$(1))))) _references

describe_program = $(info program $(1))\
    $(info own $(1) sources $(call test_sources,$(1)))\
    $(info own $(1) subject $(call test_subject,$(1)))\
    $(info own $(1) flags $(call test_flags,$(call test_kind,$(1))))\
    $(foreach s,$(call test_sources,$(1)),\
    $(info own $(1) unit $(call describe_unit,$(1),$(s))))\
    $(info own $(1) link $(call test_program_link,$(1)))\
    $(foreach t,$(call describe_needs,$(1)) _written,\
    $(info needs $(1) $(t)))

describe_targets := $(sort $(foreach p,$(TEST_PROGRAMS),\
    $(call describe_needs,$(p))))
describe_name = $(DESCRIBE_OUT)/$(subst /,@,$(1))
describe_outs := $(foreach t,$(describe_targets),$(call describe_name,$(t)))
describe_first := $(call describe_name,$(PATHS_H))

# The lines of one target: its dry run's commands, each with a prefix, and the
# files its commands name as written, `<path>.new`, with their digests. Each
# shell line stops the recipe when a command in it fails.
describe_made = sed -e '/^[[:space:]]*$$/d' -e 's|^|made $(1) |' \
    '$(call describe_name,$(1))'; \
    grep -o "$(OBJ)/[^[:space:];&|\"']*[.]new" '$(call describe_name,$(1))' \
    | sort -u | while read -r path; do \
    digest=-; if [ -f "$$path" ]; then \
    digest="$$(sha256sum "$$path" | cut -d' ' -f1)"; fi; \
    printf 'wrote %s %s %s\n' '$(1)' "$$path" "$$digest"; done;

DESCRIBE_TARGET ?=
.PHONY: _describe-target
_describe-target: $(DESCRIBE_TARGET)

# The folders a recipe writes into come from the recipes of order-only
# prerequisites, which a dry run doesn't run, so they are made first from
# `-p`'s list of the targets.
.PHONY: _describe-folders
_describe-folders:
	mkdir -p $(DESCRIBE_OUT)
	$(MAKE) --no-print-directory -p -q -f $(describe_main) -f $(describe_file) \
		_describe-target 2>/dev/null | sed -n 's|^\($(OBJ)/[^ :]*\)/[^/ :]*:.*|\1|p' \
		| sort -u | while read -r folder; do mkdir -p "$$folder"; done; :

# The dry run of a target, always made again: an earlier run's file, such as
# the other side's, never stands in. The first, paths.h, is made alone and
# remakes paths.mk, which every other dry run includes and so leaves alone
# (-o).
$(describe_outs): | _describe-folders
$(filter-out $(describe_first),$(describe_outs)): | $(describe_first)
$(filter-out $(describe_first),$(describe_outs)): describe_old := -o $(PATHS_MK)
.PHONY: _describe-always
_describe-always:

$(describe_outs): $(DESCRIBE_OUT)/%: _describe-always
	$(MAKE) --no-print-directory -n -B $(describe_old) -f $(describe_main) \
		-f $(describe_file) _describe-target 'DESCRIBE_TARGET=$(subst @,/,$*)' >$@

.PHONY: _print-build-descriptions
_print-build-descriptions: $(describe_outs)
	@$(foreach p,$(TEST_PROGRAMS),$(call describe_program,$(p)))
	@$(foreach t,$(describe_targets),$(call describe_made,$(t)))
	@find $(OBJ) -type f ! -name '*.new' | sort | while read -r path; do \
		printf 'wrote _written %s %s\n' "$$path" \
		"$$(sha256sum "$$path" | cut -d' ' -f1)"; done
