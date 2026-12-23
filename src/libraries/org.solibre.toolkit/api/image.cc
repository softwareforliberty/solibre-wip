#include <solibre/toolkit/image.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/stock_icon.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/icons.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/widget_node.h"
#include "core_access.h"

namespace solibre::toolkit {

Image::Image(Application &application)
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kSurface,
                                                  detail::ImageLook())),
      application_(&application),
      icon_images_(&detail::CoreAccess::Images(application)) {
  NameClass("Image");
}

Image::~Image() { icon_images_->Remove(*this); }

std::expected<void, Error> Image::Put(std::span<const std::uint32_t> pixels,
                                      int width, int height, Alpha alpha) {
  detail::PixelSealer *sealer = detail::CoreAccess::Sealer(*application_);
  if (sealer == nullptr) {
    return std::unexpected(Error::kNotConnected);
  }
  std::vector<std::uint32_t> premultiplied;
  if (alpha == Alpha::kStraight) {
    premultiplied = detail::Premultiplied(pixels);
    pixels = premultiplied;
  }
  auto sealed = sealer->Seal(pixels, width, height);
  if (!sealed) {
    return std::unexpected(sealed.error());
  }
  return detail::edit::SetPixels(Node().State(), *std::move(sealed), width,
                                 height, alpha != Alpha::kOpaque);
}

std::expected<void, Error> Image::SetPixels(
    std::span<const std::uint32_t> pixels, int width, int height, Alpha alpha) {
  const auto shown = Put(pixels, width, height, alpha);
  if (shown) {
    // The app's pixels are what the image shows now, at every scale.
    icon_images_->Remove(*this);
    icon_.reset();
  }
  return shown;
}

std::expected<void, Error> Image::Show(const detail::Icon &icon, double scale,
                                       int shown) {
  const std::size_t raster = detail::RasterIndexFor(scale);
  const int side = icon.size * static_cast<int>(raster + 1);
  if (const auto put =
          Put(icon.rasters.at(raster), side, side, Alpha::kStraight);
      !put) {
    return put;
  }
  shown_ = raster;
  // The icon is its size in units at every scale, so only the raster changes.
  icon_side_ = shown;
  if (const auto wide = SetWidth(Length::Units(shown)); !wide) {
    return wide;
  }
  return SetHeight(Length::Units(shown));
}

void Image::Rescale(double scale) {
  if (!icon_ || detail::RasterIndexFor(scale) == shown_) {
    return;
  }
  // A raster that cannot be sealed leaves the one shown, which is the right
  // size still.
  [[maybe_unused]] const auto shown = Show(*icon_, scale, icon_side_);
}

std::expected<void, Error> Image::SetIcon(const std::string &folder,
                                          const std::string &name, int size) {
  return ShowIcon(folder, name, size, size);
}

std::expected<void, Error> Image::SetStockIcon(StockIcon icon, int size) {
  return ShowFrom(
      [&](detail::IconFiles &files, detail::IconCache &cache) {
        return cache.LoadStock(files, icon, size);
      },
      size);
}

std::expected<void, Error> Image::ShowIcon(const std::string &folder,
                                           const std::string &name, int size,
                                           int shown) {
  return ShowFrom(
      [&](detail::IconFiles &files, detail::IconCache &cache) {
        return cache.Load(files, folder, name, size);
      },
      shown);
}

std::expected<void, Error> Image::ShowFrom(const IconLoader &load, int shown) {
  detail::IconFiles *files = detail::CoreAccess::Files(*application_);
  if (files == nullptr) {
    return std::unexpected(Error::kNotConnected);
  }
  auto icon = load(*files, detail::CoreAccess::Icons(*application_));
  if (!icon) {
    return std::unexpected(icon.error());
  }
  if (const auto put = Show(**icon, application_->Scale(), shown); !put) {
    return put;
  }
  icon_ = *std::move(icon);
  icon_images_->Add(*this);
  return {};
}

std::expected<void, Error> Image::SetIconSide(int shown) {
  if (!icon_) {
    return {};
  }
  return Show(*icon_, application_->Scale(), shown);
}

std::expected<void, Error> Image::SetAppIcon(const std::string &bundle,
                                             const std::string &icon,
                                             int shown) {
  if (!icon.empty()) {
    if (const auto own = ShowIcon(bundle, icon, detail::kAppIconSide, shown);
        own || own.error() == Error::kNotConnected) {
      return own;
    }
  }
  detail::IconFiles *files = detail::CoreAccess::Files(*application_);
  if (files == nullptr) {
    return std::unexpected(Error::kNotConnected);
  }
  return ShowIcon(files->GenericFolder(), detail::kGenericIcon,
                  detail::kAppIconSide, shown);
}

}  // namespace solibre::toolkit
