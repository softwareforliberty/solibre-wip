// The model of a field the toolkit holds (file-tracking R39, R40): its text,
// and the caret and the end of the selection that stays put, as bytes. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_FIELD_MODEL_H_
#define SOLIBRE_TOOLKIT_CORE_FIELD_MODEL_H_

#include <cstddef>
#include <string>

namespace solibre::toolkit::detail {

// A plain value: its members are its interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct FieldModel {
  std::string text;
  std::size_t caret = 0;
  std::size_t anchor = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_FIELD_MODEL_H_
