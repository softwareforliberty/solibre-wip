#include "about_content.h"

#include <string>
#include <vector>

namespace solibre::desktop {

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
