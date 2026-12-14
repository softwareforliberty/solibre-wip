#include "core/zoom.h"

namespace solibre::imageeditor {

namespace {

int FloorDivide(int a, int b) {
  const int q = a / b;
  return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
}

}  // namespace

int UnitsPerPixel(Zoom zoom) {
  switch (zoom) {
    case Zoom::k100:
      return 1;
    case Zoom::k200:
      return 2;
    case Zoom::k400:
      return 4;
    case Zoom::k800:
      return 8;
  }
  return 1;
}

const char *ZoomLabel(Zoom zoom) {
  switch (zoom) {
    case Zoom::k100:
      return "100%";
    case Zoom::k200:
      return "200%";
    case Zoom::k400:
      return "400%";
    case Zoom::k800:
      return "800%";
  }
  return "100%";
}

PixelPoint PointerPixel(int x, int y, Zoom zoom) {
  const int u = UnitsPerPixel(zoom);
  return {FloorDivide(x, u), FloorDivide(y, u)};
}

}  // namespace solibre::imageeditor
