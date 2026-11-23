// The one composition point: the platform the toolkit runs on, made by `sys/`
// (toolkit-demo R3, R55). Declared here and defined in `sys/`, so that the
// toolkit's other layers reach `sys/` through `core/` alone.
#ifndef SOLIBRE_TOOLKIT_CORE_PLATFORM_H_
#define SOLIBRE_TOOLKIT_CORE_PLATFORM_H_

#include <expected>
#include <memory>

#include <solibre/toolkit/error.h>

#include "ports.h"

namespace solibre::toolkit::detail {

/// Connects to the display's app socket and makes the platform over it.
/// `Error::kNotConnected` when nothing is there to connect to.
[[nodiscard]] std::expected<std::unique_ptr<Platform>, Error> ConnectPlatform();

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_PLATFORM_H_
