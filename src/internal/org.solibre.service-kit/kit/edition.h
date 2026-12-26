// The edition id of a kernel command line: the one reader of
// `solibre.edition=` for the desktop's About window and the app framework's
// state folder (file-tracking R27). Pure.
#ifndef SOLIBRE_SERVICE_KIT_KIT_EDITION_H_
#define SOLIBRE_SERVICE_KIT_KIT_EDITION_H_

#include <string>
#include <string_view>

namespace solibre::kit {

/// The edition id of the last `solibre.edition=` of a kernel command line, or
/// empty when it has none.
[[nodiscard]] std::string EditionOf(std::string_view command_line);

}  // namespace solibre::kit

#endif  // SOLIBRE_SERVICE_KIT_KIT_EDITION_H_
