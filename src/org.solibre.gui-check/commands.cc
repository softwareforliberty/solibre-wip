#include "commands.h"

#include <string>

#include "core/arguments.h"
#include "core/lines.h"
#include "core/values.h"
#include "sys/output.h"
#include "sys/shaper.h"

namespace solibre::gui_check {

int RunDevices() {
  // libinput's session arrives with the devices command; until then no
  // context can be made.
  PrintError("gui-check: cannot start libinput");
  return 1;
}

int RunShape(const Shape &command) {
  const auto face = Face::Load(command.font);
  if (!face) {
    PrintError("gui-check: " + face.error());
    return 1;
  }
  for (const Glyph &glyph : (*face)->Shape(command.text)) {
    PrintLine(GlyphLine(glyph));
  }
  return 0;
}

}  // namespace solibre::gui_check
