#include "text/descriptor_fonts.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "kit/unique_fd.h"
#include "shared/sealed.h"

namespace solibre::display {

DescriptorFonts::DescriptorFonts(std::vector<kit::UniqueFd> files)
    : files_(std::move(files)) {
  maps_.reserve(files_.size());
  for (const kit::UniqueFd &file : files_) {
    auto mapped = MapFile(file.Get());
    maps_.push_back(mapped ? *std::move(mapped) : Mapping());
  }
}

std::span<const std::uint8_t> DescriptorFonts::Bytes(std::size_t file) {
  if (file >= maps_.size() || !maps_[file].Valid()) {
    return {};
  }
  // The mapping holds bytes; the font reader wants them as unsigned chars.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return {reinterpret_cast<const std::uint8_t *>(maps_[file].Data()),
          maps_[file].Size()};
}

std::string DescriptorFonts::Describe(std::size_t file) const {
  return "font file " + std::to_string(file) + " from the core";
}

}  // namespace solibre::display
