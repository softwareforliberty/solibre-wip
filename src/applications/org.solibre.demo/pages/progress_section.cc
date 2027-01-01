// The Progress bar section: what a bar shows with no value and with one.
#include "pages/progress_section.h"

// jscpd:ignore-start (each file names the headers it uses)
#include <algorithm>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/progress_bar.h>
#include <solibre/toolkit/types.h>

#include "demo_result.h"
#include "pages/section.h"
// jscpd:ignore-end

// The values and sizes are the section's own, as the spec gives them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::All;
using toolkit::Button;
using toolkit::Column;
using toolkit::FirstError;
using toolkit::Label;
using toolkit::Length;
using toolkit::ProgressBar;

// The height of a bar that has no percentage beside it.
constexpr int kBarHeight = 6;
// The width of the names before the bars, so the bars are the same length.
constexpr int kNameWidth = 40;

// Adds a bar 6 high with no value to `parent`.
template <typename Parent>
Result<std::reference_wrapper<ProgressBar>> AddBar(Parent &parent) {
  const auto bar = AddTo(parent, std::make_unique<ProgressBar>());
  if (!bar) {
    return bar;
  }
  if (const auto set = bar->get().SetHeight(Length::Units(kBarHeight)); !set) {
    return std::unexpected(set.error());
  }
  return bar;
}

// Adds a line of the name `name` and a bar at `value`.
Result<void> AddNamed(Column &section, const std::string &name, double value) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  const auto label = AddTo(line->get(), std::make_unique<Label>(name));
  const auto bar = AddBar(line->get());
  if (const auto failed = FirstError(label, bar)) {
    return std::unexpected(*failed);
  }
  return All({label->get().SetWidth(Length::Units(kNameWidth)),
              label->get().SetShrink(0), bar->get().SetGrow(1),
              bar->get().SetValue(value)});
}

// Adds a bar at `value` that shows it as a percentage of `places`, as high as
// its label.
Result<std::reference_wrapper<ProgressBar>> AddPercentage(Column &section,
                                                          double value,
                                                          int places) {
  const auto bar = AddTo(section, std::make_unique<ProgressBar>());
  if (!bar) {
    return bar;
  }
  if (const auto set = All({bar->get().SetPercentagePlaces(places),
                            bar->get().SetPercentageShown(true),
                            bar->get().SetValue(value)});
      !set) {
    return std::unexpected(set.error());
  }
  return bar;
}

// The bar the two buttons move, and its value in tenths.
struct Moved {
  ProgressBar *bar = nullptr;
  int tenths = 5;
};

// Moves the bar by `by` tenths, stopping at its ends.
void Move(Moved &moved, int by) {
  moved.tenths = std::clamp(moved.tenths + by, 0, 10);
  [[maybe_unused]] const auto set = moved.bar->SetValue(moved.tenths / 10.0);
}

// Adds the bar at 50% and the `Less` and `More` buttons that move it.
Result<void> AddMoved(Column &section) {
  const auto bar = AddPercentage(section, 0.5, 0);
  const auto line = AddLine(section);
  if (const auto failed = FirstError(bar, line)) {
    return std::unexpected(*failed);
  }
  const auto less = AddTo(line->get(), std::make_unique<Button>("Less"));
  const auto more = AddTo(line->get(), std::make_unique<Button>("More"));
  if (const auto failed = FirstError(less, more)) {
    return std::unexpected(*failed);
  }
  const auto moved = std::make_shared<Moved>(Moved{.bar = &bar->get()});
  less->get().OnClicked([moved] { Move(*moved, -1); });
  more->get().OnClicked([moved] { Move(*moved, 1); });
  return All({less->get().SetShrink(0), more->get().SetShrink(0)});
}

}  // namespace

Result<void> AddProgressBars(Column &section) {
  if (const auto running = AddBar(section); !running) {
    return std::unexpected(running.error());
  }
  if (const auto named =
          All({AddNamed(section, "0%", 0), AddNamed(section, "50%", 0.5),
               AddNamed(section, "100%", 1)});
      !named) {
    return named;
  }
  const auto whole = AddPercentage(section, 1.0 / 3, 0);
  const auto places = AddPercentage(section, 1.0 / 3, 2);
  if (const auto failed = FirstError(whole, places)) {
    return std::unexpected(*failed);
  }
  return AddMoved(section);
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
