// A color well (image-editor R10, R15).
#ifndef SOLIBRE_TOOLKIT_COLOR_WELL_H_
#define SOLIBRE_TOOLKIT_COLOR_WELL_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <expected>
#include <functional>
#include <memory>

#include <solibre/toolkit/color.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Application;
class Box;
class ColorPicker;

namespace detail {
struct PickerLink;
}  // namespace detail

/// A box, 32 by 32 units, showing a color. A left click on it, or Space while
/// it is focused, makes it the app's active well and shows the app's picker,
/// which then edits its color.
class SOLIBRE_TOOLKIT_EXPORT ColorWell final : public Widget {
 public:
  /// A black well of the `application`, which must outlive it.
  explicit ColorWell(Application &application);
  ColorWell(const ColorWell &) = delete;
  ColorWell &operator=(const ColorWell &) = delete;
  ColorWell(ColorWell &&) = delete;
  ColorWell &operator=(ColorWell &&) = delete;
  /// Takes the well out of its window, and out of the picker if it is the
  /// active well.
  ~ColorWell() override;

  /// Shows `color`, calling no `OnChanged`. While the well is active the
  /// picker shows the color too.
  [[nodiscard]] std::expected<void, Error> SetColor(const Color &color);
  /// The color the well shows.
  [[nodiscard]] Color GetColor() const;
  /// Sets whether the well takes clicks and focus.
  [[nodiscard]] std::expected<void, Error> SetEnabled(bool enabled);
  /// Sets what runs, on the thread of the event loop, each time the picker
  /// changes the well's color, given the color, which `GetColor` then gives.
  void OnChanged(std::function<void(Color color)> handler);

 private:
  friend class ColorPicker;

  /// The picker changed the color: shows it and calls the handler.
  void PickerChanged(const Color &color);
  /// Shows or hides the active-well ring.
  void SetActive(bool active);
  /// Makes this the active well and shows the picker.
  void Activate();

  Application *application_;
  std::shared_ptr<detail::PickerLink> link_;
  std::unique_ptr<Box> inner_;
  Color color_;
  std::function<void(Color)> on_changed_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_COLOR_WELL_H_
