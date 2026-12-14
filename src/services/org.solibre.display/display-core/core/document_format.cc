#include "document_format.h"

#include <cstddef>
#include <string_view>

namespace solibre::display {

namespace {

constexpr std::string_view kCsvEnding = ".csv";

char Lowered(char byte) {
  return byte >= 'A' && byte <= 'Z' ? static_cast<char>(byte - 'A' + 'a')
                                    : byte;
}

}  // namespace

DocumentFormat FormatOf(std::string_view path) {
  // `rfind` gives npos without a slash, and one past it is the start.
  const std::string_view last = path.substr(path.rfind('/') + 1);
  if (last.size() < kCsvEnding.size()) {
    return DocumentFormat::kText;
  }
  const std::string_view ending = last.substr(last.size() - kCsvEnding.size());
  for (std::size_t at = 0; at < kCsvEnding.size(); ++at) {
    if (Lowered(ending[at]) != kCsvEnding[at]) {
      return DocumentFormat::kText;
    }
  }
  return DocumentFormat::kCsv;
}

}  // namespace solibre::display
