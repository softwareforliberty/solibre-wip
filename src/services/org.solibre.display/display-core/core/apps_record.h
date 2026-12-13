// The text of `core/apps` (desktop R21, Apps record): one line for each
// running app, in dock order. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_APPS_RECORD_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_APPS_RECORD_H_

#include <string>

#include "app_model.h"
#include "found_apps.h"

namespace solibre::display {

/// `<app id> <pid> <state> <focused> <windows>` for each running app, one a
/// line, where `state` is `starting`, `running` or `not-responding`. An app
/// that is stopped, or whose start is pending, has no line.
[[nodiscard]] std::string AppsRecordText(const FoundApps &apps,
                                         const AppsView &view);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_APPS_RECORD_H_
