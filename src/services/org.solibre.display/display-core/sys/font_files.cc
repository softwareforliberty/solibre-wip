#include "sys/font_files.h"

#include <fcntl.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "drawing/theme.h"
#include "kit/unique_fd.h"
#include "shared/sealed.h"

namespace solibre::display {

std::expected<std::unique_ptr<FontFileSet>, FontFileError> FontFileSet::Open(
    const std::vector<FontRef> &files, const PathOf &path_of) {
  std::unique_ptr<FontFileSet> set(new FontFileSet());
  for (const FontRef &ref : files) {
    const std::size_t index = set->paths_.size();
    std::string path = path_of(ref);
    // open is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    kit::UniqueFd fd(::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOCTTY));
    // A failure copies the path, which the set keeps on success.
    if (!fd.Valid()) {
      return std::unexpected(
          FontFileError{.index = index, .path = path, .error = errno});
    }
    auto mapping = MapFile(fd.Get());
    if (!mapping) {
      return std::unexpected(FontFileError{
          .index = index, .path = path, .error = mapping.error()});
    }
    set->paths_.push_back(std::move(path));
    set->mappings_.push_back(*std::move(mapping));
    set->descriptors_.push_back(std::move(fd));
  }
  return set;
}

std::span<const std::uint8_t> FontFileSet::Bytes(std::size_t file) const {
  const Mapping &mapping = mappings_.at(file);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return {reinterpret_cast<const std::uint8_t *>(mapping.Data()),
          mapping.Size()};
}

std::string FontFileSet::Describe(std::size_t file) const {
  return paths_.at(file);
}

}  // namespace solibre::display
