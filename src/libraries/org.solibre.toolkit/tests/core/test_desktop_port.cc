// Covers: desktop R51, text-editor R14, system-settings R15, toolkit-parts R51
//
// The desktop's requests: each queued as its message, in order, checked
// against the worker's bounds and the transaction's room before anything is
// queued, and taken once by `Flush`.
#include "core/desktop_port.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/ports.h"
#include "core/window_model.h"
#include "protocol/app.h"
#include "scene/limits.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/types.h"

// The numbers are places in dock order, item ids and window ids.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each file names the symbols it uses)
namespace app = solibre::display::protocol::app;
namespace scene = solibre::display::scene;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::Variant;
using solibre::toolkit::detail::DesktopPort;
using solibre::toolkit::detail::Outbound;
using solibre::toolkit::detail::PendingChanges;
using solibre::toolkit::testing::As;
using solibre::toolkit::testing::Is;
// jscpd:ignore-end

// Whether `result` is a failure with `error`.
bool Gives(const std::expected<void, Error> &result, Error error) {
  return !result.has_value() && result.error() == error;
}

constexpr std::size_t kLastApp = 15;
constexpr std::uint32_t kLastItem = 2147483647;

void TestEachRequestIsQueuedAsItsMessageInOrder() {
  PendingChanges pending;
  DesktopPort port(pending);
  Expect(port.Activate(3).has_value());
  Expect(port.QuitApp(4).has_value());
  Expect(port.OpenSettings(5).has_value());
  Expect(port.Pick(6, 70).has_value());
  Expect(port.RaiseWindow(8).has_value());
  Expect(port.OpenAbout(9).has_value());

  const std::vector<Outbound> sent = port.Flush();
  Expect(sent.size() == 6);
  Expect(sent.size() == 6 && Is<app::Activate>(sent.at(0)) &&
         As<app::Activate>(sent.at(0)).app == 3);
  Expect(sent.size() == 6 && Is<app::QuitApp>(sent.at(1)) &&
         As<app::QuitApp>(sent.at(1)).app == 4);
  Expect(sent.size() == 6 && Is<app::OpenSettings>(sent.at(2)) &&
         As<app::OpenSettings>(sent.at(2)).app == 5);
  Expect(sent.size() == 6 && Is<app::Pick>(sent.at(3)) &&
         As<app::Pick>(sent.at(3)).app == 6 &&
         As<app::Pick>(sent.at(3)).item == 70);
  Expect(sent.size() == 6 && Is<app::RaiseWindow>(sent.at(4)) &&
         As<app::RaiseWindow>(sent.at(4)).window == 8);
  Expect(sent.size() == 6 && Is<app::OpenAbout>(sent.at(5)) &&
         As<app::OpenAbout>(sent.at(5)).app == 9);
}

void TestFlushTakesTheRequests() {
  PendingChanges pending;
  DesktopPort port(pending);
  Expect(port.Activate(0).has_value());
  Expect(port.Flush().size() == 1);
  Expect(port.Flush().empty());
}

void TestEachRequestCountsInTheTransaction() {
  PendingChanges pending;
  DesktopPort port(pending);
  Expect(port.Activate(0).has_value());
  Expect(port.Pick(0, 1).has_value());
  Expect(pending.Count() == 2);
}

void TestAPlaceOrItemOrWindowOutsideTheBoundsGivesOutOfRange() {
  PendingChanges pending;
  DesktopPort port(pending);
  Expect(port.Activate(kLastApp).has_value());
  Expect(Gives(port.Activate(kLastApp + 1), Error::kOutOfRange));
  Expect(Gives(port.QuitApp(kLastApp + 1), Error::kOutOfRange));
  Expect(Gives(port.OpenSettings(kLastApp + 1), Error::kOutOfRange));
  Expect(Gives(port.OpenAbout(kLastApp + 1), Error::kOutOfRange));
  Expect(Gives(port.Pick(kLastApp + 1, 1), Error::kOutOfRange));
  Expect(Gives(port.Pick(0, 0), Error::kOutOfRange));
  Expect(Gives(port.Pick(0, kLastItem + 1), Error::kOutOfRange));
  Expect(port.Pick(0, kLastItem).has_value());
  Expect(Gives(port.RaiseWindow(0), Error::kOutOfRange));
  Expect(Gives(port.RaiseWindow(kLastItem + 1), Error::kOutOfRange));
  Expect(port.RaiseWindow(kLastItem).has_value());
  // Only the three that were in range were queued and counted.
  Expect(port.Flush().size() == 3);
  Expect(pending.Count() == 3);
}

void TestAFullTransactionRefusesTheRequestAndQueuesNothing() {
  PendingChanges pending;
  DesktopPort port(pending);
  pending.Add(scene::kMaxChanges - 1);
  Expect(port.Activate(0).has_value());
  Expect(Gives(port.Activate(1), Error::kTooManyChanges));
  Expect(Gives(port.RaiseWindow(1), Error::kTooManyChanges));
  Expect(port.Flush().size() == 1);
  Expect(pending.Count() == scene::kMaxChanges);
}

void TestAnAbsolutePathIsQueuedAsAnOpenDocument() {
  PendingChanges pending;
  DesktopPort port(pending);

  Expect(port.OpenDocument("/home/user/notes.txt").has_value());
  Expect(port.OpenDocument("/" + std::string(4094, 'x')).has_value());

  const std::vector<Outbound> sent = port.Flush();
  Expect(sent.size() == 2);
  Expect(sent.size() == 2 && Is<app::OpenDocument>(sent.at(0)) &&
         As<app::OpenDocument>(sent.at(0)).path == "/home/user/notes.txt");
  Expect(pending.Count() == 2);
}

void TestAPathR14RefusesIsPathInvalidAndQueuesNothing() {
  PendingChanges pending;
  DesktopPort port(pending);

  Expect(Gives(port.OpenDocument(""), Error::kPathInvalid));
  Expect(Gives(port.OpenDocument("relative/path"), Error::kPathInvalid));
  Expect(Gives(port.OpenDocument("/" + std::string(4095, 'x')),
               Error::kPathInvalid));

  Expect(port.Flush().empty());
  Expect(pending.Count() == 0);
}

void TestAnOpenDocumentInAFullTransactionIsRefused() {
  PendingChanges pending;
  DesktopPort port(pending);
  pending.Add(scene::kMaxChanges);

  Expect(Gives(port.OpenDocument("/a"), Error::kTooManyChanges));
  Expect(port.Flush().empty());
}

void TestASetVariantIsQueuedAsItsMessageAndCounts() {
  PendingChanges pending;
  DesktopPort port(pending);
  Expect(port.SetVariant(Variant::kDark).has_value());
  Expect(port.SetVariant(Variant::kLight).has_value());
  Expect(pending.Count() == 2);

  const std::vector<Outbound> sent = port.Flush();
  Expect(sent.size() == 2 && Is<app::SetVariant>(sent.at(0)) &&
         As<app::SetVariant>(sent.at(0)).variant == app::ThemeVariant::kDark);
  Expect(sent.size() == 2 && Is<app::SetVariant>(sent.at(1)) &&
         As<app::SetVariant>(sent.at(1)).variant == app::ThemeVariant::kLight);
}

void TestASetVariantInAFullTransactionIsRefused() {
  PendingChanges pending;
  DesktopPort port(pending);
  pending.Add(scene::kMaxChanges);

  Expect(Gives(port.SetVariant(Variant::kDark), Error::kTooManyChanges));
  Expect(port.Flush().empty());
}

// Covers: toolkit-parts R51: a field's step undone or redone, and its typing
// run ended, are requests in order that count in the transaction.
void TestATextUndoAndABreakAreQueuedAsTheirMessages() {
  PendingChanges pending;
  DesktopPort port(pending);
  Expect(port.UndoText(2, 3, 7, false).has_value());
  Expect(port.UndoText(2, 3, 7, true).has_value());
  Expect(port.TextBreak(4, 0, 9).has_value());
  Expect(pending.Count() == 3);

  const std::vector<Outbound> sent = port.Flush();
  Expect(sent.size() == 3);
  Expect(sent.size() == 3 && Is<app::UndoText>(sent.at(0)) &&
         As<app::UndoText>(sent.at(0)).window == 2 &&
         As<app::UndoText>(sent.at(0)).node == 3 &&
         As<app::UndoText>(sent.at(0)).serial == 7 &&
         !As<app::UndoText>(sent.at(0)).redo);
  Expect(sent.size() == 3 && Is<app::UndoText>(sent.at(1)) &&
         As<app::UndoText>(sent.at(1)).redo);
  Expect(sent.size() == 3 && Is<app::TextBreak>(sent.at(2)) &&
         As<app::TextBreak>(sent.at(2)).window == 4 &&
         As<app::TextBreak>(sent.at(2)).node == 0 &&
         As<app::TextBreak>(sent.at(2)).serial == 9);
}

void TestATextRequestOutsideTheBoundsOrInAFullTransactionQueuesNothing() {
  PendingChanges pending;
  DesktopPort port(pending);
  Expect(Gives(port.UndoText(0, 0, 1, false), Error::kOutOfRange));
  Expect(Gives(port.TextBreak(kLastItem + 1, 0, 1), Error::kOutOfRange));
  Expect(Gives(port.TextBreak(1, kLastItem + 1, 1), Error::kOutOfRange));
  pending.Add(scene::kMaxChanges);
  Expect(Gives(port.UndoText(1, 0, 1, false), Error::kTooManyChanges));
  Expect(Gives(port.TextBreak(1, 0, 1), Error::kTooManyChanges));
  Expect(port.Flush().empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEachRequestIsQueuedAsItsMessageInOrder();
  TestFlushTakesTheRequests();
  TestEachRequestCountsInTheTransaction();
  TestAPlaceOrItemOrWindowOutsideTheBoundsGivesOutOfRange();
  TestAFullTransactionRefusesTheRequestAndQueuesNothing();
  TestAnAbsolutePathIsQueuedAsAnOpenDocument();
  TestAPathR14RefusesIsPathInvalidAndQueuesNothing();
  TestAnOpenDocumentInAFullTransactionIsRefused();
  TestASetVariantIsQueuedAsItsMessageAndCounts();
  TestASetVariantInAFullTransactionIsRefused();
  TestATextUndoAndABreakAreQueuedAsTheirMessages();
  TestATextRequestOutsideTheBoundsOrInAFullTransactionQueuesNothing();
  return check_status();
}
