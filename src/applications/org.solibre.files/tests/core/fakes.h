// Fakes of Files' own ports for the pure layer's tests (files-app R33, R34):
// the stores of the pinned folders and the windows.
#ifndef SOLIBRE_FILES_TESTS_CORE_FAKES_H_
#define SOLIBRE_FILES_TESTS_CORE_FAKES_H_

#include <algorithm>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/file-operations/path_text.h>

#include "../../../../libraries/org.solibre.file-chooser/tests/support/fakes.h"
#include "core/system_ports.h"

namespace solibre::files::fakes {

// jscpd:ignore-start (fakes of ports that differ in what they keep)
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// Plain values that a test sets and reads.

/// The pin store that answers as the service does, which Files' pure layer's
/// tests use.
using PinStore = filechooser::testing::FakePins;

/// A window store in memory.
class WindowStore final : public files::WindowStore {
 public:
  std::vector<WindowRecord> Load() override { return records; }
  void Store(std::vector<WindowRecord> stored) override {
    records = std::move(stored);
    ++stores;
  }

  std::vector<WindowRecord> records;
  int stores = 0;
};

// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// jscpd:ignore-end

}  // namespace solibre::files::fakes

#endif  // SOLIBRE_FILES_TESTS_CORE_FAKES_H_
