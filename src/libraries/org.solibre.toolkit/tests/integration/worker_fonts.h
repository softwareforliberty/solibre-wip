// The fonts of the toolkit's layout tests that also hold the worker's: the
// worker's fake shaper and rule-based Unicode analysis, made at a scale by a
// `TextFontsMaker` the way the app's own maker makes the real ones.
#ifndef SOLIBRE_TOOLKIT_TESTS_INTEGRATION_WORKER_FONTS_H_
#define SOLIBRE_TOOLKIT_TESTS_INTEGRATION_WORKER_FONTS_H_

#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "../../../../services/org.solibre.display/tests/display-worker/core/rule_unicode.h"
#include "../../../../services/org.solibre.display/tests/drawing/fixtures.h"
#include "core/text_layouts.h"
#include "kit/unique_fd.h"
#include "scene/area_layout.h"
#include "scene/text_layout.h"
#include "scene/unicode.h"

namespace solibre::toolkit::testing {

class WorkerFonts final : public detail::TextFonts {
 public:
  explicit WorkerFonts(double scale) : shaper_(scale) {}
  /// The sample theme the worker's own tests use.
  [[nodiscard]] const display::Theme &Theme() const override { return theme_; }
  display::TextShaper &Shaper() override { return shaper_; }
  display::UnicodeText &Unicode() override { return unicode_; }

 private:
  display::testing::FakeShaper shaper_;
  display::Theme theme_ = display::testing::SampleTheme();
  display::testing::RuleUnicode unicode_;
};

class WorkerMaker final : public detail::TextFontsMaker {
 public:
  std::expected<std::unique_ptr<detail::TextFonts>, std::string> Make(
      std::string_view /*theme_text*/, std::vector<kit::UniqueFd> /*fonts*/,
      double scale) override {
    return std::make_unique<WorkerFonts>(scale);
  }
};

/// The worker's own layout of an area `width` wide at `scale`, which a test
/// compares the toolkit's with.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that every case reads.
struct WorkerLayout {
  WorkerLayout(double scale, double width)
      : shaper(scale),
        layouter(shaper, unicode, scale),
        area(layouter, unicode, display::testing::kSampleBodyId, width) {}
  display::testing::FakeShaper shaper;
  display::testing::RuleUnicode unicode;
  display::TextLayouter layouter;
  display::AreaLayout area;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::toolkit::testing

#endif  // SOLIBRE_TOOLKIT_TESTS_INTEGRATION_WORKER_FONTS_H_
