#include "child_process.h"

#include <unistd.h>

namespace solibre::gui_check {

unsigned CurrentUid() { return ::getuid(); }

}  // namespace solibre::gui_check
