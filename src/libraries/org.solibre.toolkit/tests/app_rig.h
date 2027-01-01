// What an app's render tests over the whole worker share, so they name no
// protocol header: the keys, pointer and menu picks that a user makes, the
// windows and texts the app asked for, and the checks every window is held
// to. It sits beside `loopback_platform.h`, whose rig it adds to.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_APP_RIG_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_APP_RIG_H_

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "loopback_platform.h"
#include "menu_lists.h"
#include "scene/grid_geometry.h"

// The numbers are ids, sizes and keysyms.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::toolkit::testing {

inline constexpr std::uint32_t kReturnKey = 0xff0d;
inline constexpr std::uint32_t kEscapeKey = 0xff1b;
inline constexpr std::uint32_t kBackSpaceKey = 0xff08;
inline constexpr int kScreenWidth = 1280;
inline constexpr int kScreenHeight = 720;

/// The stage of an app started from `bundle`: one display at scale 1.
inline StageOptions AppStage(const std::string &bundle, double scale = 1) {
  return StageOptions{.scale = scale,
                      .desktop = false,
                      .bundle = bundle,
                      .screen_width = kScreenWidth,
                      .screen_height = kScreenHeight};
}

/// Makes the rig settle the worker each turn and keep the frames it draws.
template <typename Rig>
void KeepFrames(Rig &rig) {
  rig.joined.loop->WhenIdle([&rig] { return rig.Worker().Settle(); });
  rig.Worker().KeepFrames();
}

/// Gives `window` the keyboard focus.
template <typename Rig>
void FocusWindow(Rig &rig, std::uint32_t window) {
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Focus{.window = window, .focused = true})
             .has_value());
}

/// A key of `window`, with the text it makes.
template <typename Rig>
void PressKey(Rig &rig, std::uint32_t window, std::uint32_t keysym,
              const std::string &text = "") {
  const worker_if::Key key{
      .window = window, .keysym = keysym, .text = text, .pressed = true};
  Expect(rig.Worker().Core().OnCore(key).has_value());
}

/// The release of a key of `window`.
template <typename Rig>
void ReleaseKey(Rig &rig, std::uint32_t window, std::uint32_t keysym) {
  const worker_if::Key key{.window = window, .keysym = keysym, .text = ""};
  Expect(rig.Worker().Core().OnCore(key).has_value());
}

/// Super+Z in `window`: the left Super key, then Z.
template <typename Rig>
void PressUndoChord(Rig &rig, std::uint32_t window) {
  constexpr std::uint32_t kSuperLeftKey = 0xffeb;
  constexpr std::uint32_t kLetterZ = 0x7a;
  PressKey(rig, window, kSuperLeftKey);
  PressKey(rig, window, kLetterZ, "z");
}

/// Gives `window` the focus, then types each character of `text` as a key.
template <typename Rig>
void TypeInto(Rig &rig, std::uint32_t window, const std::string &text) {
  FocusWindow(rig, window);
  for (const char each : text) {
    PressKey(rig, window, static_cast<std::uint32_t>(each),
             std::string(1, each));
  }
}

/// The close button of `window`.
template <typename Rig>
void PressCloseButton(Rig &rig, std::uint32_t window) {
  Expect(rig.Worker().Core().OnCore(worker_if::Close{window}).has_value());
}

/// The system asking the app to open the file at `path`.
template <typename Rig>
void AskToOpen(Rig &rig, const std::string &path) {
  Expect(rig.Worker().Core().OnCore(worker_if::Open{path}).has_value());
}

/// The system asking the app to quit.
template <typename Rig>
void AskToQuit(Rig &rig) {
  Expect(rig.Worker().Core().OnCore(worker_if::Quit{}).has_value());
}

/// Picks the item titled `title` of the last menu the app set that has one.
template <typename Rig>
void PickMenuItem(Rig &rig, const std::string &title) {
  std::optional<std::uint32_t> found;
  for (const auto &set : GatheredMenus(rig.Loop().Sent())) {
    for (const auto &item : set.items) {
      if (item.title == title) {
        found = item.item;
      }
    }
  }
  Expect(found.has_value());
  if (found) {
    Expect(rig.Worker().Core().OnCore(worker_if::Picked{*found}).has_value());
  }
}

/// The nodes of `kind` the app added to `window`, in order.
template <typename Rig>
std::vector<std::uint32_t> NodesOf(const Rig &rig, app::NodeKind kind,
                                   std::uint32_t window) {
  std::vector<std::uint32_t> nodes;
  for (const auto &add : Sent<app::NodeAdd>(rig)) {
    if (add.kind == kind && add.window == window) {
      nodes.push_back(add.node);
    }
  }
  return nodes;
}

/// The text the app last gave the field `node`, empty when it gave none.
template <typename Rig>
std::string FieldText(const Rig &rig, std::uint32_t node) {
  std::string text;
  for (const auto &set : Sent<app::SetField>(rig)) {
    if (set.node == node) {
      text = set.text;
    }
  }
  return text;
}

/// Whether some text the app set says `text` somewhere in it.
template <typename Rig>
bool SaidContaining(const Rig &rig, const std::string &text) {
  const auto sets = Sent<app::SetText>(rig);
  return std::ranges::any_of(sets, [&text](const auto &set) {
    return set.text.find(text) != std::string::npos;
  });
}

/// The text the app last set on each text node it added to `window`, in node
/// order.
template <typename Rig>
std::vector<std::string> TextsShownIn(const Rig &rig, std::uint32_t window) {
  std::vector<std::string> texts;
  for (const std::uint32_t node : NodesOf(rig, app::NodeKind::kText, window)) {
    std::string text;
    for (const auto &set : Sent<app::SetText>(rig)) {
      if (set.node == node) {
        text = set.text;
      }
    }
    texts.push_back(text);
  }
  return texts;
}

/// The box of the cell `row`, `column` of the first grid of `window`, laid
/// out at `size`, in units from the window's content box.
template <typename Rig>
display::RectF GridCellBox(Rig &rig, std::uint32_t window,
                           const display::SizeD &size, std::uint32_t row,
                           std::uint32_t column) {
  const auto grids = NodesOf(rig, app::NodeKind::kGrid, window);
  Expect(!grids.empty());
  if (grids.empty()) {
    return {};
  }
  const auto layout =
      rig.Worker().Laid(rig.Loop().Mirror().Committed(window)->tree, size);
  const display::RectF grid = BoxOf(layout, grids.front());
  const display::scene::GridBox cell =
      display::scene::CellBox({.row = row, .column = column});
  return {.x = grid.x + cell.x,
          .y = grid.y + cell.y,
          .width = cell.width,
          .height = cell.height};
}

/// The titles of the windows the app made, in order.
template <typename Rig>
std::vector<std::string> WindowTitles(const Rig &rig) {
  std::vector<std::string> titles;
  for (const auto &create : Sent<app::CreateWindow>(rig)) {
    titles.push_back(create.title);
  }
  return titles;
}

/// The last title set for `window`, or the title it was made with.
template <typename Rig>
std::string TitleOf(const Rig &rig, std::uint32_t window) {
  std::string title;
  for (const auto &message : rig.Loop().Sent()) {
    if (const auto *create = std::get_if<app::CreateWindow>(&message)) {
      title = create->window == window ? create->title : title;
    } else if (const auto *set = std::get_if<app::SetTitle>(&message)) {
      title = set->window == window ? set->title : title;
    }
  }
  return title;
}

/// How many windows the app destroyed.
template <typename Rig>
std::size_t WindowsDestroyed(const Rig &rig) {
  return Sent<app::DestroyWindow>(rig).size();
}

/// The one window the app asked the display to create, as its size and
/// whether the user may resize it; a failed check when it asked for another
/// number.
struct CreatedWindow {
  std::string title;
  int width = 0;
  int height = 0;
  int minimum_width = 0;
  int minimum_height = 0;
  bool resizable = false;
};

template <typename Rig>
CreatedWindow TheCreatedWindow(const Rig &rig) {
  const auto creates = Sent<app::CreateWindow>(rig);
  Expect(creates.size() == 1);
  CreatedWindow made;
  if (!creates.empty()) {
    const auto &create = creates.front();
    made = {create.title,     create.width,      create.height,
            create.min_width, create.min_height, create.resizable};
  }
  return made;
}

/// Makes every window the display allows, so that it refuses the next.
template <typename Rig>
void FillTheDisplayWithWindows(Rig &rig) {
  const Size small{.width = 64, .height = 64};
  while (rig.joined.application.CreateWindow("w", small, {.minimum = small})
             .has_value()) {
  }
}

/// A click on the button holding `text` in `window`, laid out at `size`.
template <typename Rig>
void ClickButton(Rig &rig, std::uint32_t window, const display::SizeD &size,
                 const std::string &text) {
  const auto &tree = rig.Loop().Mirror().Committed(window)->tree;
  const auto layout = rig.Worker().Laid(tree, size);
  const std::uint32_t button = ButtonWith(rig.Loop(), text);
  Expect(button != 0);
  FocusAndClick(rig.Worker(), BoxOf(layout, button), window);
}

}  // namespace solibre::toolkit::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_APP_RIG_H_
