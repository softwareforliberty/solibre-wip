// The text of the last system call's error, for the messages of the edges.
#ifndef SOLIBRE_GUI_CHECK_SYS_ERRNO_TEXT_H_
#define SOLIBRE_GUI_CHECK_SYS_ERRNO_TEXT_H_

#include <cerrno>
#include <string>
#include <string_view>
#include <system_error>

namespace solibre::gui_check {

/// `<what>: <the text of errno>`, as `pipe: Too many open files`.
inline std::string DescribeErrno(std::string_view what) {
  return std::string(what) + ": " +
         std::error_code(errno, std::generic_category()).message();
}

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_SYS_ERRNO_TEXT_H_
