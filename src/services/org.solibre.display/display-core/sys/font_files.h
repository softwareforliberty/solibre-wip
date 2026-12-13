// The font files of a theme (R28): opened once, mapped for the core's own text
// layer, and the same descriptors given to the workers.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_FONT_FILES_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_FONT_FILES_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "drawing/theme.h"
#include "kit/unique_fd.h"
#include "shared/sealed.h"

namespace solibre::display {

/// Which file could not be opened or mapped, and why.
struct FontFileError {
  std::size_t index = 0;
  std::string path;
  int error = 0;
};

class FontFileSet final {
 public:
  /// The path of a font file.
  using PathOf = std::function<std::string(const FontRef &)>;

  /// Opens each file read-only, close-on-exec, and maps it, in the order of
  /// `files` (`FontFiles` of the theme). The first that can't be opened, is
  /// empty or can't be mapped is the error.
  static std::expected<std::unique_ptr<FontFileSet>, FontFileError> Open(
      const std::vector<FontRef> &files, const PathOf &path_of);

  /// The descriptors, in the same order, for the workers; given once.
  [[nodiscard]] std::vector<kit::UniqueFd> TakeDescriptors() {
    return std::exchange(descriptors_, {});
  }

  /// The bytes of file `file`, valid for as long as the set is.
  [[nodiscard]] std::span<const std::uint8_t> Bytes(std::size_t file) const;
  /// Where file `file` came from.
  [[nodiscard]] std::string Describe(std::size_t file) const;

 private:
  FontFileSet() = default;

  std::vector<std::string> paths_;
  std::vector<Mapping> mappings_;
  std::vector<kit::UniqueFd> descriptors_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_FONT_FILES_H_
