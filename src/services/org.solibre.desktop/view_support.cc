#include "view_support.h"

#include <memory>
#include <string>

#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/window.h>

#include "core/dock_model.h"

namespace solibre::desktop {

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

}  // namespace solibre::desktop
