// What a typed key does to a plain field, without a worker: the field's model
// takes the text and the app hears it, as it does for a key the text input
// applies (file-tracking R39). For the tests of the API, whose fake platform
// has no fonts to lay a typed key out with.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_API_EDIT_FIELD_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_API_EDIT_FIELD_H_

#include <cstdint>
#include <string>

#include "../../../../../tests/support/cxx/expect.h"
#include "api/core_access.h"
#include "core/typing_record.h"
#include "core/typing_steps.h"
#include "harness.h"

namespace solibre::toolkit::testing {

/// Changes the text of the field `node` of `window` from `previous` to `text`,
/// as one edit the app hears with `OnEdited`.
template <typename AnyHarness>
void EditField(AnyHarness &harness, std::uint32_t window, std::uint32_t node,
               const std::string &previous, const std::string &text) {
  const auto texts = detail::CoreAccess::Texts(harness.App());
  solibre::testing::Expect(texts.has_value());
  if (!texts) {
    return;
  }
  const detail::TextChange change{.start = 0,
                                  .removed = previous,
                                  .inserted = text,
                                  .caret_before = previous.size(),
                                  .anchor_before = previous.size(),
                                  .caret_after = text.size(),
                                  .anchor_after = text.size()};
  texts->get().Apply(detail::FieldKey{.window = window, .node = node}, change,
                     false);
}

/// Enter in the field `node` of `window`: the app hears it with
/// `OnSubmitted`.
template <typename AnyHarness>
void SubmitField(AnyHarness &harness, std::uint32_t window,
                 std::uint32_t node) {
  constexpr std::uint32_t kReturn = 0xff0d;
  const auto texts = detail::CoreAccess::Texts(harness.App());
  solibre::testing::Expect(texts.has_value());
  if (texts) {
    solibre::testing::Expect(texts->get().Key(
        detail::FieldKey{.window = window, .node = node},
        display::protocol::app::Key{.window = window,
                                    .keysym = kReturn,
                                    .text = "\r",
                                    .pressed = true,
                                    .repeat = false,
                                    .modifiers = 0,
                                    .focus = static_cast<std::int32_t>(node),
                                    .time = 100}));
  }
}

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_API_EDIT_FIELD_H_
