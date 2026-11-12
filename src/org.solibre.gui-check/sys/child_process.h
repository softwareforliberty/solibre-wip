// The process gui-check runs as, and the children it starts (R31).
#ifndef SOLIBRE_GUI_CHECK_SYS_CHILD_PROCESS_H_
#define SOLIBRE_GUI_CHECK_SYS_CHILD_PROCESS_H_

namespace solibre::gui_check {

/// The real uid of this process.
[[nodiscard]] unsigned CurrentUid();

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_SYS_CHILD_PROCESS_H_
