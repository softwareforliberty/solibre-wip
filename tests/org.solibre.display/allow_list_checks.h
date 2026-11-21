// What the tests of a sandboxed binary's allow-list check alike: a call that
// the list allows or the binary forbids, the limits the sandbox sets on a
// list, and the one rule a call's arguments are limited by. Each binary has
// its own list and passes it in.
#ifndef SOLIBRE_DISPLAY_TESTS_ALLOW_LIST_CHECKS_H_
#define SOLIBRE_DISPLAY_TESTS_ALLOW_LIST_CHECKS_H_

#include <sandbox.h>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <set>
#include <type_traits>

#include "../support/cxx/expect.h"

// The numbers are the kernel's limits on a call's number and errno, and the
// rule's pointer arithmetic reads its listed values.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-pro-bounds-pointer-arithmetic)
namespace solibre::display::testing {

/// Whether `list` allows `call` with no errno.
template <typename List>
bool Allows(const List &list, int call) {
  return std::ranges::any_of(list, [call](const sandbox_rule &rule) {
    return rule.syscall == call && rule.err == 0;
  });
}

/// Whether `forbidden` names `call`.
template <typename Forbidden>
bool Forbids(const Forbidden &forbidden, int call) {
  return std::ranges::find(forbidden, call) != std::ranges::end(forbidden);
}

/// Expects that `forbidden` is not empty and that no call in it is in `list`
/// at all, with any errno.
template <typename List, typename Forbidden>
void ExpectNoForbiddenCallIsInTheList(const List &list,
                                      const Forbidden &forbidden) {
  solibre::testing::Expect(!std::ranges::empty(forbidden));
  for (const int call : forbidden) {
    solibre::testing::Expect(!std::ranges::any_of(
        list,
        [call](const sandbox_rule &rule) { return rule.syscall == call; }));
  }
}

/// Expects that `list` holds each call once, within the sandbox's limits.
template <typename List>
void ExpectEachCallOnceWithinTheSandboxsLimits(const List &list) {
  solibre::testing::Expect(!std::ranges::empty(list));
  solibre::testing::Expect(std::ranges::size(list) <= SANDBOX_MAX_RULES);
  std::set<int> seen;
  for (const sandbox_rule &rule : list) {
    solibre::testing::Expect(rule.syscall >= 0 && rule.syscall <= 4095);
    solibre::testing::Expect(rule.err == 0 ||
                             (rule.err >= 1 && rule.err <= 4095));
    solibre::testing::Expect(seen.insert(rule.syscall).second);
  }
}

/// Expects that each argument rule is within the sandbox's limits and its call
/// is allowed by `list`, once.
template <typename Rules, typename List>
void ExpectEachArgumentRuleIsWithinTheLimitsAndItsCallIsAllowed(
    const Rules &rules, const List &list) {
  solibre::testing::Expect(std::ranges::size(rules) <= SANDBOX_MAX_ARG_RULES);
  std::set<int> seen;
  for (const sandbox_arg_rule &rule : rules) {
    solibre::testing::Expect(rule.arg < SANDBOX_MAX_ARGS);
    solibre::testing::Expect(rule.count >= 1 &&
                             rule.count <= SANDBOX_MAX_ARG_VALUES);
    solibre::testing::Expect(rule.values != nullptr);
    solibre::testing::Expect(Allows(list, rule.syscall));
    solibre::testing::Expect(seen.insert(rule.syscall).second);
  }
}

/// Expects that `rules` is one rule, for `call`, on argument `arg` with
/// `count` values, and gives the values.
template <typename Rules>
auto OnlyRuleValues(const Rules &rules, int call, unsigned arg,
                    unsigned count) {
  solibre::testing::Expect(std::ranges::size(rules) == 1);
  const sandbox_arg_rule &rule = *std::ranges::begin(rules);
  solibre::testing::Expect(rule.syscall == call);
  solibre::testing::Expect(rule.arg == arg);
  solibre::testing::Expect(rule.count == count);
  return std::set<std::remove_cvref_t<decltype(rule.values[0])>>(
      rule.values, rule.values + rule.count);
}

}  // namespace solibre::display::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-pro-bounds-pointer-arithmetic)

#endif  // SOLIBRE_DISPLAY_TESTS_ALLOW_LIST_CHECKS_H_
