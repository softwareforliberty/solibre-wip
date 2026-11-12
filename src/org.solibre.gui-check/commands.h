// The `devices` and `shape` commands (R29, R30), over the sys/ edges.
#ifndef SOLIBRE_GUI_CHECK_COMMANDS_H_
#define SOLIBRE_GUI_CHECK_COMMANDS_H_

#include "core/arguments.h"

namespace solibre::gui_check {

/// Lists the devices libinput adds at start; gives the exit status.
[[nodiscard]] int RunDevices();

/// Shapes `command.text` with the font and prints its glyphs; gives the exit
/// status.
[[nodiscard]] int RunShape(const Shape &command);

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_COMMANDS_H_
