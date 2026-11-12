// A C string as a std::string, for the tests of the C interface.
#ifndef SOLIBRE_UDEV_TESTS_C_TEXT_H_
#define SOLIBRE_UDEV_TESTS_C_TEXT_H_

#include <string>

namespace solibre::udev {

/// Gives the text of `text`, or `<null>` for a null pointer, so a check can
/// compare it with `==` and a null shows in the failure.
inline std::string Text(const char *text) {
  return text == nullptr ? "<null>" : std::string(text);
}

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_TESTS_C_TEXT_H_
