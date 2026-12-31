// The Pointer area section: the picture, its zoom, and what its area hears.
#include "pages/pointer_section.h"

// jscpd:ignore-start (each file names the headers it uses)
#include <array>
#include <cstddef>
#include <expected>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/box.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/pointer_area.h>
#include <solibre/toolkit/scroll_view.h>
#include <solibre/toolkit/select.h>
#include <solibre/toolkit/types.h>

#include "core/demo_state.h"
#include "core/picture.h"
#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"
// jscpd:ignore-end

// The sizes are the section's own, as the spec gives them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::All;
using toolkit::Box;
using toolkit::Column;
using toolkit::FirstError;
using toolkit::Image;
using toolkit::Label;
using toolkit::Length;

constexpr int kViewHeight = 200;
constexpr int kBorderWidth = 1;
// Each zoom's title and its units per picture pixel.
constexpr std::array<std::pair<const char *, int>, 4> kZooms{
    {{"100%", 1}, {"200%", 2}, {"400%", 4}, {"800%", 8}}};

std::string_view ButtonName(toolkit::PointerButton button) {
  switch (button) {
    case toolkit::PointerButton::kRight:
      return "right";
    case toolkit::PointerButton::kMiddle:
      return "middle";
    case toolkit::PointerButton::kLeft:
      break;
  }
  return "left";
}

// What the caption says of a `button` at `place`.
std::string Heard(toolkit::PointerButton button, PicturePixel place) {
  return DemoState::Caption(
      "Pointer",
      std::format("{} at {}, {}", ButtonName(button), place.x, place.y));
}

// The picture and the widgets that show it, which the area's handler shares.
// The page's widgets own them, and outlive the handler with it.
struct Shown {
  Picture picture;
  Box *box = nullptr;
  Label *said = nullptr;
  std::array<Image *, Picture::kPieces> pieces{};
  // The units a picture pixel is shown at.
  int zoom = 1;
  // The place a left drag was last at, which the next joins.
  std::optional<PicturePixel> last;
};

Result<void> ShowPiece(const Shown &shown, std::size_t index) {
  return shown.pieces.at(index)->SetPixels(
      shown.picture.Piece(index), Picture::kPieceWidth, Picture::kPieceHeight);
}

// Draws what a left press or drag to `place` adds to the picture, and sends
// the pieces it changed.
void Draw(Shown &shown, const toolkit::PointerEvent &event,
          PicturePixel place) {
  if (event.button != toolkit::PointerButton::kLeft ||
      event.phase == toolkit::PointerPhase::kCancel) {
    return;
  }
  const bool press = event.phase == toolkit::PointerPhase::kPress;
  const PicturePixel from = press ? place : shown.last.value_or(place);
  shown.last = place;
  for (const std::size_t index : shown.picture.Line(from, place)) {
    // A refusal leaves the old pixels shown, which the next change replaces.
    [[maybe_unused]] const auto set = ShowPiece(shown, index);
  }
}

// Sizes the box and places its pieces at the zoom, sending no pixels.
Result<void> Resize(const Shown &shown) {
  const int width = Picture::kPieceWidth * shown.zoom;
  const int height = Picture::kPieceHeight * shown.zoom;
  for (std::size_t index = 0; index < Picture::kPieces; ++index) {
    Image &image = *shown.pieces.at(index);
    const int column = static_cast<int>(index) % Picture::kColumns;
    const int row = static_cast<int>(index) / Picture::kColumns;
    if (const auto set = All({image.SetPosition(column * width, row * height),
                              image.SetWidth(Length::Units(width)),
                              image.SetHeight(Length::Units(height))});
        !set) {
      return set;
    }
  }
  return All(
      {shown.box->SetWidth(Length::Units(Picture::kWidth * shown.zoom)),
       shown.box->SetHeight(Length::Units(Picture::kHeight * shown.zoom))});
}

// Adds the picture's pieces to the box of `shown`, each at its place.
Result<void> AddPieces(const PageHost &host, Shown &shown) {
  for (std::size_t index = 0; index < Picture::kPieces; ++index) {
    const auto piece = AddTo(*shown.box, std::make_unique<Image>(host.App()));
    if (!piece) {
      return std::unexpected(piece.error());
    }
    shown.pieces.at(index) = &piece->get();
    if (const auto set = ShowPiece(shown, index); !set) {
      return set;
    }
  }
  return Resize(shown);
}

// Adds the select that zooms the picture of `shown`, at 100%.
Result<void> AddZoom(const PageHost &host, Column &section,
                     const std::shared_ptr<Shown> &shown) {
  auto zooms = std::make_unique<toolkit::Select<int>>(host.App());
  for (const auto &[title, units] : kZooms) {
    if (const auto added = zooms->AddOption(title, units); !added) {
      return added;
    }
  }
  const auto select = AddTo(section, std::move(zooms));
  if (!select) {
    return std::unexpected(select.error());
  }
  select->get().OnChanged([shown](int units) {
    shown->zoom = units;
    // A refusal leaves the picture as it was shown.
    [[maybe_unused]] const auto set = Resize(*shown);
  });
  return select->get().SetAlignSelf(toolkit::AlignSelf::kStart);
}

// Adds to `section` the border that frames the view, which lies outside it, so
// the area's places need no offset.
Result<std::reference_wrapper<Column>> AddFrame(Column &section) {
  const auto frame = AddTo(section, std::make_unique<Column>());
  if (!frame) {
    return frame;
  }
  const int framed = Picture::kWidth + (2 * kBorderWidth);
  // The view has no width of its own, so it takes the column's.
  if (const auto set =
          All({frame->get().SetAlign(toolkit::Align::kStretch),
               frame->get().SetPadding(toolkit::Metric::Units(kBorderWidth)),
               frame->get().SetBorder("field.border", kBorderWidth),
               frame->get().SetMaxSize(Length::Units(framed), Length::Auto()),
               frame->get().SetShrink(0)});
      !set) {
    return std::unexpected(set.error());
  }
  return frame;
}

}  // namespace

Result<void> AddPointerArea(const PageHost &host, Column &section) {
  const auto frame = AddFrame(section);
  if (!frame) {
    return std::unexpected(frame.error());
  }
  const auto view =
      AddTo(frame->get(), std::make_unique<toolkit::ScrollView>());
  const auto shown = std::make_shared<Shown>();
  const auto zoom = AddZoom(host, section, shown);
  const auto caption =
      AddCaption(section, DemoState::Caption("Pointer", "none"));
  if (const auto failed = FirstError(view, zoom, caption)) {
    return std::unexpected(*failed);
  }
  const auto area =
      view->get().SetContent(std::make_unique<toolkit::PointerArea>());
  if (!area) {
    return std::unexpected(area.error());
  }
  const auto box = area->get().SetContent(std::make_unique<Box>());
  if (!box) {
    return std::unexpected(box.error());
  }
  shown->box = &box->get();
  shown->said = &caption->get();
  area->get().OnPointer([shown](const toolkit::PointerEvent &event) {
    const PicturePixel place = Picture::PixelAt(event.x, event.y, shown->zoom);
    [[maybe_unused]] const auto set =
        shown->said->SetText(Heard(event.button, place));
    Draw(*shown, event, place);
  });
  if (const auto added = AddPieces(host, *shown); !added) {
    return added;
  }
  return All({view->get().SetAxes(toolkit::ScrollAxes::kBoth),
              view->get().SetKeepsCenter(true),
              view->get().SetHeight(Length::Units(kViewHeight)),
              view->get().SetShrink(0)});
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
