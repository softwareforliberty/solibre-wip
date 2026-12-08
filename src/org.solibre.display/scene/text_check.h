// Whether bytes are a text (the spec's Definitions): valid UTF-8 with no NUL,
// by the quickest path the machine runs, or by one a test names. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_TEXT_CHECK_H_
#define SOLIBRE_DISPLAY_SCENE_TEXT_CHECK_H_

#include <cstdint>
#include <string_view>

namespace solibre::display::scene {

/// The ways to check that bytes are a text: one byte at a time, by the lookup
/// validator over plain C++ (which any machine runs, slowly, so that its
/// algorithm is tested wherever it is), and by NEON or SSSE3 instructions.
enum class TextCheckPath : std::uint8_t {
  kScalar,
  kPlainLookup,
  kNeon,
  kSsse3,
};

/// Whether this machine can run the path.
[[nodiscard]] bool TextCheckRuns(TextCheckPath path);

/// Whether the bytes are a text (the spec's Definitions): valid UTF-8, with no
/// NUL, by the quickest path this machine runs.
[[nodiscard]] bool IsText(std::string_view bytes);

/// The same by a path, which `TextCheckRuns` says the machine can run: a path
/// it can't run gives false.
[[nodiscard]] bool IsText(std::string_view bytes, TextCheckPath path);

}  // namespace solibre::display::scene

#endif  // SOLIBRE_DISPLAY_SCENE_TEXT_CHECK_H_
