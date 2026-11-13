// A KDL v2 parser: the one public header of the KDL library. Pure; no
// system call and no exception.
#ifndef SOLIBRE_KDL_KDL_H_
#define SOLIBRE_KDL_KDL_H_

#include <cstddef>
#include <string>

namespace solibre::kdl {

/// Where and why a document can't be parsed.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value with one helper to print it.
struct ParseError {
  std::size_t line = 0;    // 1-based
  std::size_t column = 0;  // 1-based, in code points
  std::string problem;

  /// `<line>:<column>: <problem>`.
  [[nodiscard]] std::string Message() const {
    return std::to_string(line) + ":" + std::to_string(column) + ": " + problem;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::kdl

#endif  // SOLIBRE_KDL_KDL_H_
