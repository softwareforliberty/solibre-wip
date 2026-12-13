// What the text and renderer tests share: a theme of font tokens, and the font
// files of a theme held in memory, in the order of `FontFiles`, which is how
// the text layer asks for them.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_TEXT_FONT_FILES_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_TEXT_FONT_FILES_H_

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "drawing/theme.h"
#include "text/fonts.h"

namespace solibre::display::testing {

/// A theme with only these font tokens, in the order a file would name them,
/// and these fallbacks.
inline Theme ThemeOfFonts(const std::vector<FontToken> &tokens,
                          const std::vector<FontRef> &fallbacks = {}) {
  Theme theme;
  theme.fallbacks = fallbacks;
  for (const FontToken &token : tokens) {
    theme.fonts.emplace(token.name, token);
    theme.font_order.push_back(token.name);
  }
  return theme;
}

/// Where the vendored copy of a font file is, from the repository's root. A
/// bundle that gathers files of several packages (Noto Sans) keeps each below
/// its own package's sources, so the file is looked for there when it isn't
/// directly under the bundle's own: in an `unhinted/variable` folder, or the
/// `fonts/variable` one that JetBrains Mono keeps its variable fonts in.
inline std::string VendoredPath(const FontRef &ref) {
  std::string direct = "vendor/fonts/" + ref.bundle + "/src/" + ref.file;
  std::error_code ignored;
  if (std::filesystem::exists(direct, ignored)) {
    return direct;
  }
  for (const auto &entry :
       std::filesystem::recursive_directory_iterator("vendor/fonts", ignored)) {
    const std::string path = entry.path().string();
    if (entry.path().filename() == ref.file &&
        path.find("/src/") != std::string::npos &&
        (path.find("/unhinted/variable") != std::string::npos ||
         path.find("/fonts/variable/") != std::string::npos)) {
      return path;
    }
  }
  return direct;
}

/// The bytes of a vendored font file; none when there is no such file. It reads
/// the file whole, as one block: a byte at a time takes seconds of a test's run
/// under the sanitizers and the mutation tester's instrumentation.
inline std::vector<std::uint8_t> ReadVendored(const FontRef &ref) {
  const std::string path = VendoredPath(ref);
  std::error_code error;
  const std::uintmax_t size = std::filesystem::file_size(path, error);
  std::ifstream stream(path, std::ios::binary);
  if (error || !stream) {
    return {};
  }
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
  // A stream reads characters; the bytes of a file are the same memory.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  stream.read(reinterpret_cast<char *>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
  bytes.resize(static_cast<std::size_t>(stream.gcount()));
  return bytes;
}

/// The font files of a theme as bytes, held in memory, which the text layer
/// reads by their index in `FontFiles`. It notes the indexes it was asked for.
class MemoryFonts final : public FontSource {
 public:
  /// A file and the name `Describe` gives it.
  struct File {
    std::string name;
    std::vector<std::uint8_t> bytes;
  };

  explicit MemoryFonts(std::vector<File> files) : files_(std::move(files)) {}

  /// The vendored file of each of the theme's `FontFiles`.
  static MemoryFonts Vendored(const Theme &theme) {
    std::vector<File> files;
    for (const FontRef &ref : FontFiles(theme)) {
      files.push_back({VendoredPath(ref), ReadVendored(ref)});
    }
    return MemoryFonts(std::move(files));
  }

  std::span<const std::uint8_t> Bytes(std::size_t file) override {
    asked_.push_back(file);
    return file < files_.size()
               ? std::span<const std::uint8_t>(files_.at(file).bytes)
               : std::span<const std::uint8_t>();
  }

  [[nodiscard]] std::string Describe(std::size_t file) const override {
    return file < files_.size() ? files_.at(file).name : "no such file";
  }

  /// Every index `Bytes` was asked for, in order.
  [[nodiscard]] const std::vector<std::size_t> &Asked() const { return asked_; }

 private:
  std::vector<File> files_;
  std::vector<std::size_t> asked_;
};

/// The fonts of a theme with the files they read, which they need as long as
/// they live.
class LoadedFonts {
 public:
  explicit LoadedFonts(Theme theme_in, double scale = 1)
      : theme_(std::move(theme_in)),
        files_(MemoryFonts::Vendored(theme_)),
        fonts_(Open(theme_, scale, files_)) {}

  Fonts &Get() { return fonts_; }
  [[nodiscard]] const MemoryFonts &Files() const { return files_; }

 private:
  static Fonts Open(const Theme &theme, double scale, MemoryFonts &files) {
    auto fonts = Fonts::Load(theme, scale, files);
    CHECK(fonts.has_value());
    return std::move(*fonts);
  }

  Theme theme_;
  MemoryFonts files_;
  Fonts fonts_;
};

}  // namespace solibre::display::testing

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_TEXT_FONT_FILES_H_
