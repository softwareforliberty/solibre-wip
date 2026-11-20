#include "sys/programs.h"

#include <fcntl.h>

#include <cerrno>
#include <expected>
#include <string>
#include <string_view>

#include "shared/unique_fd.h"

namespace solibre::display {

std::expected<UniqueFd, int> OpenProgram(std::string_view path) {
  const std::string file(path);
  // open is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  UniqueFd fd(::open(file.c_str(), O_PATH | O_CLOEXEC));
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  return fd;
}

}  // namespace solibre::display
