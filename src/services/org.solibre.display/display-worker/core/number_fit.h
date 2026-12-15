// Fitting a number to its cell (spreadsheet R15, ADR 0018): the value's
// shortest round-trip digits rounded, half away from zero, to the most
// significant digits, at most 15, whose text fits. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_NUMBER_FIT_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_NUMBER_FIT_H_

#include <functional>
#include <string>
#include <string_view>

namespace solibre::display {

/// The width in units of a text in `font.body`.
using TextMeasure = std::function<double(std::string_view)>;

/// The text for `digits`, the shortest round-trip text of a finite double
/// (what `std::to_chars` gives, or Number syntax), that fits `width` units:
/// plain decimal when 0 or 10^-5 <= |v| < 10^15, |v| rounded to 15 digits,
/// else scientific. A plain decimal never gives up a digit of its integer
/// part: when those don't fit it is scientific, and `###` when not even one
/// digit of that fits. The exponent is read with a bound, so any digits give
/// some text.
[[nodiscard]] std::string FitNumber(std::string_view digits, double width,
                                    const TextMeasure &measure);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_NUMBER_FIT_H_
