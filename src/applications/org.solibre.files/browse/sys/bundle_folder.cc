#include "bundle_folder.h"

#include <solibre/paths.h>

#include <string>

namespace solibre::files {

std::string FilesBundleFolder() {
  std::string folder =
      SOLIBRE_PATH_SYSTEM_CURRENT_APPLICATIONS_APP_NAME_APP_FMT;
  folder.replace(folder.find("%s"), 2, "files");
  return folder;
}

}  // namespace solibre::files
