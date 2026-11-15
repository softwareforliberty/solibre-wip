// A check for the tests of the core's system calls: a result that failed with
// one errno.
#ifndef SOLIBRE_TESTS_SUPPORT_FAILED_WITH_H_
#define SOLIBRE_TESTS_SUPPORT_FAILED_WITH_H_

#include <expected>

namespace solibre::testing {

/// Whether `result` holds the error `error`.
template <typename Value>
bool FailedWith(const std::expected<Value, int> &result, int error) {
  return !result.has_value() && result.error() == error;
}

}  // namespace solibre::testing

#endif  // SOLIBRE_TESTS_SUPPORT_FAILED_WITH_H_
