// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/breadcrumb_bar.h>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/button.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/breadcrumb_elision.h"
#include "core/display_text.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "parts.h"

namespace solibre::toolkit {

namespace {

constexpr std::size_t kDefaultMostShown = 4;
constexpr std::size_t kLeastMostShown = 2;
constexpr std::size_t kMostMostShown = 64;
constexpr std::size_t kMostSegmentBytes = 255;
// The `›` between the segments, and the `…` for those left out.
constexpr const char *kSeparator = "\xE2\x80\xBA";
constexpr const char *kEllipsis = "\xE2\x80\xA6";

bool IsSegmentText(const std::string &text) {
  return !text.empty() && text.size() <= kMostSegmentBytes &&
         detail::IsDisplayText(text);
}

std::unique_ptr<Label> TextPart(const char *text) {
  auto label = std::make_unique<Label>(text);
  [[maybe_unused]] const auto styled =
      detail::Parts::Style(*label, detail::BreadcrumbTextLook(text));
  return label;
}

}  // namespace

BreadcrumbBar::BreadcrumbBar()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  detail::BreadcrumbLook())),
      most_shown_(kDefaultMostShown) {
  NameClass("BreadcrumbBar");
}

BreadcrumbBar::~BreadcrumbBar() { LeaveParent(); }

std::expected<void, Error> BreadcrumbBar::SetSegments(
    std::vector<std::string> texts) {
  if (!std::ranges::all_of(texts, IsSegmentText)) {
    return std::unexpected(Error::kOutOfRange);
  }
  segments_ = std::move(texts);
  return Rebuild();
}

std::expected<void, Error> BreadcrumbBar::SetMostShown(int most) {
  if (most < static_cast<int>(kLeastMostShown) ||
      most > static_cast<int>(kMostMostShown)) {
    return std::unexpected(Error::kOutOfRange);
  }
  most_shown_ = static_cast<std::size_t>(most);
  return Rebuild();
}

void BreadcrumbBar::OnSegment(std::function<void(std::size_t index)> handler) {
  on_segment_ = std::move(handler);
}

// A button for each segment shown, `…` as a label for those elided, and `›`
// between the parts; the last segment's button does nothing.
std::expected<void, Error> BreadcrumbBar::Rebuild() {
  // The parts that were shown leave the window now, but one whose click is
  // being handled lives until the next rebuild, so a handler may set the
  // segments.
  const std::vector<std::unique_ptr<Widget>> older = std::move(retired_);
  retired_ = std::move(parts_);
  parts_.clear();
  // The segments' buttons are about to be dropped or retired: the ring covers
  // the buttons made next.
  Node().ClearFocusNodes();
  for (const auto &part : retired_) {
    detail::Parts::Leave(*this, *part);
  }
  const auto shown = detail::BreadcrumbElision(segments_.size(), most_shown_);
  for (std::size_t place = 0; place < shown.size(); ++place) {
    if (place != 0) {
      if (const auto added = Append(TextPart(kSeparator)); !added) {
        return added;
      }
    }
    const detail::BreadcrumbPart &part = shown.at(place);
    auto next = part.ellipsis ? TextPart(kEllipsis) : SegmentButton(part.index);
    // A segment's button takes the ring setting only once it is in the bar: a
    // join the window refuses frees it.
    detail::NodeState &ring_node = detail::Parts::Node(*next).State();
    const auto added = Append(std::move(next));
    if (!added) {
      return added;
    }
    if (!part.ellipsis) {
      Node().AddFocusNode(ring_node);
    }
  }
  return {};
}

std::expected<void, Error> BreadcrumbBar::Append(std::unique_ptr<Widget> part) {
  if (const auto joined = detail::Parts::Join(*this, *part); !joined) {
    return joined;
  }
  parts_.push_back(std::move(part));
  return {};
}

std::unique_ptr<Widget> BreadcrumbBar::SegmentButton(std::size_t index) {
  auto button = std::make_unique<Button>(segments_.at(index));
  if (index + 1 != segments_.size()) {
    // A copy runs, so a handler that sets the segments is safe.
    button->OnClicked([this, index] {
      const auto handler = on_segment_;
      if (handler) {
        handler(index);
      }
    });
  }
  return button;
}

}  // namespace solibre::toolkit
