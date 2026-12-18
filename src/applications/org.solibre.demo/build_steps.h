// The steps the demo's windows build with: the first failure of several
// results, and an added child with the pointer the parent now owns.
#ifndef SRC_APPLICATIONS_ORG_SOLIBRE_DEMO_BUILD_STEPS_H_
#define SRC_APPLICATIONS_ORG_SOLIBRE_DEMO_BUILD_STEPS_H_

#include <expected>
#include <initializer_list>
#include <memory>
#include <utility>

#include <solibre/toolkit/error.h>

namespace solibre::demo::build {

template <typename T>
using Result = std::expected<T, toolkit::Error>;

/// The first step that failed, or success.
inline Result<void> All(std::initializer_list<Result<void>> steps) {
  for (const Result<void> &step : steps) {
    if (!step) {
      return step;
    }
  }
  return {};
}

/// The outcome of a step whose value the caller leaves with its parent.
template <typename T>
Result<void> Succeeded(const Result<T> &step) {
  if (!step) {
    return std::unexpected(step.error());
  }
  return {};
}

/// The error of the first of the results that failed.
template <typename... Results>
toolkit::Error FirstError(const Results &...results) {
  toolkit::Error first = toolkit::Error::kOutOfRange;
  [[maybe_unused]] const bool failed =
      ((results ? false : (first = results.error(), true)) || ...);
  return first;
}

/// A pointer to the child `parent` now owns, or the rule that was broken.
template <typename Parent, typename Child>
Result<Child *> AddTo(Parent &parent, std::unique_ptr<Child> child) {
  auto added = parent.Add(std::move(child));
  if (!added) {
    return std::unexpected(added.error());
  }
  return &added->get();
}

}  // namespace solibre::demo::build

#endif  // SRC_APPLICATIONS_ORG_SOLIBRE_DEMO_BUILD_STEPS_H_
