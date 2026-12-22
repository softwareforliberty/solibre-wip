// What Files' tests share: a folder source over a map, a clock and a pin store
// that are set by hand.
#ifndef TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_
#define TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_

#include <cstddef>
#include <cstdint>
#include <optional>

#include <solibre/file-operations/ports.h>
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.file-chooser/tests/support/fakes.h"
#include "../core/fakes.h"
#include "browse/core/files_ports.h"

// The fakes keep what the tests read and set.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace solibre::files::testing {

using solibre::testing::Expect;

// The folder source, the pin store and the entries of the file-chooser
// library's test support, under the names Files' tests use.
using filechooser::testing::Document;
using filechooser::testing::FakeFolders;
using filechooser::testing::FakePins;
using filechooser::testing::Folder;
using filechooser::testing::kHome;
using filechooser::testing::Numbered;

/// The steady time a fake clock starts at, in milliseconds.
inline constexpr std::uint64_t kFirstSteadyMs = 1000;

/// A clock that is set by hand: the steady time in milliseconds and the time
/// of day in seconds.
class FakeClock final : public fileoperations::Clock {
 public:
  [[nodiscard]] std::uint64_t Steady() const override { return steady; }
  [[nodiscard]] std::int64_t Utc() const override { return utc; }

  std::uint64_t steady = kFirstSteadyMs;
  std::int64_t utc = 0;
};

/// A row selection held in a variable, as a list would hold it.
class FakeRowSelection final : public RowSelection {
 public:
  [[nodiscard]] std::optional<std::size_t> Selected() const override {
    return row;
  }
  void Select(std::optional<std::size_t> selected) override { row = selected; }
  void Reset(std::optional<std::size_t> selected) override {
    row = selected;
    ++resets;
  }

  std::optional<std::size_t> row;
  int resets = 0;
};

}  // namespace solibre::files::testing
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

#endif  // TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_
