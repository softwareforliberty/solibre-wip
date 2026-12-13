// Where the core's files are, from the generated paths' formats, the bundle's
// id and the runtime folder's names (R13, R14, R17, R20, R31).
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_LOCATIONS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_LOCATIONS_H_

#include <solibre/paths.h>

#include <string>
#include <string_view>

#include "shared/runtime_layout.h"

namespace solibre::display {

namespace detail {

/// Fills the `%s` of a format from the generated paths.
inline std::string Format(std::string_view format, std::string_view name) {
  const std::size_t at = format.find("%s");
  if (at == std::string_view::npos) {
    return std::string(format);
  }
  std::string text(format.substr(0, at));
  text += name;
  text += format.substr(at + 2);
  return text;
}

inline std::string Join(std::string_view folder, std::string_view name) {
  std::string text(folder);
  text += '/';
  text += name;
  return text;
}

}  // namespace detail

/// The machine runtime folder's folder for the display.
inline std::string RuntimeFolder() {
  return detail::Format(SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE_BUNDLE_FMT,
                        kRuntimeFolder);
}

/// The device helper's socket.
inline std::string DeviceSocket() {
  return detail::Join(RuntimeFolder(),
                      kDeviceSocketPath.substr(kRuntimeFolder.size() + 1));
}

/// The process helper's socket.
inline std::string ProcessSocket() {
  return detail::Join(RuntimeFolder(),
                      kProcessSocketPath.substr(kRuntimeFolder.size() + 1));
}

/// The folder the core writes its frame times into.
inline std::string CoreFolder() {
  return detail::Join(RuntimeFolder(),
                      kCoreFolder.substr(kRuntimeFolder.size() + 1));
}

/// The app-facing socket (R16).
inline std::string AppSocketPath() {
  return detail::Join(RuntimeFolder(),
                      kAppSocketPath.substr(kRuntimeFolder.size() + 1));
}

/// The folder of the workers' reconnect sockets, which the core empties at
/// start (R16).
inline std::string WorkersFolder() {
  return detail::Join(RuntimeFolder(),
                      kWorkersFolder.substr(kRuntimeFolder.size() + 1));
}

/// The name of the window record within the core folder (R43).
inline std::string WindowsFile() {
  return std::string(kWindowsPath.substr(kCoreFolder.size() + 1));
}

/// The name of the apps record within the core folder (desktop R21).
inline std::string AppsRecordFile() {
  return std::string(kAppsRecordPath.substr(kCoreFolder.size() + 1));
}

/// The name of the frame times file within the core folder.
inline std::string FrameTimesFile() {
  return std::string(kFrameTimesPath.substr(kCoreFolder.size() + 1));
}

/// The shipped theme.
inline std::string ThemeFile() {
  return detail::Join(
      detail::Format(SOLIBRE_PATH_SYSTEM_CURRENT_SERVICES_BUNDLE_FMT,
                     kRuntimeFolder),
      "themes/solibre.kdl");
}

/// The desktop's service bundle's folder (desktop R31), as the process helper
/// makes it, which the desktop's `start` names.
inline std::string DesktopBundleFolder() {
  return detail::Format(SOLIBRE_PATH_SYSTEM_CURRENT_SERVICES_BUNDLE_FMT,
                        "org.solibre.desktop");
}

/// A file of the display's machine settings.
inline std::string SettingsFile(std::string_view name) {
  return detail::Join(
      detail::Format(SOLIBRE_PATH_LIBRARY_SETTINGS_MACHINE_BUNDLE_FMT,
                     kRuntimeFolder),
      name);
}

/// The startup file (R20).
inline std::string StartupFile() { return SettingsFile("startup.kdl"); }

/// A font file of a font bundle.
inline std::string FontFile(std::string_view bundle, std::string_view file) {
  return detail::Join(
      detail::Format(SOLIBRE_PATH_SYSTEM_CURRENT_FONTS_BUNDLE_FMT, bundle),
      file);
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_LOCATIONS_H_
