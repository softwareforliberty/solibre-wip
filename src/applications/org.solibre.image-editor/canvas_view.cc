#include "canvas_view.h"

#include <cstddef>
#include <memory>
#include <utility>

#include <solibre/toolkit/types.h>

#include "core/checker.h"
#include "ignore.h"

namespace solibre::imageeditor {

namespace {

constexpr const char *kSurround = "canvas.surround";

}  // namespace

CanvasView::CanvasView(toolkit::Application &application)
    : application_(&application),
      scroll_(std::make_unique<toolkit::ScrollView>()) {
  Ignore(scroll_->SetKeepsCenter(true));
  auto box = std::make_unique<toolkit::Box>();
  Ignore(box->SetFill(kSurround));
  surround_ = box.get();
  Ignore(scroll_->SetContent(std::move(box)));
}

std::unique_ptr<toolkit::ScrollView> CanvasView::TakeScrollView() {
  return std::move(scroll_);
}

void CanvasView::OnPointer(
    std::function<void(const toolkit::PointerEvent &)> handler) {
  on_pointer_ = std::move(handler);
  if (area_ != nullptr) {
    area_->OnPointer([this](const toolkit::PointerEvent &event) {
      if (on_pointer_) {
        on_pointer_(event);
      }
    });
  }
}

void CanvasView::Show(const Canvas &canvas, Zoom zoom) {
  const int units = UnitsPerPixel(zoom);
  const int width = canvas.Width() * units;
  const int height = canvas.Height() * units;
  Ignore(surround_->SetMinSize({width, height}));
  if (pieces_.empty()) {
    for (std::size_t i = 0; i < canvas.PieceCount(); ++i) {
      auto image = std::make_unique<toolkit::Image>(*application_);
      pieces_.push_back(image.get());
      Ignore(surround_->Add(std::move(image)));
    }
    auto area = std::make_unique<toolkit::PointerArea>();
    area_ = area.get();
    Ignore(surround_->Add(std::move(area)));
    OnPointer(on_pointer_);
  }
  Ignore(area_->SetPosition(0, 0));
  Ignore(area_->SetWidth(toolkit::Length::Units(width)));
  Ignore(area_->SetHeight(toolkit::Length::Units(height)));
  for (std::size_t i = 0; i < canvas.PieceCount(); ++i) {
    ShowPiece(canvas, i, zoom);
  }
}

void CanvasView::Refresh(const Canvas &canvas, const PixelRect &rect,
                         Zoom zoom) {
  for (std::size_t i = 0; i < canvas.PieceCount(); ++i) {
    const PixelRect piece = canvas.PieceRect(i);
    if (Intersection(piece, rect).width > 0 &&
        Intersection(piece, rect).height > 0) {
      ShowPiece(canvas, i, zoom);
    }
  }
}

void CanvasView::ShowPiece(const Canvas &canvas, std::size_t index,
                           Zoom zoom) {
  const int units = UnitsPerPixel(zoom);
  const PixelRect rect = canvas.PieceRect(index);
  toolkit::Image &image = *pieces_[index];
  const auto pixels = CompositeRect(canvas, rect, zoom);
  Ignore(image.SetPixels(pixels, rect.width, rect.height));
  Ignore(image.SetPosition(rect.x * units, rect.y * units));
  Ignore(image.SetWidth(toolkit::Length::Units(rect.width * units)));
  Ignore(image.SetHeight(toolkit::Length::Units(rect.height * units)));
}

}  // namespace solibre::imageeditor
