// Covers: toolkit-parts R6, R9
//
// The folder list's selection: held by the toolkit's list while it is
// attached, and held for the next list between a new arrangement and the list
// built for it.
#include <solibre/file-chooser/list_selection.h>

#include <cstddef>
#include <cstdint>
#include <optional>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "solibre/toolkit/list.h"

namespace {

using solibre::filechooser::ListSelection;
using solibre::testing::Expect;
using Row = std::optional<std::size_t>;

constexpr int kRows = 5;

// Covers: toolkit-parts R9: with a list attached, the list holds the selection,
// so a row the list's keys selected is the one read, and a row set is the one
// the list has.
void TestAnAttachedListHoldsTheSelection() {
  solibre::toolkit::List list;
  Expect(list.SetRowCount(kRows).has_value());
  ListSelection selection;
  selection.Attach(list);

  selection.Select(2);
  Expect(list.Selected() == std::optional<std::uint32_t>(2));
  Expect(list.SetSelected(4).has_value());
  Expect(selection.Selected() == Row(4));
  selection.Select(std::nullopt);
  Expect(!list.Selected());
}

// Covers: toolkit-parts R9: a reset drops the old list, holds the new row and
// gives it to the list attached next.
void TestAResetHoldsTheRowForTheNextList() {
  solibre::toolkit::List old_list;
  Expect(old_list.SetRowCount(kRows).has_value());
  ListSelection selection;
  selection.Attach(old_list);
  selection.Select(1);

  selection.Reset(3);

  Expect(selection.Selected() == Row(3));
  Expect(old_list.Selected() == std::optional<std::uint32_t>(1));
  solibre::toolkit::List next;
  Expect(next.SetRowCount(kRows).has_value());
  selection.Attach(next);
  Expect(next.Selected() == std::optional<std::uint32_t>(3));
  Expect(selection.Selected() == Row(3));
}

// Covers: toolkit-parts R9: a detached selection keeps what its list held.
void TestADetachedSelectionKeepsTheRowTheListHeld() {
  solibre::toolkit::List list;
  Expect(list.SetRowCount(kRows).has_value());
  ListSelection selection;
  selection.Attach(list);
  Expect(list.SetSelected(2).has_value());

  selection.Detach();

  Expect(selection.Selected() == Row(2));
  selection.Select(4);
  Expect(selection.Selected() == Row(4));
  Expect(list.Selected() == std::optional<std::uint32_t>(2));
}

}  // namespace

int main() {
  TestAnAttachedListHoldsTheSelection();
  TestAResetHoldsTheRowForTheNextList();
  TestADetachedSelectionKeepsTheRowTheListHeld();
  return check_status();
}
