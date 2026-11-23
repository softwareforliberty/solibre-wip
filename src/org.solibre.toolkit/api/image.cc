#include <solibre/toolkit/image.h>

#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/widget_node.h"

namespace solibre::toolkit {

Image::Image(Application &application)
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kSurface,
                                                  detail::ImageLook())),
      application_(&application) {}

Image::~Image() = default;

std::expected<void, Error> Image::SetPixels(
    std::span<const std::uint32_t> pixels, int width, int height) {
  detail::PixelSealer *sealer = application_->Sealer();
  if (sealer == nullptr) {
    return std::unexpected(Error::kNotConnected);
  }
  auto sealed = sealer->Seal(pixels, width, height);
  if (!sealed) {
    return std::unexpected(sealed.error());
  }
  return detail::edit::SetPixels(Node().State(), *std::move(sealed), width,
                                 height);
}

}  // namespace solibre::toolkit
