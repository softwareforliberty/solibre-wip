// A pointer area: a box that tells the app where it is pressed and dragged
// (canvas-slider R4, R5).
#ifndef SOLIBRE_TOOLKIT_POINTER_AREA_H_
#define SOLIBRE_TOOLKIT_POINTER_AREA_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <chrono>
#include <concepts>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/modifiers.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

/// A button that presses a pointer area.
enum class PointerButton : std::uint8_t { kLeft, kRight, kMiddle };

/// What a pointer event tells of its press. Every `kPress` is followed by one
/// `kRelease` or `kCancel`.
enum class PointerPhase : std::uint8_t {
  kPress,
  kDrag,
  kRelease,
  /// The press ended with no release: the area was disabled, hidden or taken
  /// out of its window, its window closed, its worker was replaced, or the
  /// display's core restarted.
  kCancel,
};

/// A press, drag, release or cancel on a pointer area.
struct PointerEvent {
  /// What the event tells of its press.
  PointerPhase phase = PointerPhase::kPress;
  /// The button that made the press.
  PointerButton button = PointerButton::kLeft;
  /// Units from the area's left edge, to 1/256 unit; negative or past the
  /// area's width in a drag that left it.
  double x = 0;
  /// Units from the area's top edge, as `x` is from the left.
  double y = 0;
  /// The modifiers held at the event.
  Modifiers modifiers = Modifiers::None();
  /// The input event's time, on the clock key events use.
  std::chrono::milliseconds time{0};
};

/// A box holding one widget or none, as large as it unless given a size,
/// that draws nothing of its own. A press of the left, right or middle button
/// on it, or on anything in it that isn't a control or a linked label, made
/// with no other button held, and each move and the release with that button,
/// run `OnPointer`; with one area inside another, only the innermost hears.
/// It takes no keyboard focus.
class SOLIBRE_TOOLKIT_EXPORT PointerArea final : public Widget {
 public:
  /// A pointer area with no content.
  PointerArea();
  PointerArea(const PointerArea &) = delete;
  PointerArea &operator=(const PointerArea &) = delete;
  PointerArea(PointerArea &&) = delete;
  PointerArea &operator=(PointerArea &&) = delete;
  /// Takes the area and its content out of its window.
  ~PointerArea() override;

  /// Sets the content, which the area owns, in place of any it had, and gives
  /// a reference to it, or the rule that was broken. The content is destroyed
  /// when it fails.
  // jscpd:ignore-start (a constrained template, so it is declared in each class
  // that takes content)
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> SetContent(
      std::unique_ptr<W> content) {
    return detail::AsPlaced<W>(
        Place(std::unique_ptr<Widget>(std::move(content))));
  }
  // jscpd:ignore-end

  /// Sets what runs, on the thread of the event loop, for each press, drag,
  /// release and cancel on the area. An empty function stops it. A handler may
  /// destroy the area.
  void OnPointer(std::function<void(const PointerEvent &event)> handler);

  // jscpd:ignore-start (each class that takes content declares its `Place` and
  // its slot)
 private:
  [[nodiscard]] std::expected<std::reference_wrapper<Widget>, Error> Place(
      std::unique_ptr<Widget> content);

  std::unique_ptr<Widget> content_;
  // jscpd:ignore-end
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_POINTER_AREA_H_
