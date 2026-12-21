// The toolkit's icon files read from the file system (desktop R37, R65): a
// path is opened with no link followed and no wait, and read only when it is a
// regular file. It holds no rule of the loop.
#ifndef SOLIBRE_TOOLKIT_SYS_FILE_ICONS_H_
#define SOLIBRE_TOOLKIT_SYS_FILE_ICONS_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/ports.h"

namespace solibre::toolkit::detail {

class FileIcons final : public IconFiles {
 public:
  /// Opens `path` with `O_NOFOLLOW | O_NONBLOCK`, so a link or a FIFO neither
  /// is followed nor holds the loop, and reads it when `fstat` says it is a
  /// regular file of at most 40 KiB.
  [[nodiscard]] std::optional<std::vector<std::uint8_t>> Read(
      const std::string &path) override;

  /// The toolkit's bundle folder in the running system.
  [[nodiscard]] std::string GenericFolder() override;

  /// The default theme's folder in the running system, which is the theme's
  /// too for now.
  [[nodiscard]] std::string ThemeFolder() override;
  [[nodiscard]] std::string DefaultThemeFolder() override;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_SYS_FILE_ICONS_H_
