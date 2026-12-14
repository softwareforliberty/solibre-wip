// A libFuzzer harness over an app's manifest (desktop Q2, R5): any bytes of
// at most 4 KiB give a manifest or the problem, never a crash or a hang, and a
// manifest it gives holds what the spec's Manifest says of each property.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

#include "display-core/core/manifest.h"

namespace {

// The most bytes of an app's name and of a file name in its manifest.
constexpr std::size_t kMostName = 64;
constexpr std::size_t kMostFile = 255;

// Ends the run when `holds` doesn't.
void Require(bool holds) {
  if (!holds) {
    std::abort();
  }
}

bool IsFile(std::string_view name) {
  return !name.empty() && name.size() <= kMostFile && name != "." &&
         name != ".." && name.find('/') == std::string_view::npos;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  namespace display = solibre::display;
  if (size > display::kMaxManifestBytes) {
    return 0;
  }
  // The bytes are text to the parser, which takes a view of chars.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const std::string text(reinterpret_cast<const char *>(data), size);
  const auto manifest = display::ParseManifest(text);
  if (!manifest) {
    Require(!manifest.error().empty());
    return 0;
  }
  Require(display::IsBundleId(manifest->id));
  Require(!manifest->name.empty() && manifest->name.size() <= kMostName);
  Require(IsFile(manifest->entry));
  Require(manifest->icon.empty() || IsFile(manifest->icon));
  // `opens` is the only way to a manifest that opens a format (R13, R31).
  Require(manifest->opens.Empty() || text.find("opens") != std::string::npos);
  // `rights="theme"` is the only way to a manifest that claims the theme
  // right (system-settings R7).
  Require(!manifest->theme_right || text.find("rights") != std::string::npos);
  return 0;
}
