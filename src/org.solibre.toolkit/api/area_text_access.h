// The one route from the toolkit's classes to an `AreaText`'s body.
#ifndef SOLIBRE_TOOLKIT_API_AREA_TEXT_ACCESS_H_
#define SOLIBRE_TOOLKIT_API_AREA_TEXT_ACCESS_H_

#include <memory>
#include <utility>

#include <solibre/toolkit/area_text.h>

#include "core/area_text_body.h"

namespace solibre::toolkit::detail {

class AreaTextAccess {
 public:
  /// The text that `body` holds.
  [[nodiscard]] static AreaText Make(std::shared_ptr<const AreaTextBody> body) {
    return AreaText(std::move(body));
  }
  /// The body of `text`, or null for the empty text.
  [[nodiscard]] static const std::shared_ptr<const AreaTextBody> &Body(
      const AreaText &text) {
    return text.body_;
  }
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_AREA_TEXT_ACCESS_H_
