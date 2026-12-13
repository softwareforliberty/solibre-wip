// What System Settings does with the result of a toolkit call that can fail
// and whose failure changes nothing it depends on.
#ifndef SOLIBRE_SYSTEM_SETTINGS_IGNORE_H_
#define SOLIBRE_SYSTEM_SETTINGS_IGNORE_H_

#include <expected>

#include <solibre/toolkit/error.h>

namespace solibre::systemsettings {

/// Drops what a toolkit call gave, for a caller that goes on whatever it says:
/// the values it sets are the spec's own, and a switch that is gone, or a
/// state that is set again by the next `variant`, depends on nothing here.
template <typename T>
void Ignore(const std::expected<T, toolkit::Error> & /*result*/) {}

/// Drops whether a window was shown: a refused window changes nothing.
inline void Ignore(bool /*shown*/) {}

}  // namespace solibre::systemsettings

#endif  // SOLIBRE_SYSTEM_SETTINGS_IGNORE_H_
