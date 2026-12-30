// Covers: toolkit-parts R24, R27 (the spike: the menu's look unchanged)
//
// The scene the worker builds from a menu's items is the scene the desktop's
// widgets sent for the same menu until now: node for node, the same record.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../api/harness.h"
#include "../fake_platform.h"
#include "core/pop_up_menu.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/row.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

// The numbers are the desktop's Menus sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::display::PopUpMenu;
using solibre::testing::Expect;
using solibre::toolkit::Align;
using solibre::toolkit::AlignSelf;
using solibre::toolkit::Box;
using solibre::toolkit::Button;
using solibre::toolkit::Column;
using solibre::toolkit::Justify;
using solibre::toolkit::Label;
using solibre::toolkit::Length;
using solibre::toolkit::Metric;
using solibre::toolkit::Overflow;
using solibre::toolkit::Row;
using solibre::toolkit::testing::Harness;

template <typename T>
void Ignore(const T & /*unused*/) {}

// The desktop's `MenuView::Open` as it was, over a normal window.
void BuildWithWidgets(solibre::toolkit::Window &window) {
  const auto root = window.SetContent(std::make_unique<Column>());
  Ignore(root->get().SetGrow(0));
  Ignore(root->get().SetAlignSelf(AlignSelf::kStart));
  Ignore(root->get().SetFill("menu.fill"));
  Ignore(root->get().SetBorder("menu.border", 1));
  Ignore(root->get().SetPadding(Metric::Units(4)));
  Ignore(root->get().SetMinSize({.width = 160, .height = 0}));
  // Batch 3's menu is at most as wide as the desktop's Menus allow.
  Ignore(root->get().SetMaxSize(Length::Units(480), Length::Auto()));
  Ignore(root->get().SetAlign(Align::kStart));
  const auto label = [](const std::string &text, const char *colour) {
    auto made = std::make_unique<Label>(text);
    Ignore(made->SetFont("font.menu"));
    Ignore(made->SetColour(colour));
    Ignore(made->SetOverflow(Overflow::kEllipsis));
    return made;
  };
  // About Demo, a separator, Quit Demo with a shortcut, one disabled.
  struct Spec {
    std::string title;  // Empty for a separator.
    std::string shortcut;
    bool enabled;
  };
  const std::array<Spec, 4> items{
      Spec{.title = "About Demo", .shortcut = "", .enabled = true},
      Spec{.title = "", .shortcut = "", .enabled = true},
      Spec{.title = "Quit Demo", .shortcut = "Super+Q", .enabled = true},
      Spec{.title = "Hide", .shortcut = "", .enabled = false}};
  for (const Spec &item : items) {
    if (item.title.empty()) {
      const auto row = root->get().Add(std::make_unique<Column>());
      Ignore(row->get().SetAlignSelf(AlignSelf::kStretch));
      Ignore(row->get().SetAlign(Align::kStretch));
      Ignore(row->get().SetHeight(Length::Units(9)));
      Ignore(row->get().SetPadding(Metric::Units(4), Metric::Units(8),
                                   Metric::Units(4), Metric::Units(8)));
      const auto line = row->get().Add(std::make_unique<Box>());
      Ignore(line->get().SetAlignSelf(AlignSelf::kStretch));
      Ignore(line->get().SetHeight(Length::Units(1)));
      Ignore(line->get().SetFill("menu.separator"));
      continue;
    }
    auto content = std::make_unique<Row>();
    Ignore(content->SetGrow(1));
    Ignore(content->SetJustify(Justify::kSpaceBetween));
    Ignore(content->SetGap(Metric::Units(16)));
    Ignore(content->Add(label(item.title, "menu.text")));
    if (!item.shortcut.empty()) {
      // The shortcut gives way last: only the title shrinks first.
      auto shortcut = label(item.shortcut, "menu.shortcut");
      Ignore(shortcut->SetShrink(0));
      Ignore(content->Add(std::move(shortcut)));
    }
    auto button = std::make_unique<Button>("");
    Ignore(button->SetHeight(Length::Units(24)));
    Ignore(button->SetPadding(Metric::Units(0), Metric::Units(12),
                              Metric::Units(0), Metric::Units(12)));
    Ignore(button->SetRadius(Metric::Units(0)));
    Ignore(button->SetAlignSelf(AlignSelf::kStretch));
    Ignore(button->SetFill("menu.item.fill"));
    Ignore(button->SetEnabled(item.enabled));
    Ignore(button->SetContent(std::move(content)));
    Ignore(root->get().Add(std::move(button)));
  }
}

// A message's record as text, what it says of its node but the ids.
std::string Flat(const app::Item &i) {
  return "item(" + i.role + "," + i.label + "," + std::to_string(i.opacity) +
         "," + i.offset_x + "," + i.offset_y + "," + std::to_string(i.x) + "," +
         std::to_string(i.y) + "," + std::to_string(i.width) + "," +
         std::to_string(i.height) + "," + std::to_string(i.min_width) + "," +
         std::to_string(i.min_height) + "," + std::to_string(i.max_width) +
         "," + std::to_string(i.max_height) + "," + std::to_string(i.grow) +
         "," + std::to_string(i.shrink) + "," +
         std::to_string(static_cast<int>(i.align_self)) + ")";
}
std::string Flat(const app::Container &c) {
  return "container(" + c.fill + "," + c.border + "," +
         std::to_string(c.border_width) + "," + c.radius + "," +
         std::to_string(static_cast<int>(c.clip)) + "," + c.padding_top + "," +
         c.padding_right + "," + c.padding_bottom + "," + c.padding_left + ")";
}
std::string Flat(const app::SetBox &m) {
  return "box " + Flat(m.item) + Flat(m.container) +
         std::to_string(static_cast<int>(m.direction)) +
         std::to_string(static_cast<int>(m.justify)) +
         std::to_string(static_cast<int>(m.align)) + "gap=" + m.gap;
}
std::string Flat(const app::SetButton &m) {
  return "button " + Flat(m.item) + Flat(m.container) +
         std::to_string(static_cast<int>(m.direction)) +
         std::to_string(static_cast<int>(m.justify)) +
         std::to_string(static_cast<int>(m.align)) + "gap=" + m.gap +
         " enabled=" + std::to_string(static_cast<int>(m.item.enabled)) +
         " hover=" + std::to_string(static_cast<int>(m.hover_events));
}
std::string Flat(const app::SetText &m) {
  return "text " + Flat(m.item) + m.text + "|" + m.font + "|" + m.colour + "|" +
         std::to_string(static_cast<int>(m.align)) +
         std::to_string(static_cast<int>(m.wrap)) +
         std::to_string(m.max_lines) +
         std::to_string(static_cast<int>(m.overflow));
}

// Each node's record, by its place in the tree as a path of child indexes.
class Scene {
 public:
  void Take(const std::variant<app::NodeAdd, app::SetBox, app::SetButton,
                               app::SetText> &message) {
    std::visit([this](const auto &m) { Add(m); }, message);
  }
  [[nodiscard]] const std::map<std::vector<std::uint32_t>, std::string> &
  Records() const {
    return records_;
  }

 private:
  void Add(const app::NodeAdd &m) {
    auto path = paths_[m.parent];
    path.push_back(children_[m.parent]++);
    paths_[m.node] = path;
    records_[path] += "add kind=" + std::to_string(static_cast<int>(m.kind)) +
                      " row=" + std::to_string(m.row) + ";";
  }
  void Add(const app::SetBox &m) { records_[paths_[m.node]] += Flat(m) + ";"; }
  void Add(const app::SetButton &m) {
    records_[paths_[m.node]] += Flat(m) + ";";
  }
  void Add(const app::SetText &m) { records_[paths_[m.node]] += Flat(m) + ";"; }
  std::map<std::uint32_t, std::vector<std::uint32_t>> paths_;
  std::map<std::uint32_t, std::uint32_t> children_;
  std::map<std::vector<std::uint32_t>, std::string> records_;
};

// The scene of the widget messages among `messages`.
template <typename Messages>
Scene SceneOf(const Messages &messages) {
  Scene scene;
  for (const auto &message : messages) {
    std::visit(
        [&scene](const auto &m) {
          using T = std::decay_t<decltype(m)>;
          if constexpr (std::is_same_v<T, app::NodeAdd> ||
                        std::is_same_v<T, app::SetBox> ||
                        std::is_same_v<T, app::SetButton> ||
                        std::is_same_v<T, app::SetText>) {
            scene.Take(m);
          }
        },
        message);
  }
  return scene;
}

void TestTheWorkersMenuIsTheSceneTheWidgetsSent() {
  Harness harness;
  auto &window = harness.MakeWindow();
  BuildWithWidgets(window);
  Expect(harness.Run({}) == 1);

  const Scene widgets = SceneOf(harness.Platform().Sent());

  auto made = PopUpMenu::Make(
      {{.item = 1, .title = "About Demo", .enabled = true, .shortcut = ""},
       {.item = 0, .title = "", .enabled = true, .shortcut = ""},
       {.item = 2,
        .title = "Quit Demo",
        .enabled = true,
        .shortcut = "Super+Q"},
       {.item = 3, .title = "Hide", .enabled = false, .shortcut = ""}});
  Expect(made.has_value());
  auto menu = std::move(*made);
  const Scene built = SceneOf(menu.Build(1));
  // Equal as a whole, and each difference named when not.
  for (const auto &[path, record] : widgets.Records()) {
    const auto found = built.Records().find(path);
    const bool same = found != built.Records().end() && found->second == record;
    if (!same) {
      std::string at;
      for (const std::uint32_t step : path) {
        at += std::to_string(step) + "/";
      }
      std::string report = "differs at " + at;
      report += "\n  widgets: " + record + "\n  built:   ";
      report += found == built.Records().end() ? "(none)" : found->second;
      std::puts(report.c_str());
    }
    Expect(same);
  }
  Expect(widgets.Records().size() == built.Records().size());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheWorkersMenuIsTheSceneTheWidgetsSent();
  return check_status();
}
