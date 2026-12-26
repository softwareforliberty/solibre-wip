#include "system_info.h"

#include <sys/utsname.h>

#include <solibre/paths.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "core/about_content.h"
#include "kit/edition.h"

namespace solibre::desktop {

SystemInfo ReadSystemInfo() {
  SystemInfo info;
  const std::filesystem::path command_line =
      std::filesystem::path(SOLIBRE_PATH_VIRTUAL_PROCESSES) / "cmdline";
  std::ifstream file(command_line);
  const std::string line((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
  info.edition = kit::EditionOf(line);
  utsname name{};
  if (::uname(&name) == 0) {
    info.release = std::data(name.release);
    info.machine = std::data(name.machine);
  }
  return info;
}

}  // namespace solibre::desktop
