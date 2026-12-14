#include "core/drag.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/flood_fill.h"
#include "core/raster.h"

namespace solibre::imageeditor {

namespace {

bool IsEmpty(const PixelRect &r) { return r.width <= 0 || r.height <= 0; }

// The pixels within `margin` of the box from (x0, y0) to (x1, y1), centers
// included.
PixelRect Around(double x0, double y0, double x1, double y1, double margin) {
  const int left = static_cast<int>(std::floor(x0 - margin));
  const int top = static_cast<int>(std::floor(y0 - margin));
  const int right = static_cast<int>(std::ceil(x1 + margin));
  const int bottom = static_cast<int>(std::ceil(y1 + margin));
  return PixelRect{left, top, right - left, bottom - top};
}

}  // namespace

Drag::Drag(Tool tool, const DrawSettings &settings, Canvas &canvas,
           PixelAllocator &allocator)
    : tool_(tool),
      settings_(settings),
      canvas_(&canvas),
      allocator_(&allocator),
      color_(tool == Tool::kEraser ? Rgb{255, 255, 255} : settings.color),
      backup_(canvas.PieceCount()),
      coverage_(canvas.PieceCount()) {}

bool Drag::Backup(std::size_t piece) {
  if (!backup_[piece].Empty()) {
    return true;
  }
  const Block<Rgba> &now = canvas_->Piece(piece);
  auto block = Block<Rgba>::Make(now.Count(), *allocator_);
  if (!block) {
    return false;
  }
  std::copy(now.Data(), now.Data() + now.Count(), block->Data());
  backup_[piece] = std::move(*block);
  return true;
}

bool Drag::Write(int x, int y, Rgba color) {
  if (!canvas_->Contains({x, y})) {
    return true;
  }
  if (!Backup(canvas_->PieceIndexAt(x, y))) {
    return false;
  }
  canvas_->Set(x, y, color);
  return true;
}

bool Drag::Touch(const PixelRect &rect) {
  const PixelRect r = Intersection(rect, canvas_->Bounds());
  if (IsEmpty(r)) {
    return true;
  }
  for (int y = r.y / kPieceSide; y <= (r.y + r.height - 1) / kPieceSide; ++y) {
    for (int x = r.x / kPieceSide; x <= (r.x + r.width - 1) / kPieceSide; ++x) {
      const auto piece = static_cast<std::size_t>(y) *
                             static_cast<std::size_t>(canvas_->PieceColumns()) +
                         static_cast<std::size_t>(x);
      if (!Backup(piece)) {
        return false;
      }
    }
  }
  return true;
}

void Drag::Mark(const PixelRect &rect) {
  written_ = Union(written_, Intersection(rect, canvas_->Bounds()));
}

Rgba Drag::BackedUp(int x, int y) const {
  const std::size_t piece = canvas_->PieceIndexAt(x, y);
  if (backup_[piece].Empty()) {
    return canvas_->At(x, y);
  }
  const PixelRect rect = canvas_->PieceRect(piece);
  return backup_[piece][static_cast<std::size_t>(y - rect.y) *
                            static_cast<std::size_t>(rect.width) +
                        static_cast<std::size_t>(x - rect.x)];
}

void Drag::Restore(const PixelRect &rect) {
  const PixelRect r = Intersection(rect, canvas_->Bounds());
  for (int y = r.y; y < r.y + r.height; ++y) {
    for (int x = r.x; x < r.x + r.width; ++x) {
      canvas_->Set(x, y, BackedUp(x, y));
    }
  }
}

std::expected<DragUpdate, NoMemory> Drag::Failed() {
  return std::unexpected(NoMemory{Cancel()});
}

std::expected<DragUpdate, NoMemory> Drag::Update(
    std::optional<PixelRect> dirty) {
  if (dirty && IsEmpty(*dirty)) {
    dirty.reset();
  }
  return DragUpdate{dirty, std::nullopt};
}

std::expected<DragUpdate, NoMemory> Drag::StrokeSegment(PointF a, PointF b) {
  const double margin = settings_.size / 2.0 + 0.5;
  const PixelRect box = Intersection(
      Around(std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x),
             std::max(a.y, b.y), margin),
      canvas_->Bounds());
  if (!Touch(box)) {
    return Failed();
  }
  for (int y = box.y; y < box.y + box.height; ++y) {
    for (int x = box.x; x < box.x + box.width; ++x) {
      const double k = StrokeCoverage(
          settings_.size, DistanceToSegment({x + 0.5, y + 0.5}, a, b));
      const std::size_t piece = canvas_->PieceIndexAt(x, y);
      if (coverage_[piece].Empty()) {
        auto block = Block<float>::Make(canvas_->Piece(piece).Count(), *allocator_);
        if (!block) {
          return Failed();
        }
        coverage_[piece] = std::move(*block);
      }
      const PixelRect rect = canvas_->PieceRect(piece);
      float &best = coverage_[piece][static_cast<std::size_t>(y - rect.y) *
                                         static_cast<std::size_t>(rect.width) +
                                     static_cast<std::size_t>(x - rect.x)];
      if (k <= static_cast<double>(best)) {
        continue;
      }
      best = static_cast<float>(k);
      canvas_->Set(x, y, LayDown(color_, k, BackedUp(x, y)));
    }
  }
  Mark(box);
  return Update(box);
}

std::expected<DragUpdate, NoMemory> Drag::PencilTo(PixelPoint from,
                                                   PixelPoint at) {
  PixelRect box{std::min(from.x, at.x), std::min(from.y, at.y),
                std::abs(at.x - from.x) + 1, std::abs(at.y - from.y) + 1};
  bool ok = true;
  ForEachLinePixel(from, at, [&](int x, int y) {
    ok = ok && Write(x, y, Opaque(color_));
  });
  if (!ok) {
    return Failed();
  }
  Mark(box);
  return Update(Intersection(box, canvas_->Bounds()));
}

std::expected<DragUpdate, NoMemory> Drag::FillAt(PixelPoint at) {
  if (!canvas_->Contains(at)) {
    return Update(std::nullopt);
  }
  int x0 = canvas_->Width();
  int y0 = canvas_->Height();
  int x1 = -1;
  int y1 = -1;
  const bool ok = FloodFill(
      canvas_->Width(), canvas_->Height(), at, Opaque(color_),
      [this](int x, int y) { return canvas_->At(x, y); },
      [&](int x, int y, Rgba color) {
        x0 = std::min(x0, x);
        y0 = std::min(y0, y);
        x1 = std::max(x1, x);
        y1 = std::max(y1, y);
        return Write(x, y, color);
      });
  if (!ok) {
    return Failed();
  }
  if (x1 < 0) {
    return Update(std::nullopt);
  }
  const PixelRect box{x0, y0, x1 - x0 + 1, y1 - y0 + 1};
  Mark(box);
  return Update(box);
}

std::expected<DragUpdate, NoMemory> Drag::Shape(PixelPoint to, bool shift) {
  PixelPoint t = to;
  if (shift) {
    t = tool_ == Tool::kLine ? ConstrainLine(start_, to)
                             : ConstrainSquare(start_, to);
  }
  const PixelRect before = shape_;
  Restore(before);
  const PointF a = CenterOf(start_);
  const PointF b = CenterOf(t);
  const bool filled = settings_.filled && tool_ != Tool::kLine;
  const double margin = filled ? 0.5 : settings_.size / 2.0 + 0.5;
  PixelRect box;
  if (tool_ == Tool::kEllipse) {
    const Ellipse e = EllipseOf(start_, t);
    box = Around(e.center.x - e.a, e.center.y - e.b, e.center.x + e.a,
                 e.center.y + e.b, margin);
  } else {
    box = Around(std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x),
                 std::max(a.y, b.y),
                 tool_ == Tool::kRectangle && filled ? 0.0 : margin);
  }
  box = Intersection(box, canvas_->Bounds());
  if (!Touch(box)) {
    return Failed();
  }
  const Ellipse ellipse = EllipseOf(start_, t);
  const int left = std::min(start_.x, t.x);
  const int right = std::max(start_.x, t.x);
  const int top = std::min(start_.y, t.y);
  const int bottom = std::max(start_.y, t.y);
  for (int y = box.y; y < box.y + box.height; ++y) {
    for (int x = box.x; x < box.x + box.width; ++x) {
      const PointF p{x + 0.5, y + 0.5};
      double k = 0;
      if (tool_ == Tool::kLine) {
        k = StrokeCoverage(settings_.size, DistanceToSegment(p, a, b));
      } else if (tool_ == Tool::kRectangle) {
        k = filled
                ? (x >= left && x <= right && y >= top && y <= bottom ? 1 : 0)
                : StrokeCoverage(settings_.size,
                                 DistanceToRectangleOutline(p, start_, t));
      } else {
        const double sd = SignedDistanceToEllipse(ellipse, p);
        k = filled ? std::clamp(0.5 - sd, 0.0, 1.0)
                             : StrokeCoverage(settings_.size, std::abs(sd));
      }
      if (k > 0) {
        canvas_->Set(x, y, LayDown(color_, k, BackedUp(x, y)));
      }
    }
  }
  shape_ = box;
  Mark(box);
  return Update(Union(before, box));
}

std::expected<DragUpdate, NoMemory> Drag::Press(PixelPoint pixel, bool shift) {
  start_ = pixel;
  last_ = pixel;
  std::expected<DragUpdate, NoMemory> result = DragUpdate{};
  switch (tool_) {
    case Tool::kPencil:
      result = PencilTo(pixel, pixel);
      break;
    case Tool::kBrush:
    case Tool::kEraser:
      result = StrokeSegment(CenterOf(pixel), CenterOf(pixel));
      break;
    case Tool::kLine:
    case Tool::kRectangle:
    case Tool::kEllipse:
      result = Shape(pixel, shift);
      break;
    case Tool::kFill:
      result = FillAt(pixel);
      break;
    case Tool::kEyedropper:
      if (canvas_->Contains(pixel)) {
        const Rgba p = canvas_->At(pixel.x, pixel.y);
        result = DragUpdate{std::nullopt, Rgb{p.r, p.g, p.b}};
      }
      break;
  }
  return result;
}

std::expected<DragUpdate, NoMemory> Drag::Motion(PixelPoint pixel, bool shift) {
  const PixelPoint from = last_;
  last_ = pixel;
  switch (tool_) {
    case Tool::kPencil:
      return PencilTo(from, pixel);
    case Tool::kBrush:
    case Tool::kEraser:
      return StrokeSegment(CenterOf(from), CenterOf(pixel));
    case Tool::kLine:
    case Tool::kRectangle:
    case Tool::kEllipse:
      return Shape(pixel, shift);
    case Tool::kEyedropper:
      if (canvas_->Contains(pixel)) {
        const Rgba p = canvas_->At(pixel.x, pixel.y);
        return DragUpdate{std::nullopt, Rgb{p.r, p.g, p.b}};
      }
      return Update(std::nullopt);
    case Tool::kFill:
      return Update(std::nullopt);
  }
  return Update(std::nullopt);
}

DragEnd Drag::End() {
  DragEnd end;
  int x0 = canvas_->Width();
  int y0 = canvas_->Height();
  int x1 = -1;
  int y1 = -1;
  for (std::size_t i = 0; i < backup_.size(); ++i) {
    if (backup_[i].Empty()) {
      continue;
    }
    const PixelRect rect = canvas_->PieceRect(i);
    const Block<Rgba> &now = canvas_->Piece(i);
    for (std::size_t k = 0; k < now.Count(); ++k) {
      if (now[k] == backup_[i][k]) {
        continue;
      }
      const int x = rect.x + static_cast<int>(k % static_cast<std::size_t>(rect.width));
      const int y = rect.y + static_cast<int>(k / static_cast<std::size_t>(rect.width));
      x0 = std::min(x0, x);
      y0 = std::min(y0, y);
      x1 = std::max(x1, x);
      y1 = std::max(y1, y);
    }
  }
  if (x1 >= 0) {
    const PixelRect rect{x0, y0, x1 - x0 + 1, y1 - y0 + 1};
    auto before = canvas_->Copy(rect, *allocator_);
    auto after = canvas_->Copy(rect, *allocator_);
    if (before && after) {
      for (int y = rect.y; y < rect.y + rect.height; ++y) {
        for (int x = rect.x; x < rect.x + rect.width; ++x) {
          (*before)[static_cast<std::size_t>(y - rect.y) *
                        static_cast<std::size_t>(rect.width) +
                    static_cast<std::size_t>(x - rect.x)] = BackedUp(x, y);
        }
      }
      end.step = UndoStep{rect, std::move(*before), std::move(*after)};
    } else {
      end.lost = true;
    }
  }
  Release();
  return end;
}

void Drag::Release() {
  for (Block<Rgba> &block : backup_) {
    block = Block<Rgba>();
  }
  for (Block<float> &block : coverage_) {
    block = Block<float>();
  }
}

std::optional<PixelRect> Drag::Cancel() {
  for (std::size_t i = 0; i < backup_.size(); ++i) {
    if (backup_[i].Empty()) {
      continue;
    }
    Block<Rgba> &now = canvas_->Piece(i);
    std::copy(backup_[i].Data(), backup_[i].Data() + backup_[i].Count(),
              now.Data());
  }
  Release();
  const PixelRect dirty = written_;
  written_ = PixelRect{};
  shape_ = PixelRect{};
  if (IsEmpty(dirty)) {
    return std::nullopt;
  }
  return dirty;
}

}  // namespace solibre::imageeditor
