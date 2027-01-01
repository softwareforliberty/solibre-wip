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
using toolkit::All;
using toolkit::Column;
using toolkit::FirstError;
using toolkit::Label;
using toolkit::Length;
using toolkit::Slider;

constexpr int kVerticalHeight = 120;

// Adds to a line of its own a label `name` and `made`, which the label names.
Result<std::reference_wrapper<Slider>> AddSlider(
    Column &section, const std::string &name,
    Result<std::unique_ptr<Slider>> made) {
  const auto line = AddLine(section);
  if (const auto failed = FirstError(line, made)) {
    return std::unexpected(*failed);
  }
  const auto label = AddTo(line->get(), std::make_unique<Label>(name));
  const auto slider = AddTo(line->get(), std::move(*made));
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

}  // namespace

Result<void> AddSliders(Column &section) {
  const auto volume = AddSlider(section, "Volume", Slider::Make(0, 100, 40));
  const auto caption = AddCaption(section, DemoState::Caption("Volume", "40"));
  const auto stepped = AddSlider(section, "Step", Slider::Make(0, 100, 50));
  const auto disabled =
      AddSlider(section, "Disabled", Slider::Make(0, 100, 40));
  const auto vertical =
      AddSlider(section, "Vertical",
                Slider::Make(0, 100, 40, toolkit::Orientation::kVertical));
  if (const auto failed =
          FirstError(volume, caption, stepped, disabled, vertical)) {
    return std::unexpected(*failed);
  }
  Label *const said = &caption->get();
  volume->get().OnChanged([said](double value) {
    [[maybe_unused]] const auto set = said->SetText(
        DemoState::Caption("Volume", std::to_string(std::lround(value))));
  });
  return All({stepped->get().SetStep(25), disabled->get().SetEnabled(false),
              vertical->get().SetHeight(Length::Units(kVerticalHeight))});
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
