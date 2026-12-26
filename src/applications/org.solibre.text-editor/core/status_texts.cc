#include "status_texts.h"

#include <cstdint>
#include <string>

namespace solibre::texteditor {

std::string PositionText(std::uint64_t line, std::uint64_t column) {
  return "Ln " + std::to_string(line) + ", Col " + std::to_string(column);
}

std::string LineCountText(std::uint64_t lines) {
  return std::to_string(lines) + (lines == 1 ? " line" : " lines");
}

std::string SelectionText(std::uint64_t selected) {
  return selected == 0 ? std::string() : std::to_string(selected) + " selected";
}

}  // namespace solibre::texteditor
