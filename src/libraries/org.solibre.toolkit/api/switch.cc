#include <solibre/toolkit/switch.h>

// jscpd:ignore-start (each file names the headers it uses)
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"

namespace solibre::toolkit {

namespace detail {

// The switch node of a `Switch`, which the worker draws as the app has it. It
// is the widget the user's clicks and the app's sets of the switch go through.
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
  NameClass("Switch");
  Node().SetInputNode(track_->Node().State());
  [[maybe_unused]] const auto styled = detail::edit::Restyle(
      text_->Node().State(), detail::SwitchTextLook(text));
  [[maybe_unused]] const auto text_joined =
      Node().State().Adopt(text_->Node().State());
  [[maybe_unused]] const auto track_joined =
      Node().State().Adopt(track_->Node().State());
  track_->Node().ReadState([this] { return std::size_t{IsOn()}; });
}

Switch::~Switch() { LeaveParent(); }

std::expected<void, Error> Switch::SetText(std::string text) {
  const std::string previous = text_->Text();
  return detail::edit::SetButtonLabelAndText(
      track_->Node().State(), std::move(text), previous,
      [this](std::string next) { return text_->SetText(std::move(next)); });
}

std::expected<void, Error> Switch::SetOn(bool on) {
  const auto set = detail::edit::SetOn(track_->Node().State(), on);
  if (set) {
    track_->Node().NoteKnown(std::size_t{on});
  }
  return set;
}

bool Switch::IsOn() const { return track_->Node().State().Props().on; }

void Switch::OnFlipped(std::function<void(bool)> handler) {
  track_->Node().OnFlipped([this, handler = std::move(handler)] {
    if (handler) {
      handler(IsOn());
    }
  });
}

}  // namespace solibre::toolkit
