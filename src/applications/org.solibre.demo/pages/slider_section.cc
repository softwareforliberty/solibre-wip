// The Slider section: each slider beside its label, and what `Volume` says.
#include "pages/slider_section.h"

// jscpd:ignore-start (each file names the headers it uses)
#include <cmath>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/slider.h>
#include <solibre/toolkit/types.h>

#include "core/demo_state.h"
#include "demo_result.h"
#include "pages/section.h"
// jscpd:ignore-end

// The numbers are the section's own, as the spec gives them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::Align;
using toolkit::All;
using toolkit::Column;
using toolkit::Container;
using toolkit::FirstError;
using toolkit::Label;
using toolkit::Length;
using toolkit::Orientation;
using toolkit::Row;
using toolkit::Slider;
using toolkit::TickMarkColor;
using toolkit::TickMarkLonger;
using toolkit::TickMarkSides;
using toolkit::TickMarkSize;
using toolkit::TickMarkThickness;

constexpr int kVerticalHeight = 120;

// Adds to `box` a label `name` and `made`, which the label names.
Result<std::reference_wrapper<Slider>> AddLabelled(
    Container &box, const std::string &name,
    Result<std::unique_ptr<Slider>> made) {
  if (!made) {
    return std::unexpected(made.error());
  }
  const auto label = AddTo(box, std::make_unique<Label>(name));
  const auto slider = AddTo(box, std::move(*made));
  if (const auto failed = FirstError(label, slider)) {
    return std::unexpected(*failed);
  }
  if (const auto set =
          All({label->get().SetShrink(0), label->get().SetFor(slider->get()),
               slider->get().SetShrink(0)});
      !set) {
    return std::unexpected(set.error());
  }
  return slider;
}

// Adds to a line of its own a label `name` and `made`, which the label names.
Result<std::reference_wrapper<Slider>> AddSlider(
    Column &section, const std::string &name,
    Result<std::unique_ptr<Slider>> made) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  return AddLabelled(line->get(), name, std::move(made));
}

// Adds to `line` an upright slider at `value` of 100, its label above it.
Result<std::reference_wrapper<Slider>> AddUpright(Row &line,
                                                  const std::string &name,
                                                  double value) {
  const auto column = AddTo(line, std::make_unique<Column>());
  if (!column) {
    return std::unexpected(column.error());
  }
  const auto slider = AddLabelled(
      column->get(), name, Slider::Make(0, 100, value, Orientation::kVertical));
  if (!slider) {
    return slider;
  }
  if (const auto set = All(
          {column->get().SetAlign(Align::kCentre), column->get().SetShrink(0),
           slider->get().SetHeight(Length::Units(kVerticalHeight))});
      !set) {
    return std::unexpected(set.error());
  }
  return slider;
}

// The three sliders across with tick marks: every 10 percent; every 10, which
// is its step too; and a list of marks that the knob is locked to, which shows
// that the choices of look combine.
Result<void> AddMarked(Column &section) {
  const auto plain = AddSlider(section, "Tick marks", Slider::Make(0, 100, 45));
  const auto stepped =
      AddSlider(section, "Tick marks, step", Slider::Make(0, 100, 50));
  const auto locked =
      AddSlider(section, "Tick marks, locked", Slider::Make(0, 100, 50));
  if (const auto failed = FirstError(plain, stepped, locked)) {
    return std::unexpected(*failed);
  }
  Slider &marks = locked->get();
  return All({plain->get().SetTickMarks(), stepped->get().SetStep(10),
              stepped->get().SetTickMarkInterval(10),
              marks.SetTickMarkValues({0, 10, 50, 100}),
              marks.SetLocksToTickMarks(true),
              marks.SetTickMarkSides(TickMarkSides::kBoth),
              marks.SetTickMarkLonger(TickMarkLonger::kNone),
              marks.SetTickMarkSize(TickMarkSize::kCompact),
              marks.SetTickMarkThickness(TickMarkThickness::k2),
              marks.SetTickMarkColor(TickMarkColor::kMedium)});
}

// The upright sliders with tick marks, side by side, on a line of their own so
// that none is cut off in the narrowest window.
Result<void> AddMarkedUprights(Column &section) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  const auto plain = AddUpright(line->get(), "Vertical marks", 40);
  const auto stepped = AddUpright(line->get(), "Vertical marks, step", 50);
  if (const auto failed = FirstError(plain, stepped)) {
    return std::unexpected(*failed);
  }
  return All({plain->get().SetTickMarkInterval(25), stepped->get().SetStep(10),
              stepped->get().SetTickMarkInterval(10)});
}

// The upright sliders without tick marks, side by side.
Result<void> AddUprights(Column &section) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  const auto plain = AddUpright(line->get(), "Vertical", 40);
  const auto stepped = AddUpright(line->get(), "Vertical step", 50);
  const auto disabled = AddUpright(line->get(), "Vertical disabled", 40);
  if (const auto failed = FirstError(plain, stepped, disabled)) {
    return std::unexpected(*failed);
  }
  return All({stepped->get().SetStep(25), disabled->get().SetEnabled(false)});
}

}  // namespace

Result<void> AddSliders(Column &section) {
  const auto volume = AddSlider(section, "Volume", Slider::Make(0, 100, 40));
  const auto caption = AddCaption(section, DemoState::Caption("Volume", "40"));
  const auto stepped = AddSlider(section, "Step", Slider::Make(0, 100, 50));
  const auto disabled =
      AddSlider(section, "Disabled", Slider::Make(0, 100, 40));
  const auto marked = AddMarked(section);
  const auto uprights = AddUprights(section);
  const auto marked_uprights = AddMarkedUprights(section);
  if (const auto failed = FirstError(volume, caption, stepped, disabled, marked,
                                     uprights, marked_uprights)) {
    return std::unexpected(*failed);
  }
  Label *const said = &caption->get();
  volume->get().OnChanged([said](double value) {
    [[maybe_unused]] const auto set = said->SetText(
        DemoState::Caption("Volume", std::to_string(std::lround(value))));
  });
  return All({stepped->get().SetStep(25), disabled->get().SetEnabled(false)});
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
