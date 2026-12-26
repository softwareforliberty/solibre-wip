// The texts of Text Editor's status bar (toolkit-polish R36). Pure.
#ifndef SOLIBRE_TEXT_EDITOR_CORE_STATUS_TEXTS_H_
#define SOLIBRE_TEXT_EDITOR_CORE_STATUS_TEXTS_H_

#include <cstdint>
#include <string>

namespace solibre::texteditor {

/// `Ln <line>, Col <column>`, such as `Ln 4, Col 12`.
[[nodiscard]] std::string PositionText(std::uint64_t line,
                                       std::uint64_t column);

/// `<n> lines`, `1 line` for one.
[[nodiscard]] std::string LineCountText(std::uint64_t lines);

/// `<n> selected` while something is selected, else empty.
[[nodiscard]] std::string SelectionText(std::uint64_t selected);

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_CORE_STATUS_TEXTS_H_
