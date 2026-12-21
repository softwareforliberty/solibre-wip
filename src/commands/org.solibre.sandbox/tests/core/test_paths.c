/* Covers: seat-helper-split R36, Q1; pinned-folders R51 */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>

#include "../../core/paths.h"
#include "../../../../../tests/support/check.h"

/* Landlock's filesystem rights by bit. */
#define EXECUTE (1ULL << 0)
#define WRITE_FILE (1ULL << 1)
#define READ_FILE (1ULL << 2)
#define READ_DIR (1ULL << 3)
#define REMOVE_DIR (1ULL << 4)
#define REMOVE_FILE (1ULL << 5)
#define MAKE_ALL (0x7fULL << 6)
#define REFER (1ULL << 13)
#define TRUNCATE (1ULL << 14)
#define IOCTL_DEV (1ULL << 15)
#define RESOLVE_UNIX (1ULL << 16)
#define THROUGH_ABI_8                                               \
	(EXECUTE | WRITE_FILE | READ_FILE | READ_DIR | REMOVE_DIR | \
	 REMOVE_FILE | MAKE_ALL | REFER | TRUNCATE | IOCTL_DEV)

static uint64_t handled(int abi)
{
	uint64_t mask = 0xdeadbeefULL;

	CHECK(sandbox_paths_handled(abi, &mask) == 0);
	return mask;
}

static void handled_set_follows_the_abi(void)
{
	for (int abi = 5; abi <= 8; abi++)
		CHECK(handled(abi) == THROUGH_ABI_8);
	for (int abi = 9; abi <= 11; abi++)
		CHECK(handled(abi) == (THROUGH_ABI_8 | RESOLVE_UNIX));
}

static void an_abi_below_5_is_not_supported(void)
{
	uint64_t mask = 0xdeadbeefULL;

	for (int abi = -1; abi <= 4; abi++) {
		CHECK(sandbox_paths_handled(abi, &mask) == -EOPNOTSUPP);
		CHECK(mask == 0xdeadbeefULL);
	}
}

static void rights_map_to_landlock(void)
{
	CHECK(sandbox_paths_access(SANDBOX_PATH_READ, false) == READ_FILE);
	CHECK(sandbox_paths_access(SANDBOX_PATH_READ, true) ==
	      (READ_FILE | READ_DIR));
	CHECK(sandbox_paths_access(SANDBOX_PATH_WRITE, false) == WRITE_FILE);
	CHECK(sandbox_paths_access(SANDBOX_PATH_WRITE, true) == WRITE_FILE);
	CHECK(sandbox_paths_access(SANDBOX_PATH_DEVICE, false) == IOCTL_DEV);
	CHECK(sandbox_paths_access(SANDBOX_PATH_DEVICE, true) == IOCTL_DEV);
	CHECK(sandbox_paths_access(SANDBOX_PATH_REMOVE, true) == REMOVE_FILE);
	CHECK(sandbox_paths_access(SANDBOX_PATH_READ | SANDBOX_PATH_WRITE |
					   SANDBOX_PATH_DEVICE |
					   SANDBOX_PATH_REMOVE,
				   1) ==
	      (READ_FILE | READ_DIR | WRITE_FILE | IOCTL_DEV | REMOVE_FILE));
	CHECK(sandbox_paths_access(0, true) == 0);
}

static void the_connect_right_maps_to_resolving_a_unix_socket(void)
{
	CHECK(SANDBOX_PATH_CONNECT == 0x10U);
	CHECK(sandbox_paths_access(SANDBOX_PATH_CONNECT, false) ==
	      RESOLVE_UNIX);
	CHECK(sandbox_paths_access(SANDBOX_PATH_CONNECT, true) == RESOLVE_UNIX);
	CHECK(sandbox_paths_access(SANDBOX_PATH_CONNECT | SANDBOX_PATH_READ,
				   true) ==
	      (RESOLVE_UNIX | READ_FILE | READ_DIR));
}

static void a_ruleset_that_does_not_handle_the_right_drops_it(void)
{
	const unsigned int both = SANDBOX_PATH_CONNECT | SANDBOX_PATH_READ;

	CHECK(sandbox_paths_grant(SANDBOX_PATH_CONNECT, true, handled(8)) == 0);
	CHECK(sandbox_paths_grant(SANDBOX_PATH_CONNECT, false, handled(8)) ==
	      0);
	CHECK(sandbox_paths_grant(SANDBOX_PATH_CONNECT, true, handled(9)) ==
	      RESOLVE_UNIX);
	CHECK(sandbox_paths_grant(both, true, handled(8)) ==
	      (READ_FILE | READ_DIR));
	CHECK(sandbox_paths_grant(both, true, handled(11)) ==
	      (RESOLVE_UNIX | READ_FILE | READ_DIR));
}

static void every_mapped_right_is_handled(void)
{
	uint64_t all = SANDBOX_PATH_READ | SANDBOX_PATH_WRITE |
		       SANDBOX_PATH_DEVICE | SANDBOX_PATH_REMOVE |
		       SANDBOX_PATH_CONNECT;

	CHECK((sandbox_paths_access((unsigned int)all, true) & ~handled(9)) ==
	      0);
}

static void a_good_list_passes(void)
{
	struct sandbox_path_rule rules[SANDBOX_MAX_PATH_RULES];
	bool is_dir[SANDBOX_MAX_PATH_RULES];

	for (size_t i = 0; i < SANDBOX_MAX_PATH_RULES; i++) {
		rules[i].fd = 3;
		rules[i].rights = SANDBOX_PATH_READ;
		is_dir[i] = false;
	}
	CHECK(sandbox_paths_check(rules, SANDBOX_MAX_PATH_RULES, is_dir) == 0);
	CHECK(sandbox_paths_check(NULL, 0, NULL) == 0);
	CHECK(sandbox_paths_check(rules, 0, is_dir) == 0);
}

static void a_folder_may_hold_every_right(void)
{
	struct sandbox_path_rule rule = { 3, SANDBOX_PATH_READ |
						     SANDBOX_PATH_WRITE |
						     SANDBOX_PATH_DEVICE |
						     SANDBOX_PATH_REMOVE |
						     SANDBOX_PATH_CONNECT };
	bool folder = true;

	CHECK(sandbox_paths_check(&rule, 1, &folder) == 0);
}

static void a_file_or_a_folder_may_hold_the_connect_right(void)
{
	struct sandbox_path_rule rule = { 3, SANDBOX_PATH_CONNECT };
	bool file = false, folder = true;

	CHECK(sandbox_paths_check(&rule, 1, &file) == 0);
	CHECK(sandbox_paths_check(&rule, 1, &folder) == 0);
}

static void a_list_is_taken_when_it_fits_and_has_its_pointer(void)
{
	struct sandbox_path_rule rule = { 3, SANDBOX_PATH_READ };

	CHECK(sandbox_paths_args_ok(NULL, 0));
	CHECK(sandbox_paths_args_ok(&rule, 1));
	CHECK(sandbox_paths_args_ok(&rule, SANDBOX_MAX_PATH_RULES));
	CHECK(!sandbox_paths_args_ok(NULL, 1));
	CHECK(!sandbox_paths_args_ok(&rule, SANDBOX_MAX_PATH_RULES + 1));
}

static void a_null_list_with_a_count_is_refused(void)
{
	bool folder = true;

	CHECK(sandbox_paths_check(NULL, 1, &folder) == -EINVAL);
}

static void too_many_rules_are_refused(void)
{
	struct sandbox_path_rule rules[SANDBOX_MAX_PATH_RULES + 1];
	bool is_dir[SANDBOX_MAX_PATH_RULES + 1];

	for (size_t i = 0; i <= SANDBOX_MAX_PATH_RULES; i++) {
		rules[i].fd = 3;
		rules[i].rights = SANDBOX_PATH_READ;
		is_dir[i] = true;
	}
	CHECK(sandbox_paths_check(rules, SANDBOX_MAX_PATH_RULES + 1, is_dir) ==
	      -EINVAL);
}

static void rights_of_none_or_an_unknown_bit_are_refused(void)
{
	bool folder = true;
	struct sandbox_path_rule none = { 3, 0 };
	struct sandbox_path_rule unknown = { 3, 0x20u };
	struct sandbox_path_rule high = { 3, 0x80000000u };
	struct sandbox_path_rule mixed = { 3, SANDBOX_PATH_READ | 0x20u };

	CHECK(sandbox_paths_check(&none, 1, &folder) == -EINVAL);
	CHECK(sandbox_paths_check(&unknown, 1, &folder) == -EINVAL);
	CHECK(sandbox_paths_check(&high, 1, &folder) == -EINVAL);
	CHECK(sandbox_paths_check(&mixed, 1, &folder) == -EINVAL);
}

static void removal_is_for_a_folder_alone(void)
{
	struct sandbox_path_rule remove = { 3, SANDBOX_PATH_REMOVE };
	struct sandbox_path_rule mixed = { 3, SANDBOX_PATH_READ |
						      SANDBOX_PATH_REMOVE };
	bool file = false, folder = true;

	CHECK(sandbox_paths_check(&remove, 1, &file) == -EINVAL);
	CHECK(sandbox_paths_check(&mixed, 1, &file) == -EINVAL);
	CHECK(sandbox_paths_check(&remove, 1, &folder) == 0);
}

static void a_later_bad_rule_is_found(void)
{
	struct sandbox_path_rule rules[3] = { { 3, SANDBOX_PATH_READ },
					      { 4, SANDBOX_PATH_WRITE },
					      { 5, SANDBOX_PATH_REMOVE } };
	bool is_dir[3] = { true, true, false };

	CHECK(sandbox_paths_check(rules, 3, is_dir) == -EINVAL);
	is_dir[2] = true;
	CHECK(sandbox_paths_check(rules, 3, is_dir) == 0);
}

int main(void)
{
	handled_set_follows_the_abi();
	an_abi_below_5_is_not_supported();
	rights_map_to_landlock();
	the_connect_right_maps_to_resolving_a_unix_socket();
	a_ruleset_that_does_not_handle_the_right_drops_it();
	every_mapped_right_is_handled();
	a_good_list_passes();
	a_folder_may_hold_every_right();
	a_file_or_a_folder_may_hold_the_connect_right();
	a_list_is_taken_when_it_fits_and_has_its_pointer();
	a_null_list_with_a_count_is_refused();
	too_many_rules_are_refused();
	rights_of_none_or_an_unknown_bit_are_refused();
	removal_is_for_a_folder_alone();
	a_later_bad_rule_is_found();
	return check_status();
}
