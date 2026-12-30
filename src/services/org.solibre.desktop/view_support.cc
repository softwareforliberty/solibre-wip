#include "view_support.h"

#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/window.h>

#include "core/dock_model.h"

namespace solibre::desktop {

toolkit::Window *MakeDesktopWindow(toolkit::Desktop &desktop,
                                   toolkit::DesktopWindowKind kind,
                                   const Box &box) {
  auto made = desktop.CreateWindow(kind, {.x = box.x, .y = box.y},
                                   {.width = box.width, .height = box.height});
  return made ? &made->get() : nullptr;
}

}  // namespace solibre::desktop
