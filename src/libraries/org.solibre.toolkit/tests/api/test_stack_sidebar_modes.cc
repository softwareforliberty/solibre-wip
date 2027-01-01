// Covers: toolkit-showcase R17, R18, R19, R20, R21; slider-follow-ups R35
//
// The stack sidebar's modes through the public API, against the fake worker:
// the mode the app sets and its refusals, the compact strip, the hidden pane
// with its menu button, the overlay and the buttons that open and close it.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/sidebar_list.h"
#include "solibre/toolkit/stack_sidebar.h"
#include "stack_sidebar_rig.h"
// jscpd:ignore-end

// The numbers are widths and thresholds, in units, and node ids: the split
// view is node 1 and the scrim of its overlay node 11.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::ParentClick;
using solibre::toolkit::SidebarMode;
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::Build;
using solibre::toolkit::testing::Click;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Icon;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::kRowFill;
using solibre::toolkit::testing::kRowFilled;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::Rig;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

constexpr std::uint32_t kView = 1;
constexpr std::uint32_t kScrim = 11;
constexpr std::uint32_t kEscape = 0xff1b;

// What the run sent for the window, replayed in order: each node's parent, its
// hidden state, its label if a button, its tooltip, and the nodes the worker
// was asked to focus.
class Sent {
 public:
  explicit Sent(Harness &harness) {
    for (const auto &message : harness.Platform().Sent()) {
      if (const auto *add = std::get_if<app::NodeAdd>(&message)) {
        parent_[add->node] = add->parent;
        order_.push_back(add->node);
      } else if (const auto *remove = std::get_if<app::NodeRemove>(&message)) {
        Forget(remove->node);
      } else if (const auto *box = std::get_if<app::SetBox>(&message)) {
        hidden_[box->node] = box->hidden;
        size_[box->node] = {box->item.width, box->item.height};
      } else if (const auto *button = std::get_if<app::SetButton>(&message)) {
        label_[button->node] = button->item.label;
        fill_[button->node] = button->container.fill;
      } else if (const auto *tip = std::get_if<app::SetTooltip>(&message)) {
        tooltip_[tip->node] = tip->text;
      } else if (const auto *divider = std::get_if<app::SetDivider>(&message)) {
        pane_width_ = divider->width;
      } else if (const auto *field = std::get_if<app::SetField>(&message)) {
        field_ = field->node;
      } else if (const auto *focus = std::get_if<app::FocusField>(&message)) {
        focused_.push_back(focus->node);
      }
    }
  }

  // Whether the node and every node above it are there and not hidden.
  [[nodiscard]] bool Shown(std::uint32_t node) const {
    if (node == 0) {
      return false;
    }
    for (std::uint32_t at = node; at != 0; at = parent_.at(at)) {
      if (!parent_.contains(at) || (hidden_.contains(at) && hidden_.at(at))) {
        return false;
      }
    }
    return true;
  }
  // The nodes of buttons labelled `label`, shown or not.
  [[nodiscard]] std::vector<std::uint32_t> Buttons(
      const std::string &label) const {
    std::vector<std::uint32_t> found;
    for (const auto &[node, text] : label_) {
      if (text == label && parent_.contains(node)) {
        found.push_back(node);
      }
    }
    return found;
  }
  // The nodes of buttons labelled `label` that are shown.
  [[nodiscard]] std::vector<std::uint32_t> ShownButtons(
      const std::string &label) const {
    std::vector<std::uint32_t> found;
    for (const std::uint32_t node : Buttons(label)) {
      if (Shown(node)) {
        found.push_back(node);
      }
    }
    return found;
  }
  // The first node of a button labelled `label`, which the run must have.
  [[nodiscard]] std::uint32_t Button(const std::string &label) const {
    const auto found = Buttons(label);
    Expect(!found.empty());
    return found.empty() ? 0 : found.front();
  }
  // The nodes that have the tooltip `text`.
  [[nodiscard]] std::vector<std::uint32_t> WithTooltip(
      const std::string &text) const {
    std::vector<std::uint32_t> found;
    for (const auto &[node, tip] : tooltip_) {
      if (tip == text && parent_.contains(node)) {
        found.push_back(node);
      }
    }
    return found;
  }
  // The one node that has the tooltip `text`, which the run must have.
  [[nodiscard]] std::uint32_t Tip(const std::string &text) const {
    const auto found = WithTooltip(text);
    Expect(found.size() == 1);
    return found.size() == 1 ? found.front() : 0;
  }
  // The tooltip of `node`, empty for none.
  [[nodiscard]] std::string TooltipOf(std::uint32_t node) const {
    return tooltip_.contains(node) ? tooltip_.at(node) : std::string();
  }
  // The fill of the button `node`.
  [[nodiscard]] std::string FillOf(std::uint32_t node) const {
    return fill_.contains(node) ? fill_.at(node) : std::string();
  }
  // The width of the sidebar pane the divider was last given.
  [[nodiscard]] int PaneWidth() const { return pane_width_; }
  // The parent of `node`.
  [[nodiscard]] std::uint32_t ParentOf(std::uint32_t node) const {
    return parent_.contains(node) ? parent_.at(node) : 0;
  }
  // The children of `parent`, in the order they were added.
  [[nodiscard]] std::vector<std::uint32_t> Children(
      std::uint32_t parent) const {
    std::vector<std::uint32_t> found;
    for (const std::uint32_t node : order_) {
      if (parent_.at(node) == parent) {
        found.push_back(node);
      }
    }
    return found;
  }
  // Whether `node` is a line of `width` units: a box one unit high.
  [[nodiscard]] bool IsLineOfWidth(std::uint32_t node, int width) const {
    return size_.contains(node) && size_.at(node) == std::pair(width, 1);
  }
  // The text field of the search field, which the run must have.
  [[nodiscard]] std::uint32_t Field() const { return field_; }
  // The nodes the worker was asked to focus, in order.
  [[nodiscard]] const std::vector<std::uint32_t> &Focused() const {
    return focused_;
  }
  // Whether the list of rows is shown, in the pane or the overlay.
  [[nodiscard]] bool ListShown() const {
    return !ShownButtons("Alpha").empty();
  }
  // Whether the strip of icons is shown.
  [[nodiscard]] bool StripShown() const {
    const auto tips = WithTooltip("Alpha");
    return std::ranges::any_of(
        tips, [this](std::uint32_t tip) { return Shown(tip); });
  }

 private:
  // Drops a removed node and all that was under it.
  void Forget(std::uint32_t node) {
    std::vector<std::uint32_t> pending{node};
    while (!pending.empty()) {
      const std::uint32_t gone = pending.back();
      pending.pop_back();
      for (const std::uint32_t child : Children(gone)) {
        pending.push_back(child);
      }
      // A later node may take the id, so nothing said of this one stays.
      parent_.erase(gone);
      size_.erase(gone);
      hidden_.erase(gone);
      label_.erase(gone);
      fill_.erase(gone);
      tooltip_.erase(gone);
      std::erase(order_, gone);
    }
  }

  std::vector<std::uint32_t> order_;
  std::map<std::uint32_t, std::pair<int, int>> size_;
  std::map<std::uint32_t, std::uint32_t> parent_;
  std::map<std::uint32_t, bool> hidden_;
  std::map<std::uint32_t, std::string> label_;
  std::map<std::uint32_t, std::string> fill_;
  std::map<std::uint32_t, std::string> tooltip_;
  std::uint32_t field_ = 0;
  std::vector<std::uint32_t> focused_;
  int pane_width_ = -1;
};

// What a test does to its rig before the run.
using Setup = std::function<void(const Rig &)>;

// What a run of the rig `setup` gives, which has the node ids of the runs that
// do the same, whatever they are sent.
Sent Probe(const Setup &setup) {
  Harness harness;
  const Rig rig = Build(harness);
  setup(rig);
  Expect(harness.Run() == 1);
  return Sent(harness);
}

void AutoMode(const Rig &rig) {
  Expect(rig.sidebar->SetMode(SidebarMode::Auto(520, 720)).has_value());
}

void AutoModeWithSearch(const Rig &rig) {
  AutoMode(rig);
  rig.sidebar->SetSearch(true);
}

Batch Resized(int width) {
  return Messages(
      app::BoxSized{.window = 1, .node = kView, .width = width, .height = 500});
}

Batch EscapeOn(std::uint32_t focus) {
  return Messages(app::Key{.window = 1,
                           .keysym = kEscape,
                           .text = "",
                           .pressed = true,
                           .repeat = false,
                           .modifiers = 0,
                           .focus = static_cast<std::int32_t>(focus)});
}

// The rig `setup` makes, run with the batches the nodes of its probe give.
Sent RunWith(const Setup &setup,
             const std::function<std::vector<Batch>(const Sent &)> &later) {
  const Sent probe = Probe(setup);
  Harness harness;
  const Rig rig = Build(harness);
  setup(rig);
  Expect(harness.Run(later(probe)) == 1);
  return Sent(harness);
}

// The setup that makes the rig compact, after `extra` if there is one.
Setup Compacted(Setup extra = nullptr) {
  return [extra = std::move(extra)](const Rig &rig) {
    if (extra) {
      extra(rig);
    }
    Expect(rig.sidebar->SetMode(SidebarMode::Compact()).has_value());
  };
}

// What a compact rig sent, run once.
Sent RunCompact(Setup extra = nullptr) {
  return Probe(Compacted(std::move(extra)));
}

// The children, in order, of the column that holds the strip's button with the
// tooltip `tip`; none unless exactly one button has it.
std::vector<std::uint32_t> StripRows(const Sent &sent, const std::string &tip) {
  const auto buttons = sent.WithTooltip(tip);
  if (buttons.size() != 1) {
    return {};
  }
  return sent.Children(sent.ParentOf(buttons.front()));
}

// What a test looks at after a click on a button of the strip: the run, its
// rig and the run before the click, which has the same node ids.
using Inspect = std::function<void(Harness &, const Rig &, const Sent &)>;

// Runs the rig `setup` makes with a click on the strip's button `tip`, then the
// pick of item `pick` of the pop-up that opened when it is not 0, and gives
// `inspect` the run.
void ClickOn(const Setup &setup,
             const std::function<std::uint32_t(const Sent &)> &which,
             std::uint32_t pick, const Inspect &inspect) {
  const Sent probe = Probe(setup);
  Harness harness;
  const Rig rig = Build(harness);
  setup(rig);
  std::vector<Batch> batches{Click(which(probe))};
  if (pick != 0) {
    batches.emplace_back(Messages(app::PopUpAnswer{.pop_up = 2, .item = pick}));
  }
  Expect(harness.Run(batches) == 1);
  inspect(harness, rig, probe);
}

// `ClickOn` the strip's button with the tooltip `tip`.
void ClickStrip(const Setup &setup, const std::string &tip, std::uint32_t pick,
                const Inspect &inspect) {
  ClickOn(
      setup, [&tip](const Sent &probe) { return probe.Tip(tip); }, pick,
      inspect);
}

// What a phase of a run sends, from what the run sent so far.
using Phase = std::function<std::vector<Batch>(const Sent &)>;

// The rig `setup` makes, run through `phases`, each of which names the nodes
// that exist once the phases before it ran: the sidebar's nodes move into the
// overlay and back as it opens and closes, and are new each time, so a run to
// each point gives the ids that the next phase uses. A wait's batch is taken by
// the run, so each run builds its own.
Sent Phased(const Setup &setup, const std::vector<Phase> &phases) {
  std::vector<Sent> seen{Probe(setup)};
  const auto sent_by = [&](std::size_t count) {
    std::vector<Batch> all;
    for (std::size_t at = 0; at < count; ++at) {
      for (const Batch &batch : phases.at(at)(seen.at(at))) {
        all.push_back(batch);
      }
    }
    return all;
  };
  const auto run_to = [&](std::size_t count) {
    Harness harness;
    const Rig rig = Build(harness);
    setup(rig);
    Expect(harness.Run(sent_by(count)) == 1);
    return Sent(harness);
  };
  for (std::size_t count = 1; count < phases.size(); ++count) {
    seen.push_back(run_to(count));
  }
  return run_to(phases.size());
}

// Covers: R21: only an auto mode has thresholds, and 0 is one of them.
void TestOnlyAnAutoModeHasThresholds() {
  const std::optional<int> none;
  Expect(SidebarMode::Full().Narrow() == none);
  Expect(SidebarMode::Full().Wide() == none);
  Expect(SidebarMode::Compact().Narrow() == none);
  Expect(SidebarMode::Hidden().Wide() == none);
  Expect(SidebarMode::Auto(0, 720).Narrow() == std::optional<int>(0));
  Expect(SidebarMode::Auto(0, 720).Wide() == std::optional<int>(720));
}

// Covers: R21: the thresholds of auto mode are 0 to 4,096 with the narrow
// below the wide, else the mode is refused and the one set stays.
void TestAutoThresholdsOutOfRangeOrNotNarrowBelowWideAreRefused() {
  Harness harness;
  const Rig rig = Build(harness);
  Expect(rig.sidebar->SetMode(SidebarMode::Auto(520, 720)).has_value());

  Expect(
      Is(rig.sidebar->SetMode(SidebarMode::Auto(-1, 720)), Error::kOutOfRange));
  Expect(Is(rig.sidebar->SetMode(SidebarMode::Auto(520, 4097)),
            Error::kOutOfRange));
  Expect(Is(rig.sidebar->SetMode(SidebarMode::Auto(720, 720)),
            Error::kOutOfRange));

  Expect(rig.sidebar->Mode() == SidebarMode::Auto(520, 720));
  Expect(rig.sidebar->SetMode(SidebarMode::Auto(4095, 4096)).has_value());
  Expect(rig.sidebar->SetMode(SidebarMode::Compact()).has_value());
  Expect(rig.sidebar->Mode() == SidebarMode::Compact());
}

// Covers: R17: a compact stack sidebar is a strip 48 units wide of one icon
// button for each page row, which has its title as its tooltip, in place of
// the list.
void TestACompactSidebarShowsAnIconButtonForEachPageRowInPlaceOfTheList() {
  const Sent sent = RunCompact();

  for (const char *title : {"Alpha", "Beta", "Gamma"}) {
    const auto tips = sent.WithTooltip(title);
    Expect(tips.size() == 1 && sent.Shown(tips.front()));
    Expect(sent.ShownButtons(title).empty());
  }
  Expect(sent.PaneWidth() == 48);
}

// Names the first page of the rig `Delta`.
void RenameAlpha(const Rig &rig) {
  Expect(rig.sidebar
             ->SetPage(0, {.title = "Delta",
                           .icon = Icon(),
                           .header = "Pages",
                           .keywords = {},
                           .children = {}})
             .has_value());
}

// Covers: slider-follow-ups R35: a stack sidebar that is not compact makes no
// strip, whatever pages are set and footer rows added.
void TestASidebarThatIsNotCompactMakesNoStrip() {
  const Sent sent = Probe([](const Rig &rig) {
    rig.sidebar->SetSearch(true);
    Expect(rig.sidebar->AddFooterAction("Help", Icon(), [] {}).has_value());
  });

  for (const char *title : {"Search", "Alpha", "Beta", "Gamma", "Help"}) {
    Expect(sent.WithTooltip(title).empty(), title);
  }
}

// Covers: slider-follow-ups R35: a strip made as the sidebar turns compact has
// every row set before, the footer's too, and fills the icon of the page shown.
void TestASidebarTurnedCompactShowsTheRowsAsTheyAreThen() {
  const Sent sent = RunCompact([](const Rig &rig) {
    Expect(rig.sidebar->AddFooterAction("Help", Icon(), [] {}).has_value());
    Expect(rig.stack->SetShown(2).has_value());
  });

  for (const char *title : {"Alpha", "Beta", "Gamma", "Help"}) {
    Expect(sent.Shown(sent.Tip(title)), title);
  }
  Expect(sent.FillOf(sent.Tip("Gamma")) == kRowFilled);
  Expect(sent.FillOf(sent.Tip("Alpha")) == kRowFill);
}

// What the rig sends when `change` is made while the sidebar is compact, and
// nothing after it that would make the strip again.
Sent ChangedWhileCompact(const Setup &change) {
  return Probe([&change](const Rig &rig) {
    Expect(rig.sidebar->SetMode(SidebarMode::Compact()).has_value());
    change(rig);
  });
}

// Covers: slider-follow-ups R35: a page set while the sidebar is compact shows
// in the strip at once.
void TestACompactSidebarsStripFollowsAPageSet() {
  const Sent sent = ChangedWhileCompact(RenameAlpha);

  Expect(sent.Shown(sent.Tip("Delta")));
  Expect(sent.WithTooltip("Alpha").empty());
}

// Covers: slider-follow-ups R35: a footer row added while the sidebar is
// compact shows in the strip at once.
void TestACompactSidebarsStripFollowsAFooterRowAdded() {
  const Sent sent = ChangedWhileCompact([](const Rig &rig) {
    Expect(rig.sidebar->AddFooterAction("Help", Icon(), [] {}).has_value());
  });

  Expect(sent.Shown(sent.Tip("Help")));
}

// Covers: slider-follow-ups R35: search turned on while the sidebar is compact
// shows in the strip at once.
void TestACompactSidebarsStripFollowsSearchTurnedOn() {
  const Sent sent =
      ChangedWhileCompact([](const Rig &rig) { rig.sidebar->SetSearch(true); });

  Expect(sent.Shown(sent.Tip("Search")));
}

// Covers: slider-follow-ups R35: a page set after the sidebar has left the
// compact mode reaches no strip until it is compact again.
void TestASidebarNoLongerCompactLeavesItsStripUntilItIsAgain() {
  const auto leave = [](const Rig &rig) {
    Expect(rig.sidebar->SetMode(SidebarMode::Compact()).has_value());
    Expect(rig.sidebar->SetMode(SidebarMode::Full()).has_value());
    RenameAlpha(rig);
  };
  Expect(Probe(leave).WithTooltip("Delta").empty());
  const Sent back = RunCompact(leave);
  Expect(back.Shown(back.Tip("Delta")));
}

// Covers: R17: each header of a compact stack sidebar is a line as wide as the
// strip, between the icons of its page rows.
void TestEachHeaderOfACompactSidebarIsALineAsWideAsTheStrip() {
  const Sent sent = RunCompact();

  const auto rows = StripRows(sent, "Alpha");
  Expect(rows.size() == 5);
  if (rows.size() != 5) {
    return;
  }
  Expect(sent.IsLineOfWidth(rows.at(0), 48));
  Expect(sent.TooltipOf(rows.at(1)) == "Alpha");
  Expect(sent.TooltipOf(rows.at(2)) == "Beta");
  Expect(sent.IsLineOfWidth(rows.at(3), 48));
  Expect(sent.TooltipOf(rows.at(4)) == "Gamma");
}

// Covers: R17: the footer rows of a compact stack sidebar are icons after a
// line, in place of the footer.
void TestTheFooterRowsOfACompactSidebarAreIconsAfterALine() {
  const Sent sent = RunCompact([](const Rig &rig) {
    Expect(rig.sidebar->AddFooterAction("Help", Icon(), [] {}).has_value());
  });

  const auto rows = StripRows(sent, "Help");
  Expect(rows.size() == 7);
  if (rows.size() != 7) {
    return;
  }
  Expect(sent.IsLineOfWidth(rows.at(5), 48));
  Expect(rows.at(6) == sent.Tip("Help") && sent.Shown(rows.at(6)));
  Expect(sent.ShownButtons("Help").empty());
}

// Covers: R17: a compact stack sidebar with search on has a search button
// first in the strip, in place of the search field.
void TestACompactSidebarWithSearchOnHasASearchButtonFirstInPlaceOfTheField() {
  const Sent sent =
      RunCompact([](const Rig &rig) { rig.sidebar->SetSearch(true); });

  const auto rows = StripRows(sent, "Search");
  Expect(!rows.empty() && rows.front() == sent.Tip("Search"));
  Expect(!sent.Shown(sent.Field()));
}

// Covers: R17: each icon of the strip has its title as its tooltip, shown
// beside the strip, which is the stack sidebar's node.
void TestTheTooltipOfAnIconIsShownBesideTheStrip() {
  Harness harness;
  const Rig rig = Build(harness);
  Expect(rig.sidebar->SetMode(SidebarMode::Compact()).has_value());
  Expect(harness.Run() == 1);

  const Sent sent(harness);
  const std::uint32_t icon = sent.Tip("Beta");
  const std::uint32_t sidebar = sent.ParentOf(sent.ParentOf(icon));
  Expect(std::cmp_equal(
      LastFor<app::SetTooltip>(harness.Platform(), icon).beside, sidebar));
}

// Covers: R17: a click on a page row's icon of the strip selects it and shows
// its page, filling its icon.
void TestAClickOnAnIconOfTheStripShowsItsPageAndFillsTheIcon() {
  ClickStrip(Compacted(), "Gamma", 0,
             [](Harness &harness, const Rig &rig, const Sent & /*probe*/) {
               const Sent sent(harness);
               Expect(rig.stack->Shown() == 2);
               Expect(sent.FillOf(sent.Tip("Gamma")) == kRowFilled);
               Expect(sent.FillOf(sent.Tip("Alpha")) != kRowFilled);
             });
}

// Covers: R17: a click on the icon of a page row with children opens a pop-up
// beside the strip of the parent's title, a line and its children's titles,
// and a pick selects that row.
void TestAClickOnAParentsIconOpensAPopUpOfItsChildrenBesideTheStrip() {
  ClickStrip(Compacted(), "Beta", 3,
             [](Harness &harness, const Rig &rig, const Sent &probe) {
               const auto opens = SentOf<app::OpenPopUp>(harness.Platform());
               Expect(opens.size() == 1);
               if (opens.size() != 1) {
                 return;
               }
               const auto &items = opens.front().items;
               Expect(std::cmp_equal(opens.front().anchor, probe.Tip("Beta")));
               Expect(std::cmp_equal(
                   opens.front().beside,
                   probe.ParentOf(probe.ParentOf(probe.Tip("Beta")))));
               Expect(items.size() == 3);
               if (items.size() != 3) {
                 return;
               }
               Expect(items.at(0).title == "Beta" && items.at(1).item == 0);
               Expect(items.at(2).title == "Section Two");
               Expect(rig.stack->Shown() == 1);
               Expect(SentOf<app::ScrollTo>(harness.Platform()).size() == 1);
             });
}

// Covers: R17, R6: where a click on the parent shows no page, the pop-up has
// only the children.
void TestAParentThatOnlyExpandsHasOnlyItsChildrenInThePopUp() {
  ClickStrip(Compacted([](const Rig &rig) {
               rig.sidebar->SetParentClick(ParentClick::kOnlyExpands);
             }),
             "Beta", 0,
             [](Harness &harness, const Rig & /*rig*/, const Sent &) {
               const auto opens = SentOf<app::OpenPopUp>(harness.Platform());
               Expect(opens.size() == 1);
               if (opens.size() != 1 || opens.front().items.size() != 1) {
                 Expect(false);
                 return;
               }
               Expect(opens.front().items.at(0).title == "Section Two");
             });
}

// Covers: R17, R15: a click on a footer row's icon of the strip acts as a click
// on the footer row.
void TestAClickOnAFooterIconOfTheStripCallsItsAction() {
  int acted = 0;
  const Setup help = [&acted](const Rig &rig) {
    Expect(rig.sidebar->AddFooterAction("Help", Icon(), [&acted] { ++acted; })
               .has_value());
  };

  ClickStrip(Compacted(help), "Help", 0,
             [&acted](Harness & /*harness*/, const Rig & /*rig*/,
                      const Sent &) { Expect(acted == 1); });
}

// Covers: R18: the mode button of a full stack sidebar switches it to compact,
// and the one of a compact stack sidebar to full, each time telling the app's
// mode handler.
void TestTheModeButtonSwitchesFullAndCompactAndTellsTheHandler() {
  const auto mode_button = [](const Sent &probe) {
    return probe.Button("Sidebar");
  };
  std::vector<SidebarMode> heard;
  const Setup hear = [&heard](const Rig &rig) {
    rig.sidebar->OnModeChanged(
        [&heard](const SidebarMode &mode) { heard.push_back(mode); });
  };

  ClickOn(hear, mode_button, 0,
          [&heard](Harness &harness, const Rig &rig, const Sent &) {
            Expect(heard == std::vector<SidebarMode>{SidebarMode::Compact()});
            Expect(rig.sidebar->Mode() == SidebarMode::Compact());
            Expect(Sent(harness).PaneWidth() == 48);
          });

  heard.clear();
  ClickOn(Compacted(hear), mode_button, 0,
          [&heard](Harness &harness, const Rig &, const Sent &) {
            Expect(heard == std::vector<SidebarMode>{SidebarMode::Full()});
            Expect(Sent(harness).PaneWidth() == 200);
          });
}

// Covers: R19: a hidden stack sidebar collapses the pane and shows a menu
// button above the content, and no mode button.
void TestAHiddenSidebarCollapsesThePaneAndShowsTheMenuButton() {
  Harness harness;
  const Rig rig = Build(harness);
  Expect(rig.sidebar->SetMode(SidebarMode::Hidden()).has_value());

  Expect(harness.Run() == 1);

  const Sent sent(harness);
  Expect(sent.PaneWidth() == 0);
  Expect(sent.ShownButtons("Menu").size() == 1);
  Expect(sent.ShownButtons("Sidebar").empty());
}

// Covers: R21: in auto mode the width of the split view picks full from the
// wide threshold, compact from the narrow one, else hidden.
void TestAutoModeFollowsTheWidthOfTheSplitView() {
  const Sent wide = RunWith(AutoMode, [](const Sent & /*probe*/) {
    return std::vector<Batch>{Resized(800)};
  });
  Expect(wide.PaneWidth() == 200 && wide.ListShown());

  const Sent medium = RunWith(AutoMode, [](const Sent & /*probe*/) {
    return std::vector<Batch>{Resized(600)};
  });
  Expect(medium.PaneWidth() == 48 && medium.StripShown() &&
         !medium.ListShown());

  const Sent narrow = RunWith(AutoMode, [](const Sent & /*probe*/) {
    return std::vector<Batch>{Resized(400)};
  });
  Expect(narrow.PaneWidth() == 0 && narrow.ShownButtons("Menu").size() == 1);
}

// Covers: R18: at a medium width the mode button of an auto stack sidebar
// opens the overlay, which shows the list over the content, and tells the
// handler nothing.
void TestTheModeButtonOfAnAutoSidebarAtAMediumWidthOpensTheOverlay() {
  int told = 0;
  const Setup setup = [&told](const Rig &rig) {
    AutoMode(rig);
    rig.sidebar->OnModeChanged(
        [&told](const SidebarMode & /*mode*/) { ++told; });
  };

  const Sent sent = RunWith(setup, [](const Sent &probe) {
    return std::vector<Batch>{Resized(600), Click(probe.Button("Sidebar"))};
  });

  Expect(sent.ListShown() && !sent.StripShown());
  Expect(sent.PaneWidth() == 48);
  Expect(told == 0);
}

// Covers: R18, R21: at a wide width the mode button of an auto stack sidebar
// shows the strip in place until the width crosses a threshold, which drops
// what the button showed.
void TestTheModeButtonOfAnAutoSidebarAtAWideWidthShowsTheStripInPlace() {
  const auto press = [](const Sent &probe) {
    return Click(probe.Button("Sidebar"));
  };
  const Sent held = RunWith(AutoMode, [&press](const Sent &probe) {
    return std::vector<Batch>{Resized(800), press(probe), Resized(730)};
  });
  Expect(held.PaneWidth() == 48 && held.StripShown());

  const Sent dropped = RunWith(AutoMode, [&press](const Sent &probe) {
    return std::vector<Batch>{Resized(800), press(probe), Resized(400),
                              Resized(800)};
  });
  Expect(dropped.PaneWidth() == 200 && dropped.ListShown());
}

// Covers: R19: the menu button of a hidden stack sidebar opens the overlay.
void TestTheMenuButtonOfAHiddenSidebarOpensTheOverlay() {
  const Setup hidden = [](const Rig &rig) {
    Expect(rig.sidebar->SetMode(SidebarMode::Hidden()).has_value());
  };

  const Sent sent = RunWith(hidden, [](const Sent &probe) {
    return std::vector<Batch>{Click(probe.Button("Menu"))};
  });

  Expect(sent.ListShown() && sent.PaneWidth() == 0);
  Expect(!sent.ShownButtons("Sidebar").empty());
}

// An auto stack sidebar with the footer action `Help`, its overlay opened by
// the mode button at a medium width, then the batches `after` gives; what the
// run sent.
Sent OverlayThen(int &acted,
                 const std::function<std::vector<Batch>(const Sent &)> &after) {
  const Setup setup = [&acted](const Rig &rig) {
    AutoMode(rig);
    Expect(rig.sidebar->AddFooterAction("Help", Icon(), [&acted] { ++acted; })
               .has_value());
  };
  return Phased(setup, {[](const Sent &first) {
                          return std::vector<Batch>{
                              Resized(600), Click(first.Button("Sidebar"))};
                        },
                        after});
}

// Covers: R20: a click on a row of the overlay selects it and closes the
// overlay.
void TestARowClosesTheOverlay() {
  int acted = 0;
  const Sent sent = OverlayThen(acted, [](const Sent &probe) {
    return std::vector<Batch>{Click(probe.Button("Gamma"))};
  });

  Expect(!sent.ListShown());
  Expect(sent.StripShown());
}

// Covers: R20: a click on an action row of the overlay calls its handler and
// closes the overlay.
void TestAnActionRowClosesTheOverlay() {
  int acted = 0;
  const Sent sent = OverlayThen(acted, [](const Sent &probe) {
    return std::vector<Batch>{Click(probe.Button("Help"))};
  });

  Expect(acted == 1);
  Expect(!sent.ListShown() && sent.StripShown());
}

// Covers: R20: a click outside the overlay, on its scrim, closes it.
void TestTheScrimClosesTheOverlay() {
  int acted = 0;
  const Sent sent = OverlayThen(acted, [](const Sent & /*probe*/) {
    return std::vector<Batch>{Click(kScrim)};
  });

  Expect(!sent.ListShown() && sent.StripShown());
}

// Covers: R20, R16: Escape with the focus in the overlay closes it.
void TestEscapeClosesTheOverlay() {
  int acted = 0;
  const Sent sent = OverlayThen(acted, [](const Sent &probe) {
    return std::vector<Batch>{EscapeOn(probe.Button("Alpha"))};
  });

  Expect(!sent.ListShown() && sent.StripShown());
}

// Covers: R20: the split view widening to the wide threshold closes the
// overlay.
void TestWideningToTheWideThresholdClosesTheOverlay() {
  int acted = 0;
  const Sent sent = OverlayThen(acted, [](const Sent & /*probe*/) {
    return std::vector<Batch>{Resized(720)};
  });

  Expect(sent.PaneWidth() == 200);
  Expect(sent.ListShown());
  Expect(!sent.StripShown());
}

// Covers: R20: opening the overlay focuses its list, and closing it gives the
// focus back to the button that opened it.
void TestOpeningTheOverlayFocusesItsListAndClosingGivesTheFocusBack() {
  int acted = 0;
  const Sent opened = OverlayThen(
      acted, [](const Sent & /*probe*/) { return std::vector<Batch>{}; });
  const Sent closed = OverlayThen(acted, [](const Sent & /*probe*/) {
    return std::vector<Batch>{Click(kScrim)};
  });

  Expect(!opened.Focused().empty());
  Expect(opened.Focused().back() == opened.Button("Alpha"));
  Expect(closed.Focused().size() == 2);
  Expect(closed.Focused().back() == closed.Button("Sidebar"));
}

// Covers: R18: the search button of a compact stack sidebar opens it full, as
// the mode button does, and focuses the search field.
void TestTheSearchButtonOfACompactSidebarSwitchesToFullAndFocusesTheField() {
  std::vector<SidebarMode> heard;
  const Setup searching = Compacted([&heard](const Rig &rig) {
    rig.sidebar->SetSearch(true);
    rig.sidebar->OnModeChanged(
        [&heard](const SidebarMode &mode) { heard.push_back(mode); });
  });

  ClickStrip(searching, "Search", 0,
             [&heard](Harness &harness, const Rig &, const Sent &probe) {
               const Sent sent(harness);
               Expect(heard == std::vector<SidebarMode>{SidebarMode::Full()});
               Expect(sent.PaneWidth() == 200);
               Expect(!sent.Focused().empty() &&
                      sent.Focused().back() == probe.Field());
             });
}

// The search button of an auto rig's strip, which is made as a medium width
// turns the pane compact.
std::uint32_t SearchButtonAtAMediumWidth() {
  return RunWith(AutoModeWithSearch,
                 [](const Sent & /*probe*/) {
                   return std::vector<Batch>{Resized(600)};
                 })
      .Tip("Search");
}

// Covers: R18, R20: at a medium width the search button of an auto stack
// sidebar opens the overlay with the search field focused.
void TestTheSearchButtonOfAnAutoSidebarAtAMediumWidthOpensTheOverlayOnTheField() {
  const Sent sent = RunWith(AutoModeWithSearch, [](const Sent & /*probe*/) {
    return std::vector<Batch>{Resized(600),
                              Click(SearchButtonAtAMediumWidth())};
  });

  Expect(sent.ListShown());
  Expect(!sent.Focused().empty() && sent.Focused().back() == sent.Field());
}

// Covers: R16, R20: Escape in an empty search field closes the overlay. (That
// Escape in one with text empties it first is the search field's own case,
// tests/api/test_search_field.cc: the fake worker has no fonts to type with.)
void TestEscapeInAnEmptySearchFieldClosesTheOverlay() {
  const Phase open = [](const Sent & /*first*/) {
    return std::vector<Batch>{Resized(600),
                              Click(SearchButtonAtAMediumWidth())};
  };
  const Phase focus_and_escape = [](const Sent &opened) {
    return std::vector<Batch>{
        Messages(app::FieldFocus{
            .window = 1, .node = opened.Field(), .focused = true}),
        EscapeOn(opened.Field())};
  };
  const Sent closed = Phased(AutoModeWithSearch, {open, focus_and_escape});
  Expect(!closed.ListShown());
}

// Covers: R8, R20: the selection stays while the overlay opens and closes.
void TestTheSelectionStaysWhileTheOverlayOpensAndCloses() {
  const auto open = [](const Sent &first) {
    return std::vector<Batch>{Resized(600), Click(first.Button("Sidebar"))};
  };
  const auto pick = [](const Sent &opened) {
    return std::vector<Batch>{Click(opened.Button("Gamma"))};
  };
  const auto reopen = [](const Sent &closed) {
    return std::vector<Batch>{Click(closed.Button("Sidebar"))};
  };
  const Setup setup = [](const Rig &rig) { AutoMode(rig); };
  const Sent sent = Phased(setup, {open, pick, reopen});

  Expect(sent.ListShown());
  Expect(sent.FillOf(sent.Button("Gamma")) == kRowFilled);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestOnlyAnAutoModeHasThresholds();
  TestAutoThresholdsOutOfRangeOrNotNarrowBelowWideAreRefused();
  TestACompactSidebarShowsAnIconButtonForEachPageRowInPlaceOfTheList();
  TestEachHeaderOfACompactSidebarIsALineAsWideAsTheStrip();
  TestASidebarThatIsNotCompactMakesNoStrip();
  TestASidebarTurnedCompactShowsTheRowsAsTheyAreThen();
  TestACompactSidebarsStripFollowsAPageSet();
  TestACompactSidebarsStripFollowsAFooterRowAdded();
  TestACompactSidebarsStripFollowsSearchTurnedOn();
  TestASidebarNoLongerCompactLeavesItsStripUntilItIsAgain();
  TestTheFooterRowsOfACompactSidebarAreIconsAfterALine();
  TestACompactSidebarWithSearchOnHasASearchButtonFirstInPlaceOfTheField();
  TestTheTooltipOfAnIconIsShownBesideTheStrip();
  TestAClickOnAnIconOfTheStripShowsItsPageAndFillsTheIcon();
  TestAClickOnAParentsIconOpensAPopUpOfItsChildrenBesideTheStrip();
  TestAParentThatOnlyExpandsHasOnlyItsChildrenInThePopUp();
  TestAClickOnAFooterIconOfTheStripCallsItsAction();
  TestTheModeButtonSwitchesFullAndCompactAndTellsTheHandler();
  TestAHiddenSidebarCollapsesThePaneAndShowsTheMenuButton();
  TestAutoModeFollowsTheWidthOfTheSplitView();
  TestTheModeButtonOfAnAutoSidebarAtAMediumWidthOpensTheOverlay();
  TestTheModeButtonOfAnAutoSidebarAtAWideWidthShowsTheStripInPlace();
  TestTheMenuButtonOfAHiddenSidebarOpensTheOverlay();
  TestARowClosesTheOverlay();
  TestAnActionRowClosesTheOverlay();
  TestTheScrimClosesTheOverlay();
  TestEscapeClosesTheOverlay();
  TestWideningToTheWideThresholdClosesTheOverlay();
  TestOpeningTheOverlayFocusesItsListAndClosingGivesTheFocusBack();
  TestTheSearchButtonOfACompactSidebarSwitchesToFullAndFocusesTheField();
  TestTheSearchButtonOfAnAutoSidebarAtAMediumWidthOpensTheOverlayOnTheField();
  TestEscapeInAnEmptySearchFieldClosesTheOverlay();
  TestTheSelectionStaysWhileTheOverlayOpensAndCloses();
  return check_status();
}
