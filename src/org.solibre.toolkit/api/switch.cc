#include <solibre/toolkit/switch.h>

#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"

namespace solibre::toolkit {

namespace detail {

// The switch node of a `Switch`, which the worker draws and flips. It is the
// widget the app's flips and sets of the switch go through.
class SwitchTrack final : public Widget {
 public:
  explicit SwitchTrack(const std::string &text)
      : Widget(std::make_unique<WidgetNode>(Kind::kSwitch,
                                            SwitchTrackLook(text))) {}
  SwitchTrack(const SwitchTrack &) = delete;
  SwitchTrack &operator=(const SwitchTrack &) = delete;
  SwitchTrack(SwitchTrack &&) = delete;
  SwitchTrack &operator=(SwitchTrack &&) = delete;
  ~SwitchTrack() override = default;

  using Widget::Node;
};

}  // namespace detail

// The switch holds its text and its switch node as children of its own row,
// which no app reaches. Built outside a window, none of this can break a rule.
Switch::Switch(const std::string &text)
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  detail::SwitchLook())),
      text_(std::make_unique<Label>(text)),
      track_(std::make_unique<detail::SwitchTrack>(text)) {
  [[maybe_unused]] const auto styled = detail::edit::Restyle(
      text_->Node().State(), detail::SwitchTextLook(text));
  [[maybe_unused]] const auto text_joined =
      Node().State().Adopt(text_->Node().State());
  [[maybe_unused]] const auto track_joined =
      Node().State().Adopt(track_->Node().State());
}

Switch::~Switch() { LeaveParent(); }

std::expected<void, Error> Switch::SetText(std::string text) {
  const std::string previous = text_->Text();
  // The switch's label first: it cannot be refused for the text's length, so
  // when the text is, the label goes back.
  if (const auto labelled =
          detail::edit::SetButtonLabel(track_->Node().State(), text);
      !labelled) {
    return labelled;
  }
  if (const auto set = text_->SetText(std::move(text)); !set) {
    [[maybe_unused]] const auto restored =
        detail::edit::SetButtonLabel(track_->Node().State(), previous);
    return set;
  }
  return {};
}

std::expected<void, Error> Switch::SetOn(bool on) {
  return detail::edit::SetOn(track_->Node().State(), on);
}

bool Switch::IsOn() const { return track_->Node().State().Props().on; }

std::expected<void, Error> Switch::SetEnabled(bool enabled) {
  return detail::edit::SetEnabled(track_->Node().State(), enabled);
}

void Switch::OnFlipped(std::function<void(bool)> handler) {
  track_->Node().OnFlipped(std::move(handler));
}

}  // namespace solibre::toolkit
