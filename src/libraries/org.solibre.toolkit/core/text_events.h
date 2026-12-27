// What the toolkit's text input hears of the worker (file-tracking R39, R40,
// R45): the keys, presses, focus and shown size of the fields and areas whose
// text the toolkit edits, and the worker's answers to an area's text. The
// dispatch gives each message to it with the field or area it names; what the
// input does with them is its own. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_TEXT_EVENTS_H_
#define SOLIBRE_TOOLKIT_CORE_TEXT_EVENTS_H_

#include <cstdint>

#include "protocol/app.h"
#include "typing_steps.h"

namespace solibre::toolkit::detail {

class TextEvents {
 public:
  TextEvents() = default;
  TextEvents(const TextEvents &) = delete;
  TextEvents &operator=(const TextEvents &) = delete;
  TextEvents(TextEvents &&) = delete;
  TextEvents &operator=(TextEvents &&) = delete;
  virtual ~TextEvents() = default;

  /// A key (with its event's time) while `field` has the keyboard focus:
  /// whether the field or area took it, so the window's key handler does not
  /// hear it.
  virtual bool Key(const FieldKey &field,
                   const display::protocol::app::Key &key) = 0;
  /// A press, drag or release on `field`.
  virtual void Pointer(const FieldKey &field,
                       const display::protocol::app::TextPointer &pointer) = 0;
  /// `field` gained or lost the keyboard focus.
  virtual void Focus(const FieldKey &field, bool focused) = 0;
  /// The shown size and top of `field`.
  virtual void Viewport(
      const FieldKey &field,
      const display::protocol::app::TextViewport &viewport) = 0;
  /// The worker applied the text of `serial` in area `area`; never for the
  /// serial 0 of a worker that does not number its texts.
  virtual void AreaSet(const FieldKey &area, std::uint32_t serial) = 0;
  /// The worker refused the text or change of `serial` in area `area`.
  virtual void AreaRefused(const FieldKey &area, std::uint32_t serial) = 0;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TEXT_EVENTS_H_
