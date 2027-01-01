// The Controls page's `Slider` section (canvas-slider R27; slider-follow-ups
// R20, R21): sliders across and upright, with tick marks and without.
#ifndef SOLIBRE_DEMO_PAGES_SLIDER_SECTION_H_
#define SOLIBRE_DEMO_PAGES_SLIDER_SECTION_H_

#include <solibre/toolkit/column.h>

#include "demo_result.h"

namespace solibre::demo {

/// Adds to `section` its sliders, and the caption that says `Volume`'s value.
[[nodiscard]] Result<void> AddSliders(toolkit::Column &section);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_SLIDER_SECTION_H_
