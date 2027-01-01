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
using solibre::demo::testing::ClickOn;
using solibre::demo::testing::Demo;
using solibre::demo::testing::FakePlatform;
using solibre::demo::testing::LastTextOf;
using solibre::demo::testing::ParentOf;
using solibre::demo::testing::RowNode;
using solibre::demo::testing::Shown;
using solibre::demo::testing::TextNode;
using solibre::testing::Expect;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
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

// Whether the text field `group` holds stretches across its column, so it is
// as wide as the inside of the box.
bool FieldStretches(const FakePlatform &platform, std::uint32_t group) {
  bool stretches = false;
  for (const auto &set : SentOf<app::SetField>(platform)) {
    if (Within(platform, set.node, group)) {
      stretches = set.item.align_self == app::AlignSelf::kStretch;
    }
  }
  return stretches;
}

// Covers: basic-widgets R41: the Group box section shows `Shipping`, which
// holds a checkbox `Gift wrap` and a text field, as wide as the box's inside.
void TestTheShippingGroupHoldsACheckboxAndAField() {
  Shown probe(kLayout);
  const FakePlatform &seen = probe.Platform();

  const std::uint32_t shipping = Group(seen, "Shipping");

  Expect(shipping != 0);
  Expect(Choices(seen, shipping, "Gift wrap") == 1);
  Expect(Fields(seen, shipping) == 1);
  Expect(FieldStretches(seen, shipping));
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
  Expect(FieldStretches(seen, billing));
  Expect(!LastFor<app::SetBox>(seen, billing).item.enabled);
  Expect(LastFor<app::SetBox>(seen, Group(seen, "Shipping")).item.enabled);
}

// The collapsible section whose header assistive tools read as `header`; 0
// when there is none.
std::uint32_t Section(const FakePlatform &platform, const std::string &header) {
  return ParentOf(platform, RowNode(platform, header));
}

// Covers: basic-widgets R41: the Collapsible section section shows `Details`,
// expanded, which holds a text field.
void TestTheDetailsSectionIsExpandedAndHoldsAField() {
  Shown probe(kLayout);
  const FakePlatform &seen = probe.Platform();

  const std::uint32_t details = Section(seen, "Collapse Details");

  Expect(details != 0);
  Expect(Fields(seen, details) == 1);
}

// Covers: basic-widgets R41: after it comes `More options`, collapsed, which
// holds a checkbox.
void TestTheMoreOptionsSectionIsCollapsedAndHoldsACheckbox() {
  Shown probe(kLayout);
  const FakePlatform &seen = probe.Platform();

  const std::uint32_t more = Section(seen, "Expand More options");

  Expect(more != 0);
  Expect(Choices(seen, more, "Show advanced options") == 1);
}

// Covers: basic-widgets R41: the caption says whether `Details` is expanded,
// as the user leaves it.
void TestTheCaptionSaysWhetherDetailsIsExpanded() {
  Shown probe(kLayout);
  const std::uint32_t caption = TextNode(probe.Platform(), "Details: expanded");
  const std::uint32_t header = RowNode(probe.Platform(), "Collapse Details");
  Expect(caption != 0);

  Demo demo;
  Expect(demo.window->ShowPage(kLayout).has_value());
  Expect(demo.harness.Run({Messages(ClickOn(header))}) == 1);

  Expect(LastTextOf(demo.harness.Platform(), caption) == "Details: collapsed");
}

}  // namespace

int main() {
  TestTheShippingGroupHoldsACheckboxAndAField();
  TestTheBillingGroupHoldsTheSameAndIsDisabled();
  TestTheDetailsSectionIsExpandedAndHoldsAField();
  TestTheMoreOptionsSectionIsCollapsedAndHoldsACheckbox();
  TestTheCaptionSaysWhetherDetailsIsExpanded();
  return check_status();
}
