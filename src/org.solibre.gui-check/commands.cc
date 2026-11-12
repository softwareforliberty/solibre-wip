// The `devices` and `shape` commands, over the libinput and text edges.
#include "commands.h"

#include <string>

#include "core/arguments.h"
#include "core/lines.h"
#include "core/values.h"
#include "sys/libinput_session.h"
#include "sys/output.h"
#include "sys/shaper.h"

namespace solibre::gui_check {

int RunDevices() {
  const auto session = LibinputSession::Open();
  if (!session) {
    PrintError("gui-check: " + session.error());
    return 1;
  }
  for (const InputDevice &device : (*session)->InitialDevices()) {
    PrintLine(DeviceLine(device));
  }
  return 0;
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
