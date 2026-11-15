// The theme's font files as the core sent them (R28): read-only descriptors,
// mapped once, by their index in `FontFiles`.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_FONTS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_FONTS_H_

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "kit/unique_fd.h"
#include "shared/sealed.h"
#include "text/fonts.h"

namespace solibre::display {

class DescriptorFonts final : public FontSource {
 public:
  /// Keeps each descriptor, mapped, for as long as this lives. One that can't
  /// be mapped is an empty file to `Bytes`.
  explicit DescriptorFonts(std::vector<kit::UniqueFd> files);

  [[nodiscard]] std::span<const std::uint8_t> Bytes(std::size_t file) override;
  [[nodiscard]] std::string Describe(std::size_t file) const override;

 private:
  std::vector<kit::UniqueFd> files_;
  std::vector<Mapping> maps_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_FONTS_H_
