// The in-process Save and Open windows, in one call (app-framework R10): the
// `FileChoosers` a `DocumentController` takes, made from the app's
// `Application` and its pinned folders alone.
#ifndef SOLIBRE_APP_FRAMEWORK_SAVE_AND_OPEN_H_
#define SOLIBRE_APP_FRAMEWORK_SAVE_AND_OPEN_H_

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <solibre/app-framework/export.h>
#include <solibre/app-framework/file_chooser.h>
#include <solibre/toolkit/application.h>

#include <solibre/file-chooser/pins_port.h>
#include <solibre/file-operations/ports.h>

namespace solibre::appframework {

/// The pinned folders the windows show and follow, or none for no pinned
/// folders. The store outlives the choosers made over it.
using Pins = std::optional<std::reference_wrapper<filechooser::PinStore>>;

/// The Save and Open windows of `application`, which is connected, showing
/// the folders of the system below the home folder, and the folders `pins`
/// holds. The application and the store outlive the choosers, and the
/// choosers outlive every window they made.
[[nodiscard]] SOLIBRE_APP_FRAMEWORK_EXPORT std::unique_ptr<FileChoosers>
MakeFileChoosers(toolkit::Application &application, Pins pins = std::nullopt);

/// The same windows, showing the folders below `home` as `source` reads them,
/// for tests to drive the windows over fakes. The source outlives the
/// choosers.
[[nodiscard]] SOLIBRE_APP_FRAMEWORK_EXPORT std::unique_ptr<FileChoosers>
MakeFileChoosers(toolkit::Application &application,
                 fileoperations::FolderSource &source, std::string home,
                 Pins pins = std::nullopt);

}  // namespace solibre::appframework

#endif  // SOLIBRE_APP_FRAMEWORK_SAVE_AND_OPEN_H_
