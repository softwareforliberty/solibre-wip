#include "view_support.h"

#include <memory>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/window.h>

#include "core/dock_model.h"

namespace solibre::desktop {

namespace {

// The icon every tile and About window falls back on (R37).
constexpr const char *kOwnIcon = "app";

}  // namespace

toolkit::Window *MakeDesktopWindow(toolkit::Desktop &desktop,
                                   toolkit::DesktopWindowKind kind,
                                   const Box &box) {
  auto made =
      desktop.CreateWindow(kind, {box.x, box.y}, {box.width, box.height});
  return made ? &made->get() : nullptr;
}

std::unique_ptr<toolkit::Label> MakeLabel(const std::string &text,
                                          const std::string &font,
                                          const std::string &colour) {
  auto label = std::make_unique<toolkit::Label>(text);
  Ignore(label->SetFont(font));
  Ignore(label->SetColour(colour));
  return label;
}

std::unique_ptr<toolkit::Image> MakeIcon(toolkit::Application &application,
                                         const std::string &bundle,
                                         const std::string &icon,
                                         const std::string &own_bundle) {
  auto image = std::make_unique<toolkit::Image>(application);
  if (icon.empty() || !image->SetIcon(bundle, icon, kIconSide)) {
    Ignore(image->SetIcon(own_bundle, kOwnIcon, kIconSide));
  }
  return image;
}

}  // namespace solibre::desktop
