// What a progress bar's value means (basic-widgets R5, R6, R9): whether it is
// one, the share of the track its bar takes, and its percentage's text. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_PROGRESS_SHARE_H_
#define SOLIBRE_TOOLKIT_CORE_PROGRESS_SHARE_H_

#include <string>

namespace solibre::toolkit::detail {

/// The thousandths of a whole track.
inline constexpr int kWholeTrack = 1000;

/// Whether a progress bar takes `value`: from 0 to 1.
[[nodiscard]] bool IsShare(double value);

/// The share `value` of a track, to the nearest thousandth.
[[nodiscard]] int Thousandths(double value);

/// `value` times 100 with exactly `places`, 0 to 3, then `%`, rounded to the
/// nearest, halves up; but a value below 1 never shows 100: it shows the
/// greatest percentage below 100 the places allow.
[[nodiscard]] std::string PercentageText(double value, int places);

/// The text of the longest percentage at `places`: 100.
[[nodiscard]] std::string WidestPercentage(int places);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_PROGRESS_SHARE_H_
