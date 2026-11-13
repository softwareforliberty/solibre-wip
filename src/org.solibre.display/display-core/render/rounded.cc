#include "rounded.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "core/colour.h"
#include "core/draw_list.h"
#include "core/geometry.h"
#include "raster.h"

namespace solibre::display {
namespace {

constexpr double kHalf = 0.5;
// Far past any screen, so that a huge value can still be an `int`.
constexpr double kLimit = 1e9;

int ToInt(double value) {
  return static_cast<int>(std::clamp(value, -kLimit, kLimit));
}

int ToByte(double coverage) {
  return static_cast<int>(std::lround(coverage * raster::kFull));
}

double CellCoverage(double low, double high, int cell) {
  const double start = std::max(low, static_cast<double>(cell));
  const double end = std::min(high, static_cast<double>(cell) + 1);
  return std::clamp(end - start, 0.0, 1.0);
}

std::span<std::uint32_t> RowAt(PixelTarget &target, int y, int x, int count) {
  const auto start =
      (static_cast<std::size_t>(y) * static_cast<std::size_t>(target.stride)) +
      static_cast<std::size_t>(x);
  return target.pixels.subspan(start, static_cast<std::size_t>(count));
}

}  // namespace

RoundedRect::RoundedRect(const RectF &rect, double radius)
    : rect_(rect),
      radius_(
          std::clamp(radius, 0.0, std::min(rect.width, rect.height) * kHalf)) {}

RoundedRow RoundedRect::Row(int y) const {
  RoundedRow row;
  row.y = y;
  const double left = rect_.x;
  const double right = rect_.x + rect_.width;
  const double top = rect_.y;
  const double bottom = rect_.y + rect_.height;
  row.vertical = CellCoverage(top, bottom, y);
  if (row.vertical <= 0 || right <= left) {
    return row;
  }
  row.middle = ToByte(row.vertical);
  const double centre_y = static_cast<double>(y) + kHalf;
  const double arc_top = top + radius_;
  const double arc_bottom = bottom - radius_;
  if (radius_ <= 0 || (centre_y >= arc_top && centre_y <= arc_bottom)) {
    // Straight sides: a partly covered column at each end, if the edge is
    // between pixels, and whole columns between them.
    row.begin = ToInt(std::floor(left));
    row.end = ToInt(std::ceil(right));
    row.solid_begin = ToInt(std::ceil(left));
    row.solid_end = ToInt(std::floor(right));
    if (row.solid_begin >= row.solid_end) {
      row.solid_begin = row.begin;
      row.solid_end = row.begin;
    }
    return row;
  }
  row.corner = true;
  row.arc_dy = centre_y - (centre_y < arc_top ? arc_top : arc_bottom);
  const double dy = std::abs(row.arc_dy);
  const double inner = radius_ - kHalf;
  const double outer = radius_ + kHalf;
  const double left_centre = left + radius_;
  const double right_centre = right - radius_;
  // The columns whose centres are between the arcs' centres, and so under
  // the straight edge.
  const int middle_begin = ToInt(std::ceil(left_centre - kHalf));
  const int middle_end = ToInt(std::floor(right_centre - kHalf)) + 1;
  // A column's centre is at least `inner` from an arc's centre where it is
  // fully covered, and `outer` or more where it has none.
  const double full = inner > dy ? std::sqrt((inner * inner) - (dy * dy)) : -1;
  const double none = outer > dy ? std::sqrt((outer * outer) - (dy * dy)) : 0;
  row.solid_begin = middle_begin;
  row.solid_end = middle_end;
  if (full >= 0) {
    row.solid_begin =
        std::min(ToInt(std::ceil(left_centre - full - kHalf)), middle_begin);
    row.solid_end = std::max(ToInt(std::floor(right_centre + full - kHalf)) + 1,
                             middle_end);
  }
  row.begin = std::min(ToInt(std::floor(left_centre - none - kHalf)) + 1,
                       row.solid_begin);
  row.end =
      std::max(ToInt(std::ceil(right_centre + none - kHalf)), row.solid_end);
  return row;
}

int RoundedRect::At(const RoundedRow &row, int x) const {
  if (x < row.begin || x >= row.end) {
    return 0;
  }
  if (x >= row.solid_begin && x < row.solid_end) {
    return row.middle;
  }
  if (!row.corner) {
    return ToByte(CellCoverage(rect_.x, rect_.x + rect_.width, x) *
                  row.vertical);
  }
  const double column = static_cast<double>(x) + kHalf;
  const double dx = x < row.solid_begin
                        ? rect_.x + radius_ - column
                        : column - (rect_.x + rect_.width - radius_);
  const double distance = std::hypot(dx, row.arc_dy);
  return ToByte(std::clamp(kHalf - (distance - radius_), 0.0, 1.0) *
                row.vertical);
}

namespace {

// The coverage of one pixel row of `outer` less `inner`, if there is one.
class RingRow {
 public:
  RingRow(const RoundedRect &outer, const RoundedRect *inner, int y)
      : outer_(&outer),
        outer_row_(outer.Row(y)),
        inner_(inner),
        inner_row_(inner != nullptr ? inner->Row(y) : RoundedRow{}) {}

  [[nodiscard]] int At(int x) const {
    const int inside = inner_ != nullptr ? inner_->At(inner_row_, x) : 0;
    return std::max(outer_->At(outer_row_, x) - inside, 0);
  }

  // The coverage of the run from `begin` to `end` when no edge crosses it,
  // or -1 when one does.
  [[nodiscard]] int Constant(int begin, int end) const {
    const int hidden = HiddenBy(begin, end);
    if (hidden < 0) {
      return -1;
    }
    if (end <= outer_row_.begin || begin >= outer_row_.end) {
      return 0;
    }
    return Within(outer_row_, begin, end)
               ? std::max(outer_row_.middle - hidden, 0)
               : -1;
  }

  // The columns between `low` and `high`, and where each run of columns
  // with the same kind of coverage begins.
  [[nodiscard]] std::vector<int> Breaks(int low, int high) const {
    std::vector<int> breaks{low, high};
    AddBreaks(outer_row_, low, high, breaks);
    if (inner_ != nullptr) {
      AddBreaks(inner_row_, low, high, breaks);
    }
    std::ranges::sort(breaks);
    const auto duplicates = std::ranges::unique(breaks);
    breaks.erase(duplicates.begin(), duplicates.end());
    return breaks;
  }

 private:
  static bool Within(const RoundedRow &row, int begin, int end) {
    return begin >= row.solid_begin && end <= row.solid_end;
  }

  static void AddBreaks(const RoundedRow &row, int low, int high,
                        std::vector<int> &breaks) {
    for (const int at : {row.begin, row.solid_begin, row.solid_end, row.end}) {
      if (at > low && at < high) {
        breaks.push_back(at);
      }
    }
  }

  // What the inside takes from the run: its coverage when it has one, 0
  // when it has none, -1 when an edge of it crosses.
  [[nodiscard]] int HiddenBy(int begin, int end) const {
    if (inner_ == nullptr || end <= inner_row_.begin ||
        begin >= inner_row_.end) {
      return 0;
    }
    return Within(inner_row_, begin, end) ? inner_row_.middle : -1;
  }

  const RoundedRect *outer_;
  RoundedRow outer_row_;
  const RoundedRect *inner_;
  RoundedRow inner_row_;
};

}  // namespace

void DrawRounded(PixelTarget &target, const PixelRect &area,
                 const RoundedRect &outer,
                 const std::optional<RoundedRect> &inner, const Colour &colour,
                 std::vector<std::uint8_t> &scratch) {
  for (int y = area.y; y < area.Bottom(); ++y) {
    const RingRow row(outer, inner ? &*inner : nullptr, y);
    const std::vector<int> breaks = row.Breaks(area.x, area.Right());
    for (std::size_t i = 0; i + 1 < breaks.size(); ++i) {
      const int begin = breaks.at(i);
      const int count = breaks.at(i + 1) - begin;
      const int constant = row.Constant(begin, begin + count);
      if (constant >= 0) {
        raster::BlendRun(RowAt(target, y, begin, count), colour, constant);
        continue;
      }
      scratch.resize(static_cast<std::size_t>(count));
      for (int x = 0; x < count; ++x) {
        scratch.at(static_cast<std::size_t>(x)) =
            static_cast<std::uint8_t>(row.At(begin + x));
      }
      raster::BlendCoverage(RowAt(target, y, begin, count), colour, scratch);
    }
  }
}

}  // namespace solibre::display
