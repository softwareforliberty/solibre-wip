// What the tests and the harnesses that drive a text area in the worker's core
// share: showing the committed window, and reading a rope's text.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SHOWN_TEXT_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SHOWN_TEXT_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "../../../../../../tests/support/cxx/expect.h"
#include "core/scene_tree.h"
#include "core/window_scene.h"
#include "scene/area_editor.h"
#include "scene/text_rope.h"

namespace solibre::display::testing {

/// The text of `text`, joined.
[[nodiscard]] inline std::string Joined(const scene::TextRope &text) {
  std::string joined;
  text.ForEachChunk(0, text.Size(), [&joined](std::string_view piece) {
    joined.append(piece);
  });
  return joined;
}

/// A rope of `text`.
[[nodiscard]] inline scene::TextRope RopeOf(std::string_view text) {
  auto made = scene::TextRope::FromBytes(text);
  solibre::testing::Expect(made.has_value());
  return made.value_or(scene::TextRope());
}

/// An edit of `text`: `[start, end)` becomes `put`. The text is the text
/// after.
[[nodiscard]] inline AreaChange EditOf(scene::TextRope &text, std::size_t start,
                                       std::size_t end, std::string_view put) {
  const auto after = text.Replace(start, end, put);
  solibre::testing::Expect(after.has_value());
  AreaChange change{start, end, RopeOf(put), after.value_or(text)};
  text = change.text;
  return change;
}

/// Commits the trees and shows window `window` of them: its first frame is
/// made, and then it is given the focus.
[[nodiscard]] inline std::unique_ptr<WindowScene> ShownFocused(
    SceneTrees &trees, WindowId window, std::int64_t now,
    const Styling &styling) {
  (void)trees.Commit();
  auto scene =
      std::make_unique<WindowScene>(window, trees.Committed(window)->tree);
  scene->OnCommit(trees.Committed(window)->tree, {}, now, styling);
  (void)scene->Frame(now, styling);
  scene->OnFocus(true, now);
  return scene;
}

}  // namespace solibre::display::testing

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SHOWN_TEXT_H_
