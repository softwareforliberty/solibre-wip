#include <solibre/toolkit/palette.h>

#include <array>
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <utility>

#include <solibre/toolkit/box.h>
#include <solibre/toolkit/color.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/pointer_area.h>
#include <solibre/toolkit/types.h>

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/palette_layout.h"
#include "core/widget_node.h"

namespace solibre::toolkit {

namespace {

constexpr std::size_t kMaxColors = 256;
constexpr int kMaxColumns = 32;
constexpr int kDefaultColumns = 10;

constexpr std::array<Color, 20> kDefaultColors{{
    {0x00, 0x00, 0x00}, {0x7f, 0x7f, 0x7f}, {0x88, 0x00, 0x15},
    {0xed, 0x1c, 0x24}, {0xff, 0x7f, 0x27}, {0xff, 0xf2, 0x00},
    {0x22, 0xb1, 0x4c}, {0x00, 0xa2, 0xe8}, {0x3f, 0x48, 0xcc},
    {0xa3, 0x49, 0xa4}, {0xff, 0xff, 0xff}, {0xc3, 0xc3, 0xc3},
    {0xb9, 0x7a, 0x57}, {0xff, 0xae, 0xc9}, {0xff, 0xc9, 0x0e},
    {0xef, 0xe4, 0xb0}, {0xb5, 0xe6, 0x1d}, {0x99, 0xd9, 0xea},
    {0x70, 0x92, 0xbe}, {0xc8, 0xbf, 0xe7},
}};

}  // namespace

Palette::Palette()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  detail::PaletteLook())),
      area_(std::make_unique<PointerArea>()) {
  area_->OnPointer([this](const PointerEvent &event) { Pointed(event); });
  [[maybe_unused]] const auto set = SetColors(DefaultColors(), kDefaultColumns);
}

Palette::~Palette() { LeaveParent(); }

std::span<const Color> Palette::DefaultColors() { return kDefaultColors; }

std::expected<void, Error> Palette::SetColors(std::span<const Color> colors,
                                              int columns) {
  if (colors.empty() || colors.size() > kMaxColors || columns < 1 ||
      columns > kMaxColumns) {
    return std::unexpected(Error::kOutOfRange);
  }
  // The old swatches and the area go, then the new ones come, the area last
  // so that it lies over them.
  Node().State().Release(area_->Node().State());
  for (const auto &swatch : swatches_) {
    Node().State().Release(swatch->Node().State());
  }
  swatches_.clear();
  columns_ = columns;
  constexpr int kPitch = detail::kSwatchSide + detail::kSwatchGap;
  for (std::size_t at = 0; at < colors.size(); ++at) {
    auto swatch = std::make_unique<Box>();
    [[maybe_unused]] const auto styled = detail::edit::Restyle(
        swatch->Node().State(), detail::SwatchLook(colors[at].Hex()));
    const int column = static_cast<int>(at % static_cast<std::size_t>(columns));
    const int row = static_cast<int>(at / static_cast<std::size_t>(columns));
    [[maybe_unused]] const auto placed =
        swatch->SetPosition(column * kPitch, row * kPitch);
    if (const auto joined = Node().State().Adopt(swatch->Node().State());
        !joined) {
      return joined;
    }
    swatches_.push_back(std::move(swatch));
  }
  const detail::GridSize size = detail::GridSizeOf(colors.size(), columns);
  if (const auto wide = SetWidth(Length::Units(size.width)); !wide) {
    return wide;
  }
  if (const auto high = SetHeight(Length::Units(size.height)); !high) {
    return high;
  }
  if (const auto wide = area_->SetWidth(Length::Units(size.width)); !wide) {
    return wide;
  }
  if (const auto high = area_->SetHeight(Length::Units(size.height)); !high) {
    return high;
  }
  return Node().State().Adopt(area_->Node().State());
}

void Palette::OnPicked(
    std::function<void(std::size_t, PointerButton)> handler) {
  on_picked_ = std::move(handler);
}

void Palette::Pointed(const PointerEvent &event) {
  const std::optional<std::size_t> at = detail::SwatchAt(
      event.place.x, event.place.y, swatches_.size(), columns_);
  if (event.kind == PointerKind::kPress) {
    has_pressed_ = at.has_value();
    pressed_ = at.value_or(0);
    pressed_button_ = event.button;
    return;
  }
  if (event.kind != PointerKind::kRelease) {
    return;
  }
  const bool clicked = has_pressed_ && at == pressed_ &&
                       event.button == pressed_button_;
  has_pressed_ = false;
  if (clicked && on_picked_) {
    const auto handler = on_picked_;
    handler(*at, event.button);
  }
}

}  // namespace solibre::toolkit
