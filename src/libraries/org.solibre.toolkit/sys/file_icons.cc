#include "file_icons.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <solibre/paths.h>

#include "core/icons.h"
#include "kit/unique_fd.h"

namespace solibre::toolkit::detail {

namespace {

// The toolkit's bundle and the major version of its ABI, which the library's
// folder in the running system is named by (the Makefile's TOOLKIT_BUNDLE and
// TOOLKIT_ABI_MAJOR).
constexpr std::string_view kToolkitBundle = "org.solibre.toolkit";
constexpr std::string_view kToolkitAbiMajor = "0";

// The default icon theme's bundle, the Makefile's ICONS_BUNDLE.
constexpr std::string_view kDefaultIconTheme = "org.solibre.icons";

// `format` with each `%s` filled by the next of `names`, as the generated
// paths' formats are.
std::string Format(std::string_view format,
                   std::span<const std::string_view> names) {
  std::string text;
  std::size_t next = 0;
  for (std::size_t at = format.find("%s"); at != std::string_view::npos;
       at = format.find("%s")) {
    text += format.substr(0, at);
    text += next < names.size() ? names[next++] : std::string_view();
    format.remove_prefix(at + 2);
  }
  text += format;
  return text;
}

// The file's bytes, or nothing when it is over the limit or can't be read.
std::optional<std::vector<std::uint8_t>> ReadAll(int file) {
  // One byte past the limit is read, so a file that grew since `fstat` is
  // seen to be too big.
  std::vector<std::uint8_t> bytes(kMaxIconBytes + 1);
  std::size_t have = 0;
  while (have < bytes.size()) {
    const std::span<std::uint8_t> rest = std::span(bytes).subspan(have);
    const ssize_t got = ::read(file, rest.data(), rest.size());
    if (got < 0 && errno == EINTR) {
      continue;
    }
    if (got < 0) {
      return std::nullopt;
    }
    if (got == 0) {
      break;
    }
    have += static_cast<std::size_t>(got);
  }
  if (have > kMaxIconBytes) {
    return std::nullopt;
  }
  bytes.resize(have);
  return bytes;
}

}  // namespace

std::optional<std::vector<std::uint8_t>> FileIcons::Read(
    const std::string &path) {
  // open is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const kit::UniqueFd file(
      ::open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (!file.Valid()) {
    return std::nullopt;
  }
  struct stat info {};
  if (::fstat(file.Get(), &info) != 0 || !S_ISREG(info.st_mode) ||
      std::cmp_greater(info.st_size, kMaxIconBytes)) {
    return std::nullopt;
  }
  return ReadAll(file.Get());
}

std::string FileIcons::GenericFolder() {
  // The folder of the toolkit's bundle at its ABI major, which the Makefile's
  // TOOLKIT_ABI_MAJOR and its soname hold too.
  return Format(SOLIBRE_PATH_SYSTEM_CURRENT_LIBRARIES_BUNDLE_ABI_MAJOR_FMT,
                std::array{kToolkitBundle, kToolkitAbiMajor});
}

std::string FileIcons::ThemeFolder() { return DefaultThemeFolder(); }

std::string FileIcons::DefaultThemeFolder() {
  // The edition's default icon theme, the only one read for now (file-libraries
  // R32).
  return Format(SOLIBRE_PATH_SYSTEM_CURRENT_ICONS_BUNDLE_FMT,
                std::array{kDefaultIconTheme});
}

}  // namespace solibre::toolkit::detail
