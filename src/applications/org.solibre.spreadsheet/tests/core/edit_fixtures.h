// Shared by the edit flow's and the session's tests: a sink that writes what
// it was asked as lines of text, and a commit it can be told to refuse.
#ifndef SOLIBRE_SPREADSHEET_TESTS_CORE_EDIT_FIXTURES_H_
#define SOLIBRE_SPREADSHEET_TESTS_CORE_EDIT_FIXTURES_H_

#include <string>
#include <string_view>

#include "core/address.h"
#include "core/edit_flow.h"

// Test fixtures: plain helpers over the heap, named as the standard ones are.
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,misc-non-private-member-variables-in-classes,readability-identifier-naming,modernize-use-nodiscard,bugprone-unchecked-optional-access,google-runtime-int)
namespace solibre::spreadsheet::testing {

class LoggingSink final : public EditSink {
 public:
  bool Commit(Address cell, std::string_view text) override {
    log += "commit " + AddressText(cell) + " [" + std::string(text) + "]\n";
    return holds;
  }
  void ShowAgain(Address cell) override {
    log += "again " + AddressText(cell) + "\n";
  }
  void Select(Address cell) override {
    log += "select " + AddressText(cell) + "\n";
  }
  void OpenEdit(EditIn in, std::string_view text) override {
    log += std::string(in == EditIn::kFormulaBar ? "open bar [" : "open [") +
           std::string(text) + "]\n";
  }
  void EndEdit() override { log += "end\n"; }
  void Settled(bool ok) override { log += ok ? "settled\n" : "unsettled\n"; }
  void RequestPost() override { log += "post\n"; }

  /// The log so far, cleared.
  std::string Take() {
    std::string taken = std::move(log);
    log.clear();
    return taken;
  }

  bool holds = true;
  std::string log;
};

}  // namespace solibre::spreadsheet::testing
// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,misc-non-private-member-variables-in-classes,readability-identifier-naming,modernize-use-nodiscard,bugprone-unchecked-optional-access,google-runtime-int)

#endif  // SOLIBRE_SPREADSHEET_TESTS_CORE_EDIT_FIXTURES_H_
