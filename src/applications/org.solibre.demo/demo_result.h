// What the demo's builders give back: a value, or the toolkit's rule that was
// broken.
#ifndef SOLIBRE_DEMO_DEMO_RESULT_H_
#define SOLIBRE_DEMO_DEMO_RESULT_H_

#include <expected>

#include <solibre/toolkit/error.h>

namespace solibre::demo {

/// A `T`, or the rule the toolkit says was broken.
template <typename T>
using Result = std::expected<T, toolkit::Error>;

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_DEMO_RESULT_H_
