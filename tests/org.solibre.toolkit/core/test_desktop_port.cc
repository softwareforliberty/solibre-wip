// Covers: desktop R51
//
// The desktop's requests: each queued as its message, in order, checked
// against the worker's bounds and the transaction's room before anything is
// queued, and taken once by `Flush`.
#include "core/desktop_port.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <vector>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "../support.h"
#include "core/ports.h"
#include "core/window_model.h"
#include "protocol/app.h"
#include "scene/limits.h"
#include "solibre/toolkit/error.h"

// The numbers are places in dock order, item ids and window ids.
// jscpd:ignore-start (each case sets itself up, so that it reads alone)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace scene = solibre::display::scene;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::DesktopPort;
// jscpd:ignore-end
using solibre::toolkit::detail::Outbound;
using solibre::toolkit::detail::PendingChanges;
using solibre::toolkit::testing::As;
using solibre::toolkit::testing::Is;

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

  const std::vector<Outbound> sent = port.Flush();
  Expect(sent.size() == 5);
  Expect(sent.size() == 5 && Is<app::Activate>(sent.at(0)) &&
         As<app::Activate>(sent.at(0)).app == 3);
  Expect(sent.size() == 5 && Is<app::QuitApp>(sent.at(1)) &&
         As<app::QuitApp>(sent.at(1)).app == 4);
  Expect(sent.size() == 5 && Is<app::OpenSettings>(sent.at(2)) &&
         As<app::OpenSettings>(sent.at(2)).app == 5);
  Expect(sent.size() == 5 && Is<app::Pick>(sent.at(3)) &&
         As<app::Pick>(sent.at(3)).app == 6 &&
         As<app::Pick>(sent.at(3)).item == 70);
  Expect(sent.size() == 5 && Is<app::RaiseWindow>(sent.at(4)) &&
         As<app::RaiseWindow>(sent.at(4)).window == 8);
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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEachRequestIsQueuedAsItsMessageInOrder();
  TestFlushTakesTheRequests();
  TestEachRequestCountsInTheTransaction();
  TestAPlaceOrItemOrWindowOutsideTheBoundsGivesOutOfRange();
  TestAFullTransactionRefusesTheRequestAndQueuesNothing();
  return check_status();
}
