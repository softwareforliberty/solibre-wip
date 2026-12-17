#include "about_content.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace solibre::desktop {

namespace {

constexpr std::string_view kEditionKey = "solibre.edition=";
constexpr std::string_view kSpaces = " \t\n\r";

}  // namespace

std::string EditionOf(std::string_view command_line) {
  std::string edition;
  std::string_view rest = command_line;
  while (!rest.empty()) {
    const std::size_t end = rest.find_first_of(kSpaces);
    const std::string_view word = rest.substr(0, end);
    if (word.starts_with(kEditionKey)) {
      edition = word.substr(kEditionKey.size());
    }
    rest = end == std::string_view::npos ? std::string_view()
                                         : rest.substr(end + 1);
  }
  return edition;
}

AboutContent SystemAbout(const SystemInfo &info) {
  AboutContent about;
  about.title = "About Solibre";
  about.heading = "Solibre";
  if (!info.edition.empty()) {
    about.lines.push_back("Edition " + info.edition);
  }
  about.lines.push_back("Linux " + info.release + " " + info.machine);
  return about;
}

}  // namespace solibre::desktop
