// The service core's ports as fakes that record what they are given.
#ifndef SOLIBRE_PINNED_PLACES_TESTS_SERVICE_CORE_FAKES_H_
#define SOLIBRE_PINNED_PLACES_TESTS_SERVICE_CORE_FAKES_H_

#include <string>
#include <string_view>
#include <vector>

#include "core/pin_list.h"
#include "service/core/ports.h"

namespace solibre::pinned_places::testing {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A log that keeps its lines.
class FakeLog final : public service::Log {
 public:
  void Line(std::string_view text) override { lines.emplace_back(text); }

  std::vector<std::string> lines;
};

/// A store that keeps each list it was given.
class FakeStore final : public service::ListStore {
 public:
  void Store(const List &list) override { stored.push_back(list); }

  std::vector<List> stored;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::pinned_places::testing

#endif  // SOLIBRE_PINNED_PLACES_TESTS_SERVICE_CORE_FAKES_H_
