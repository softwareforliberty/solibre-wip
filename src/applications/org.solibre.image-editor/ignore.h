// The result of a toolkit call that cannot fail in a way the app can mend.
#ifndef SOLIBRE_IMAGE_EDITOR_IGNORE_H_
#define SOLIBRE_IMAGE_EDITOR_IGNORE_H_

#include <expected>

#include <solibre/toolkit/error.h>

namespace solibre::imageeditor {

/// Drops `result`, whose failure leaves the widget as it was.
template <typename T>
void Ignore(const std::expected<T, toolkit::Error> &result) {
  static_cast<void>(result);
}

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_IGNORE_H_
