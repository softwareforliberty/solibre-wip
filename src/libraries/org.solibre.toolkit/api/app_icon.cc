// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/app_icon.h>

#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "parts.h"
// jscpd:ignore-end

namespace solibre::toolkit {

namespace {

// The space an icon tile keeps round its icon, each side, in units.
constexpr int kTileMargin = 4;

bool IsSize(int size) {
  return size >= AppIcon::kLeast && size <= AppIcon::kMost;
}

}  // namespace

AppIcon::AppIcon(Application &application, const std::string &bundle,
                 const std::string &icon, int size)
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox, detail::BoxLook(detail::Axis::kNone))),
      size_(IsSize(size) ? size : kDefaultSize),
      image_(std::make_unique<Image>(application)) {
  NameClass("AppIcon");
  [[maybe_unused]] const auto joined = detail::Parts::Join(*this, *image_);
  [[maybe_unused]] const auto wide = SetWidth(Length::Units(size_));
  [[maybe_unused]] const auto high = SetHeight(Length::Units(size_));
  // An application not yet connected shows no icon, as an image's does not.
  [[maybe_unused]] const auto shown = image_->SetAppIcon(bundle, icon, size_);
}

AppIcon::~AppIcon() { LeaveParent(); }

std::expected<void, Error> AppIcon::SetSize(int size) {
  if (!IsSize(size)) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (const auto wide = SetWidth(Length::Units(size)); !wide) {
    return wide;
  }
  if (const auto high = SetHeight(Length::Units(size)); !high) {
    return high;
  }
  if (const auto shown = image_->SetIconSide(size); !shown) {
    return shown;
  }
  size_ = size;
  return {};
}

IconTile::IconTile(Application &application, const std::string &bundle,
                   const std::string &icon, const std::string &name,
                   int icon_size)
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kButton,
          detail::IconTileLook(
              name, (IsSize(icon_size) ? icon_size : AppIcon::kDefaultSize) +
                        (2 * kTileMargin)))),
      icon_(std::make_unique<AppIcon>(application, bundle, icon, icon_size)) {
  NameClass("IconTile");
  [[maybe_unused]] const auto joined = detail::Parts::Join(*this, *icon_);
}

IconTile::~IconTile() { LeaveParent(); }

std::expected<void, Error> IconTile::SetFill(const std::string &colour) {
  return detail::edit::SetFill(Node().State(), colour);
}

void IconTile::OnClicked(std::function<void()> handler) {
  Node().OnClicked(std::move(handler));
}

}  // namespace solibre::toolkit
