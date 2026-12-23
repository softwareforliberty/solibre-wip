// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/link.h>

#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/box.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/display_text.h"
#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "parts.h"

namespace solibre::toolkit {

namespace {

constexpr std::size_t kMostTextBytes = 255;
constexpr std::size_t kLeastUrlBytes = 9;
constexpr std::size_t kMostUrlBytes = 255;
constexpr std::string_view kScheme = "https://";

bool IsText(const std::string &text) {
  return !text.empty() && text.size() <= kMostTextBytes &&
         detail::IsDisplayText(text);
}

bool IsUrl(const std::string &url) {
  return url.size() >= kLeastUrlBytes && url.size() <= kMostUrlBytes &&
         url.starts_with(kScheme);
}

}  // namespace

Link::Link(const std::string &text, std::optional<std::string> url)
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kButton, detail::LinkLook(IsText(text) ? text : ""))),
      text_(std::make_unique<Label>(IsText(text) ? text : "")),
      line_(std::make_unique<Box>()) {
  NameClass("Link");
  if (url && IsUrl(*url)) {
    url_ = std::move(url);
  }
  [[maybe_unused]] const auto text_look =
      detail::Parts::Style(*text_, detail::LinkTextLook(text_->Text()));
  [[maybe_unused]] const auto line_look =
      detail::Parts::Style(*line_, detail::LinkLineLook());
  [[maybe_unused]] const auto first = detail::Parts::Join(*this, *text_);
  [[maybe_unused]] const auto second = detail::Parts::Join(*this, *line_);
  Node().OnClicked([this] {
    if (tracks_) {
      visited_ = true;
      ApplyColor();
    }
    const auto handler = on_clicked_;
    if (handler) {
      handler();
    }
  });
}

Link::~Link() { LeaveParent(); }

std::expected<void, Error> Link::SetText(std::string text) {
  if (!IsText(text)) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (const auto labelled = detail::edit::SetButtonLabel(Node().State(), text);
      !labelled) {
    return labelled;
  }
  return text_->SetText(std::move(text));
}

std::expected<void, Error> Link::SetUrl(std::optional<std::string> url) {
  if (url && !IsUrl(*url)) {
    return std::unexpected(Error::kOutOfRange);
  }
  url_ = std::move(url);
  return {};
}

std::expected<void, Error> Link::SetEnabled(bool enabled) {
  if (const auto set = detail::edit::SetEnabled(Node().State(), enabled);
      !set) {
    return set;
  }
  enabled_ = enabled;
  ApplyColor();
  return {};
}

void Link::OnClicked(std::function<void()> handler) {
  on_clicked_ = std::move(handler);
}

void Link::SetTracksVisited(bool tracks) { tracks_ = tracks; }

void Link::SetVisited(bool visited) {
  visited_ = visited;
  ApplyColor();
}

void Link::ApplyColor() {
  const char *color = visited_ ? "link.visited" : "link.text";
  if (!enabled_) {
    color = "text.secondary";
  }
  [[maybe_unused]] const auto text = text_->SetColour(color);
  [[maybe_unused]] const auto line = line_->SetFill(color);
}

}  // namespace solibre::toolkit
