// The number field: a text field with an up and a down button (basic-widgets
// R20 to R29).
#include <solibre/toolkit/number_field.h>

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/looks.h"
#include "core/node_state.h"
#include "core/number_field_model.h"
#include "core/ports.h"
#include "core/widget_node.h"
#include "parts.h"

namespace solibre::toolkit {

namespace {

// The number field's size, the space before its buttons, and a button's size.
constexpr std::int32_t kWidth = 120;
constexpr std::int32_t kHeight = 36;
constexpr std::int32_t kButtonWidth = 24;
constexpr std::int32_t kButtonHeight = kHeight / 2;
constexpr const char *kButtonGap = "4";
// The most characters the user may type.
constexpr int kMostTyped = 32;
// The X11 keysyms that step (R23).
constexpr std::uint32_t kUpKey = 0xff52;
constexpr std::uint32_t kDownKey = 0xff54;

// A row of the field and the buttons.
detail::Properties NumberFieldLook() {
  detail::Properties look = detail::BoxLook(detail::Axis::kRow);
  look.item.width = kWidth;
  look.item.height = kHeight;
  look.gap = kButtonGap;
  return look;
}

// A button of `text` that assistive tools read as `name`, one above the other
// in the number field's height.
std::unique_ptr<Button> StepButton(const std::string &text,
                                   const std::string &name) {
  auto button = std::make_unique<Button>(text);
  Ignore(button->SetLabel(name));
  Ignore(button->SetWidth(Length::Units(kButtonWidth)));
  Ignore(button->SetHeight(Length::Units(kButtonHeight)));
  Ignore(button->SetPadding(Metric::Units(0), Metric::Units(0),
                            Metric::Units(0), Metric::Units(0)));
  return button;
}

}  // namespace

// What the number field holds beside its node.
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct NumberField::State {
  // Steps on a press or repeat of Up or Down with no modifier held: whether it
  // took `key`. The release is taken too, with whatever is held by then.
  bool TakeKey(const Key &key) {
    if (!key.pressed) {
      return taken.erase(key.keysym) != 0;
    }
    if ((key.keysym != kUpKey && key.keysym != kDownKey) ||
        !key.modifiers.IsNone()) {
      // A new press that goes on has a release that goes on too, whatever
      // release of an earlier one never came.
      if (!key.repeat) {
        taken.erase(key.keysym);
      }
      return false;
    }
    taken.insert(key.keysym);
    // Last, as the app's handler may destroy the number field.
    Report(model.Step(key.keysym == kUpKey ? detail::StepDirection::kUp
                                           : detail::StepDirection::kDown));
    return true;
  }

  // Shows what a commit or a step left, and tells the app when `changed` says
  // the value is new. The app's handler comes last, since it may destroy the
  // number field, and this with it.
  void Report(bool changed) const {
    Refresh();
    const auto handler = on_changed;
    if (changed && handler) {
      handler(model.Value());
    }
  }

  // Steps the way of `button`, on a click of it. The app doesn't check that a
  // clicked button is enabled and shown, so a click sent before it was
  // disabled or hidden still arrives.
  void Click(const Button &button, detail::StepDirection direction) {
    if (detail::Parts::Node(button).State().HearsInput()) {
      Report(model.Step(direction));
    }
  }

  // Shows what a commit, a step or the app's set left, and lets each button
  // step while it can. The typing before it is not undone over it (R28).
  void Refresh() const {
    detail::Parts::ForgetTyping(*field);
    Ignore(field->SetText(model.Text()));
    Enable();
  }

  // Lets each button step while the model can.
  void Enable() const {
    Ignore(up->SetEnabled(model.CanStep(detail::StepDirection::kUp)));
    Ignore(down->SetEnabled(model.CanStep(detail::StepDirection::kDown)));
  }

  detail::NumberFieldModel model;
  std::unique_ptr<TextField> field = std::make_unique<TextField>();
  std::unique_ptr<Column> buttons = std::make_unique<Column>();
  // The buttons, which `buttons` owns.
  Button *up = nullptr;
  Button *down = nullptr;
  std::function<void(double)> on_changed;
  // The keys whose press stepped, whose release is the number field's too.
  std::set<std::uint32_t> taken;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

NumberField::NumberField()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  NumberFieldLook())),
      state_(std::make_unique<State>()) {
  NameClass("NumberField");
  Ignore(state_->field->SetGrow(1));
  Ignore(state_->field->SetMaxLength(kMostTyped));
  state_->field->SetJoinsUndo(false);
  state_->up =
      &state_->buttons->Add(StepButton("\xE2\x96\xB2", "Increase"))->get();
  state_->down =
      &state_->buttons->Add(StepButton("\xE2\x96\xBC", "Decrease"))->get();
  state_->Refresh();
  state_->field->OnSubmitted(
      [this] { state_->Report(state_->model.Commit()); });
  state_->field->OnFocusChanged([this](bool focused) {
    if (!focused) {
      state_->Report(state_->model.Commit());
    }
  });
  state_->up->OnClicked(
      [this] { state_->Click(*state_->up, detail::StepDirection::kUp); });
  state_->down->OnClicked(
      [this] { state_->Click(*state_->down, detail::StepDirection::kDown); });
  // The field's edits are the typed text, which the field keeps as typed.
  detail::Parts::Node(*state_->field)
      .OnEdited([this](const std::string &text) -> std::optional<std::string> {
        state_->model.Typed(text);
        state_->Enable();
        return std::nullopt;
      });
  Ignore(detail::Parts::Join(*this, *state_->field));
  Ignore(detail::Parts::Join(*this, *state_->buttons));
  // The field is what a linked label and `SetLabel` name and focus, and the
  // one Tab stop, which keeps the buttons out of the Tab order.
  Node().SetInputNode(detail::Parts::Node(*state_->field).State());
  Node().SetNameNode(detail::Parts::Node(*state_->field).State());
  Ignore(detail::Parts::SetFocusStop(*this, state_->field.get()));
  Node().SetFocusKeyTaker([this](const Key &key, detail::TimePoint /*now*/) {
    return state_->TakeKey(key);
  });
}

NumberField::~NumberField() { LeaveParent(); }

std::expected<void, Error> NumberField::SetRange(
    const NumberFieldRange &range) {
  if (const auto set = state_->model.SetRange(range.least, range.greatest,
                                              range.step, range.places);
      !set) {
    return set;
  }
  state_->Refresh();
  return {};
}

std::expected<void, Error> NumberField::SetValue(double value) {
  if (const auto set = state_->model.SetValue(value); !set) {
    return set;
  }
  state_->Refresh();
  return {};
}

double NumberField::Value() const { return state_->model.Value(); }

void NumberField::OnChanged(std::function<void(double)> handler) {
  state_->on_changed = std::move(handler);
}

void NumberField::Focus() { state_->field->Focus(); }

void NumberField::SetFirstFocus(bool first) {
  state_->field->SetFirstFocus(first);
}

}  // namespace solibre::toolkit
