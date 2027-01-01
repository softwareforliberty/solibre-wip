// The Number field section: number fields of different ranges.
#include "pages/number_field_section.h"

// jscpd:ignore-start (each file names the headers it uses)
#include <cmath>
#include <expected>
#include <functional>
#include <memory>
#include <string>

#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/number_field.h>
#include <solibre/toolkit/row.h>

#include "core/demo_state.h"
#include "demo_result.h"
#include "pages/section.h"
// jscpd:ignore-end

// The ranges and values are the section's own, as the spec gives them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::All;
using toolkit::Column;
using toolkit::FirstError;
using toolkit::Label;
using toolkit::NumberField;
using toolkit::NumberFieldRange;

// Adds a line of a number field of `range` at `value`, which takes no first
// focus.
Result<std::reference_wrapper<NumberField>> AddField(
    toolkit::Row &line, const NumberFieldRange &range, double value) {
  const auto field = AddTo(line, std::make_unique<NumberField>());
  if (!field) {
    return field;
  }
  field->get().SetFirstFocus(false);
  if (const auto set =
          All({field->get().SetRange(range), field->get().SetValue(value),
               field->get().SetShrink(0)});
      !set) {
    return std::unexpected(set.error());
  }
  return field;
}

// What the whole number field's caption says of `value`.
std::string Said(double value) {
  return DemoState::Caption("Value", std::to_string(std::lround(value)));
}

// Adds the whole number field and the caption that says its value.
Result<void> AddWhole(Column &section) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  constexpr double kStart = 10;
  const auto field = AddField(line->get(), {}, kStart);
  const auto caption = AddCaption(section, Said(kStart));
  if (const auto failed = FirstError(field, caption)) {
    return std::unexpected(*failed);
  }
  Label *const said = &caption->get();
  field->get().OnChanged([said](double value) {
    [[maybe_unused]] const auto set = said->SetText(Said(value));
  });
  // No label shows beside it, so this is what assistive tools read.
  return field->get().SetLabel("Number");
}

// Adds a line of the label `name` and a number field of `range` at `value`,
// which the label names.
Result<std::reference_wrapper<NumberField>> AddNamed(
    Column &section, const std::string &name, const NumberFieldRange &range,
    double value) {
  const auto line = AddNamedLine(section, name);
  if (!line) {
    return std::unexpected(line.error());
  }
  const auto field = AddField(line->row.get(), range, value);
  if (!field) {
    return field;
  }
  if (const auto set = line->label.get().SetFor(field->get()); !set) {
    return std::unexpected(set.error());
  }
  return field;
}

}  // namespace

Result<void> AddNumberFields(Column &section) {
  if (const auto whole = AddWhole(section); !whole) {
    return whole;
  }
  const auto decimals = AddNamed(
      section, "Decimals", {.greatest = 1, .step = 0.05, .places = 2}, 0.5);
  const auto limit = AddNamed(section, "At its limit", {.greatest = 10}, 10);
  const auto disabled = AddNamed(section, "Disabled", {}, 10);
  if (const auto failed = FirstError(decimals, limit, disabled)) {
    return std::unexpected(*failed);
  }
  return disabled->get().SetEnabled(false);
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
