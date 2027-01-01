// One content widget, replaceable, in a box of its own that is hidden or shown
// as one (basic-widgets R11, R16, R19). Internal.
#ifndef SOLIBRE_TOOLKIT_API_CONTENT_SLOT_H_
#define SOLIBRE_TOOLKIT_API_CONTENT_SLOT_H_

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <expected>
#include <functional>
#include <memory>

#include <solibre/toolkit/box.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit::detail {

/// One replaceable content widget in a box of its own, which is hidden or
/// shown as one.
class ContentSlot {
 public:
  /// The box the content is in, which the widget with the slot joins under
  /// its own node.
  [[nodiscard]] toolkit::Box &Box() { return box_; }

  /// Puts `content` in place of the old content, and gives a reference to it.
  /// The error for the rule broken, and the old content stays.
  [[nodiscard]] std::expected<std::reference_wrapper<Widget>, Error> Set(
      std::unique_ptr<Widget> content);

  /// Hides the box, and so the content and any set later, or shows it.
  void Hide(bool hidden);

 private:
  toolkit::Box box_;
  std::unique_ptr<Widget> content_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_CONTENT_SLOT_H_
