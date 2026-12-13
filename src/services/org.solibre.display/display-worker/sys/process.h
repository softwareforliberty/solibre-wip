// What the worker asks of its process: its own id for its reconnect socket,
// a line on its standard error (the kernel log) and the text of an errno.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_PROCESS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_PROCESS_H_

#include <sys/types.h>

#include <string>
#include <string_view>

namespace solibre::display {

/// This process's id.
[[nodiscard]] pid_t ProcessId();

/// Writes the line and a newline to standard error.
void PrintLine(std::string_view line);

/// `<what failed>: <reason>` for an errno.
[[nodiscard]] std::string FailureText(std::string_view what, int error);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_PROCESS_H_
