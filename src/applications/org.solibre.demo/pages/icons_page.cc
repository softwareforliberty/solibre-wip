#include "pages/icons_page.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/toolkit/app_icon.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/pointer_area.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/stock_icon.h>
#include <solibre/toolkit/switch.h>
#include <solibre/toolkit/types.h>

#include "core/demo_state.h"
#include "core/pages.h"
#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"

// The sizes are the Icons & images page's own, as the spec gives them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::AlignSelf;
using toolkit::All;
using toolkit::Column;
using toolkit::FirstError;
using toolkit::Image;
using toolkit::Label;

constexpr const char *kBundleIcon = "demo";
constexpr int kSmall = 16;
constexpr int kLarge = 48;
constexpr int kPictureWidth = 320;
constexpr int kPictureHeight = 200;
constexpr std::uint32_t kWhite = 0x00ffffff;

// Adds a 16 unit image to `line`: an image has the width of its icon, so it
// must not shrink in a row.
Result<std::reference_wrapper<Image>> AddImage(const PageHost &host,
                                               toolkit::Row &line) {
  const auto image = AddTo(line, std::make_unique<Image>(host.App()));
  if (!image) {
    return std::unexpected(image.error());
  }
  if (const auto fixed = image->get().SetShrink(0); !fixed) {
    return std::unexpected(fixed.error());
  }
  return *image;
}

// The App icon section: the demo's icon.
Result<void> AddAppIcon(const PageHost &host, const std::string &bundle,
                        Column &section) {
  const auto icon = AddTo(section, std::make_unique<toolkit::AppIcon>(
                                       host.App(), bundle, kBundleIcon));
  if (!icon) {
    return std::unexpected(icon.error());
  }
  return icon->get().SetShrink(0);
}

// The Icon tile section: the demo's icon on the dock's running fill.
Result<void> AddIconTile(const PageHost &host, const std::string &bundle,
                         Column &section) {
  const auto tile =
      AddTo(section, std::make_unique<toolkit::IconTile>(
                         host.App(), bundle, kBundleIcon, "Toolkit Demo"));
  if (!tile) {
    return std::unexpected(tile.error());
  }
  return All({tile->get().SetFill("dock.running"),
              tile->get().SetAlignSelf(AlignSelf::kStart)});
}

// The Image section: a stock icon and a bundle icon, and a placeholder that a
// switch shows or clears.
Result<void> AddImages(const PageHost &host, const std::string &bundle,
                       Column &section) {
  const auto line = AddLine(section);
  const auto holder = AddLine(section);
  if (const auto failed = FirstError(line, holder)) {
    return std::unexpected(*failed);
  }
  const auto folder = AddImage(host, line->get());
  const auto controls = AddImage(host, line->get());
  const auto placeholder = AddImage(host, holder->get());
  const auto shown = AddTo(
      holder->get(), std::make_unique<toolkit::Switch>("Placeholder icon"));
  if (const auto failed = FirstError(folder, controls, placeholder, shown)) {
    return std::unexpected(*failed);
  }
  // Icons come in the one size they are drawn at.
  if (const auto set =
          All({folder->get().SetStockIcon(toolkit::StockIcon::kFolder, kSmall),
               controls->get().SetIcon(bundle, "controls", kSmall),
               placeholder->get().SetIcon(bundle, "placeholder", kLarge),
               shown->get().SetOn(true)});
      !set) {
    return std::unexpected(set.error());
  }
  Image *const picture = &placeholder->get();
  shown->get().OnFlipped([picture, bundle](bool on) {
    if (on) {
      [[maybe_unused]] const auto set =
          picture->SetIcon(bundle, "placeholder", kLarge);
      return;
    }
    // Pixels of an image are set by the app, and a clear one shows nothing.
    const std::vector<std::uint32_t> clear(
        static_cast<std::size_t>(kLarge) * kLarge, 0);
    [[maybe_unused]] const auto set =
        picture->SetPixels(clear, kLarge, kLarge, toolkit::Alpha::kStraight);
  });
  return {};
}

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

// What the caption says of `event`: the button and the picture pixel, each
// number rounded down.
std::string Heard(const toolkit::PointerEvent &event) {
  const auto pixel = [](double units) {
    return std::to_string(static_cast<std::int64_t>(std::floor(units)));
  };
  std::string said(ButtonName(event.button));
  said += " at " + pixel(event.x) + ", " + pixel(event.y);
  return DemoState::Caption("Pointer", said);
}

// The Pointer area section: a pointer area over a white picture, and a caption
// that says each event.
Result<void> AddPointerArea(const PageHost &host, Column &section) {
  const auto area = AddTo(section, std::make_unique<toolkit::PointerArea>());
  const auto caption =
      AddCaption(section, DemoState::Caption("Pointer", "none"));
  if (const auto failed = FirstError(area, caption)) {
    return std::unexpected(*failed);
  }
  const auto picture =
      area->get().SetContent(std::make_unique<Image>(host.App()));
  if (!picture) {
    return std::unexpected(picture.error());
  }
  const std::vector<std::uint32_t> white(
      static_cast<std::size_t>(kPictureWidth) * kPictureHeight, kWhite);
  Label *const said = &caption->get();
  area->get().OnPointer([said](const toolkit::PointerEvent &event) {
    [[maybe_unused]] const auto set = said->SetText(Heard(event));
  });
  return All({picture->get().SetPixels(white, kPictureWidth, kPictureHeight),
              area->get().SetAlignSelf(AlignSelf::kStart),
              area->get().SetShrink(0)});
}

}  // namespace

Result<BuiltPage> BuildIconsPage(const PageSpec &spec, PageHost &host) {
  const std::string bundle = host.App().BundleFolder().value_or("");
  return BuildSections(spec, [&](PageBuilder &page) {
    return All({InSection(page,
                          [&](Column &section) {
                            return AddAppIcon(host, bundle, section);
                          }),
                InSection(page,
                          [&](Column &section) {
                            return AddIconTile(host, bundle, section);
                          }),
                InSection(page,
                          [&](Column &section) {
                            return AddImages(host, bundle, section);
                          }),
                InSection(page, [&](Column &section) {
                  return AddPointerArea(host, section);
                })});
  });
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
