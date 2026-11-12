// Writes gui-check's lines to standard output and standard error.
#include "output.h"

#include <cstdio>
#include <string_view>

namespace solibre::gui_check {
namespace {

void Write(std::FILE *stream, std::string_view line) {
  std::fwrite(line.data(), 1, line.size(), stream);
  std::fputc('\n', stream);
  std::fflush(stream);
}

}  // namespace

void PrintLine(std::string_view line) { Write(stdout, line); }

void PrintError(std::string_view line) { Write(stderr, line); }

}  // namespace solibre::gui_check
