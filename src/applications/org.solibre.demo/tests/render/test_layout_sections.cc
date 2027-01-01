// Covers: basic-widgets R41
//
// The Layout page's sections for the basic widgets, through the demo's window
// over a fake platform: what each shows and what its controls do.
#include <cstddef>
#include <cstdint>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "demo_probes.h"
#include "demo_rig.h"
#include "protocol/app.h"

namespace {

// jscpd:ignore-start (each test names the symbols it uses)
namespace app = solibre::display::protocol::app;
using solibre::demo::testing::FakePlatform;
using solibre::demo::testing::ParentOf;
using solibre::demo::testing::Shown;
using solibre::demo::testing::TextNode;
using solibre::testing::Expect;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

constexpr std::size_t kLayout = 4;

// Whether `node` is `group` or inside it.
bool Within(const FakePlatform &platform, std::uint32_t node,
            std::uint32_t group) {
  while (node != 0 && node != group) {
    node = ParentOf(platform, node);
  }
  return node != 0;
}

// The group box titled `title`, whose title is in a line of its own and which
// assistive tools read by that title; 0 when there is none.
std::uint32_t Group(const FakePlatform &platform, const std::string &title) {
  const std::uint32_t group =
      ParentOf(platform, ParentOf(platform, TextNode(platform, title)));
  return LastFor<app::SetBox>(platform, group).item.label == title ? group : 0;
}

// How many checkboxes `group` holds whose text is `text`.
std::size_t Choices(const FakePlatform &platform, std::uint32_t group,
                    const std::string &text) {
  std::size_t count = 0;
  for (const auto &set : SentOf<app::SetText>(platform)) {
    if (set.text == text && Within(platform, set.node, group)) {
      ++count;
    }
  }
  return count;
}

// How many text fields `group` holds.
std::size_t Fields(const FakePlatform &platform, std::uint32_t group) {
  std::size_t count = 0;
  for (const auto &set : SentOf<app::SetField>(platform)) {
    if (Within(platform, set.node, group)) {
      ++count;
    }
  }
  return count;
}

// Covers: basic-widgets R41: the Group box section shows `Shipping`, which
// holds a checkbox `Gift wrap` and a text field.
void TestTheShippingGroupHoldsACheckboxAndAField() {
  Shown probe(kLayout);
  const FakePlatform &seen = probe.Platform();

  const std::uint32_t shipping = Group(seen, "Shipping");

  Expect(shipping != 0);
  Expect(Choices(seen, shipping, "Gift wrap") == 1);
  Expect(Fields(seen, shipping) == 1);
}

// Covers: basic-widgets R41: after it comes `Billing`, which holds the same
// and is disabled.
void TestTheBillingGroupHoldsTheSameAndIsDisabled() {
  Shown probe(kLayout);
  const FakePlatform &seen = probe.Platform();

  const std::uint32_t billing = Group(seen, "Billing");

  Expect(billing != 0);
  Expect(Choices(seen, billing, "Gift wrap") == 1);
  Expect(Fields(seen, billing) == 1);
  Expect(!LastFor<app::SetBox>(seen, billing).item.enabled);
  Expect(LastFor<app::SetBox>(seen, Group(seen, "Shipping")).item.enabled);
}

}  // namespace

int main() {
  TestTheShippingGroupHoldsACheckboxAndAField();
  TestTheBillingGroupHoldsTheSameAndIsDisabled();
  return check_status();
}
