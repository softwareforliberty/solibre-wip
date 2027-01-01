// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/checkbox.h>
#include <solibre/toolkit/radio_group.h>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/display_text.h"
#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/radio_select.h"
#include "core/radio_step.h"
#include "core/widget_node.h"
#include "core/window_model.h"
#include "parts.h"

namespace solibre::toolkit {

namespace {

using detail::edit::ChoiceMark;

// The most bytes of a checkbox's text, and of a radio option's text, and the
// fewest and most options of a group (toolkit-showcase Limits).
constexpr std::size_t kMostCheckboxText = 4096;
constexpr std::size_t kMostOptionText = 255;
constexpr std::size_t kLeastOptions = 2;
constexpr std::size_t kMostOptions = 16;

ChoiceMark MarkOf(CheckState state) {
  switch (state) {
    case CheckState::kOn:
      return ChoiceMark::kOn;
    case CheckState::kMixed:
      return ChoiceMark::kMixed;
    case CheckState::kOff:
      break;
  }
  return ChoiceMark::kOff;
}

CheckState CheckOf(ChoiceMark mark) {
  switch (mark) {
    case ChoiceMark::kOn:
      return CheckState::kOn;
    case ChoiceMark::kMixed:
      return CheckState::kMixed;
    case ChoiceMark::kOff:
      break;
  }
  return CheckState::kOff;
}

// Whether `texts` are the options of a group: 2 to 16, each of 1 to 255 bytes
// of display text.
bool OptionsFit(const std::vector<std::string> &texts) {
  return texts.size() >= kLeastOptions && texts.size() <= kMostOptions &&
         std::ranges::all_of(texts, [](const std::string &text) {
           return !text.empty() && text.size() <= kMostOptionText &&
                  detail::IsDisplayText(text);
         });
}

// Gives the choice node `choice` the text widget `text` as its one child,
// styled as a choice's text. Built outside a window, this breaks no rule.
void AdoptText(detail::WidgetNode &choice, const Label &text,
               const std::string &of) {
  [[maybe_unused]] const auto styled = detail::edit::Restyle(
      detail::Parts::Node(text).State(), detail::ChoiceTextLook(of));
  [[maybe_unused]] const auto joined =
      choice.State().Adopt(detail::Parts::Node(text).State());
}

}  // namespace

Checkbox::Checkbox(const std::string &text)
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kChoice, detail::ChoiceLook(text, false))),
      text_(std::make_unique<Label>(text)) {
  NameClass("Checkbox");
  AdoptText(Node(), *text_, text);
  Node().ReadState([this] { return static_cast<std::size_t>(State()); });
}

Checkbox::~Checkbox() { LeaveParent(); }

std::expected<void, Error> Checkbox::SetText(std::string text) {
  if (text.size() > kMostCheckboxText || !detail::IsDisplayText(text)) {
    return std::unexpected(Error::kOutOfRange);
  }
  const std::string previous = text_->Text();
  return detail::edit::SetButtonLabelAndText(
      Node().State(), std::move(text), previous,
      [this](std::string next) { return text_->SetText(std::move(next)); });
}

std::expected<void, Error> Checkbox::SetState(CheckState state) {
  const auto set = detail::edit::SetChoiceMark(Node().State(), MarkOf(state));
  if (set) {
    Node().NoteKnown(static_cast<std::size_t>(state));
  }
  return set;
}

CheckState Checkbox::State() const {
  return CheckOf(detail::edit::ChoiceMarkOf(Node().State()));
}

void Checkbox::OnToggled(std::function<void(CheckState)> handler) {
  Node().OnFlipped([this, handler = std::move(handler)](bool /*on*/) {
    if (handler) {
      handler(State());
    }
  });
}

namespace detail {

// One option of a radio group: a choice node of the radio shape holding its
// text.
class RadioOption final : public Widget {
 public:
  explicit RadioOption(const std::string &text)
      : Widget(std::make_unique<WidgetNode>(Kind::kChoice,
                                            ChoiceLook(text, true))),
        text_(std::make_unique<Label>(text)) {
    NameClass("RadioOption");
    AdoptText(Node(), *text_, text);
  }
  RadioOption(const RadioOption &) = delete;
  RadioOption &operator=(const RadioOption &) = delete;
  RadioOption(RadioOption &&) = delete;
  RadioOption &operator=(RadioOption &&) = delete;
  ~RadioOption() override { LeaveParent(); }

  using Widget::Node;

 private:
  std::unique_ptr<Label> text_;
};

namespace {

// The mark of the option at `each` while the one at `selected` is on.
ChoiceMark MarkAt(std::size_t each, std::size_t selected) {
  return each == selected ? ChoiceMark::kOn : ChoiceMark::kOff;
}

// The messages that selecting the option at `selected` adds to the turn.
std::size_t RoomToSelect(
    const std::vector<std::unique_ptr<RadioOption>> &options,
    std::size_t selected) {
  std::size_t needed = 0;
  for (std::size_t each = 0; each < options.size(); ++each) {
    const NodeState &option = options.at(each)->Node().State();
    if (edit::ChoiceMarkOf(option) != MarkAt(each, selected)) {
      needed += option.RecordRoom();
    }
  }
  return needed;
}

}  // namespace
}  // namespace detail

RadioGroup::RadioGroup()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  detail::RadioGroupLook())) {
  NameClass("RadioGroup");
  Node().ReadState([this] { return Selected(); });
  Node().OnFlipped([this](bool /*on*/) {
    // A copy, so that the handler may destroy its group.
    if (const auto handler = on_selected_) {
      handler(Selected());
    }
  });
  // The arrows of a focused option, which count from the selected one
  // (controls-state-in-app-part-1 R11).
  Node().OnBoxKey([this](const Key &key) {
    const int step = detail::RadioStepOf(key.keysym);
    if (step == 0) {
      return false;
    }
    std::vector<bool> enabled;
    enabled.reserve(options_.size());
    for (const auto &option : options_) {
      enabled.push_back(option->Node().State().HearsInput());
    }
    const std::size_t next = detail::NextOption(enabled, Selected(), step);
    detail::SelectOption(options_.at(next)->Node().State(),
                         detail::SelectedBy::kKey);
    return true;
  });
}

RadioGroup::~RadioGroup() { LeaveParent(); }

std::expected<std::unique_ptr<RadioGroup>, Error> RadioGroup::Make(
    const std::vector<std::string> &texts) {
  if (!OptionsFit(texts)) {
    return std::unexpected(Error::kOutOfRange);
  }
  std::unique_ptr<RadioGroup> group(new RadioGroup());
  for (const std::string &text : texts) {
    if (const auto added = group->AddOption(text); !added) {
      return std::unexpected(added.error());
    }
  }
  if (const auto first = group->SetSelected(0); !first) {
    return std::unexpected(first.error());
  }
  return group;
}

std::expected<void, Error> RadioGroup::AddOption(const std::string &text) {
  auto option = std::make_unique<detail::RadioOption>(text);
  if (const auto joined = detail::Parts::Join(*this, *option); !joined) {
    return joined;
  }
  Node().AddFocusNode(option->Node().State());
  options_.push_back(std::move(option));
  return {};
}

std::expected<void, Error> RadioGroup::SetSelected(std::size_t index) {
  if (index >= options_.size()) {
    return std::unexpected(Error::kOutOfRange);
  }
  const bool moves = index != Selected();
  // A move changes two options. Both must fit, as a set refused between them
  // would leave the group half changed (controls-state-in-app-part-1 R10).
  if (const std::size_t needed = detail::RoomToSelect(options_, index);
      needed > 0) {
    if (const auto room = detail::edit::CheckRoom(Node().State(), needed);
        !room) {
      return room;
    }
  }
  for (std::size_t each = 0; each < options_.size(); ++each) {
    if (const auto set = detail::edit::SetChoiceMark(
            options_.at(each)->Node().State(), detail::MarkAt(each, index));
        !set) {
      return set;
    }
  }
  Node().NoteKnown(index);
  if (detail::WindowModel *window = Node().State().Window(); window && moves) {
    window->MoveFocusWithin(Node().State(), options_.at(index)->Node().State(),
                            false);
  }
  return {};
}

std::size_t RadioGroup::Selected() const {
  const auto selected = std::ranges::find_if(options_, [](const auto &option) {
    return detail::edit::ChoiceMarkOf(option->Node().State()) ==
           ChoiceMark::kOn;
  });
  return selected == options_.end()
             ? 0
             : static_cast<std::size_t>(selected - options_.begin());
}

void RadioGroup::OnSelected(std::function<void(std::size_t)> handler) {
  on_selected_ = std::move(handler);
}

}  // namespace solibre::toolkit
