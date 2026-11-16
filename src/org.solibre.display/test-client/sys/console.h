// What the test client asks of its process: a line on its standard error (the
// kernel log) and the text of an errno.
#ifndef SOLIBRE_DISPLAY_TEST_CLIENT_SYS_CONSOLE_H_
#define SOLIBRE_DISPLAY_TEST_CLIENT_SYS_CONSOLE_H_

#include <string>
#include <string_view>

namespace solibre::display {

/// Writes the line and a newline to standard error.
void PrintLine(std::string_view line);

/// `<what failed>: <reason>` for an errno.
[[nodiscard]] std::string FailureText(std::string_view what, int error);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TEST_CLIENT_SYS_CONSOLE_H_
