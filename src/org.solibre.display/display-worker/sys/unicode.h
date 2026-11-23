// `UnicodeText` over libunibreak and SheenBidi (toolkit-demo R7): the only
// place either library's header appears.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_UNICODE_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_UNICODE_H_

#include <cstddef>
#include <string_view>
#include <vector>

#include "core/unicode.h"

namespace solibre::display {

class Unicode final : public UnicodeText {
 public:
  /// Initialises libunibreak's tables. Build it before the sandbox: it makes
  /// no analysis then, and every later call allocates only.
  Unicode();

  [[nodiscard]] std::vector<LineBreak> LineBreaks(
      std::string_view text) override;
  [[nodiscard]] std::vector<bool> Graphemes(std::string_view text) override;
  [[nodiscard]] std::vector<Segment> Words(std::string_view text) override;
  [[nodiscard]] BidiParagraph Bidi(std::string_view paragraph,
                                   BaseDirection direction) override;
  [[nodiscard]] std::vector<VisualRun> Reorder(const BidiParagraph &paragraph,
                                               std::size_t begin,
                                               std::size_t end) override;
  [[nodiscard]] std::vector<ScriptTag> Scripts(std::string_view text) override;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_UNICODE_H_
