#include "pointer.h"

#include <algorithm>

namespace solibre::display {
namespace {

constexpr double kHalf = 0.5;

}  // namespace

Pointer::Pointer(int width, int height)
    : width_(width),
      height_(height),
      position_{.x = width * kHalf, .y = height * kHalf} {
  Clamp();
}

void Pointer::MoveBy(double dx, double dy) {
  position_.x += dx;
  position_.y += dy;
  Clamp();
}

void Pointer::MoveToFraction(double x, double y) {
  position_ = {.x = x * width_, .y = y * height_};
  Clamp();
}

void Pointer::Clamp() {
  position_.x = std::clamp(position_.x, 0.0, static_cast<double>(width_ - 1));
  position_.y = std::clamp(position_.y, 0.0, static_cast<double>(height_ - 1));
}

}  // namespace solibre::display
