// What Text Editor's views do with the result of a toolkit call that can fail
// and whose failure changes nothing they depend on.
#ifndef SOLIBRE_TEXT_EDITOR_IGNORE_H_
#define SOLIBRE_TEXT_EDITOR_IGNORE_H_

#include <expected>

#include <solibre/toolkit/error.h>

namespace solibre::texteditor {

/// Drops what a toolkit call gave, for a view that goes on whatever it says:
/// the values it sets are the spec's own, and a title or a raise changes
/// nothing the owner depends on.
template <typename T>
void Ignore(const std::expected<T, toolkit::Error> & /*result*/) {}

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_IGNORE_H_
