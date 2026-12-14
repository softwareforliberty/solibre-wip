// The app's color picker (image-editor R12 to R15).
#ifndef SOLIBRE_TOOLKIT_COLOR_PICKER_H_
#define SOLIBRE_TOOLKIT_COLOR_PICKER_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <memory>

#include <solibre/toolkit/export.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Application;
class ColorWell;

namespace detail {
class CoreAccess;
}  // namespace detail

/// The app's one `Colors` window, which edits the active well's color. The
/// application keeps it, and makes the window when a well is first activated.
class SOLIBRE_TOOLKIT_EXPORT ColorPicker final {
 public:
  ColorPicker(const ColorPicker &) = delete;
  ColorPicker &operator=(const ColorPicker &) = delete;
  ColorPicker(ColorPicker &&) = delete;
  ColorPicker &operator=(ColorPicker &&) = delete;
  ~ColorPicker();

  /// The application's picker, made at the first call; it lives as long as
  /// the application.
  [[nodiscard]] static ColorPicker &Of(Application &application);

  /// Whether the Colors window is shown.
  [[nodiscard]] bool IsShown() const;
  /// Closes the Colors window, if it is shown, and leaves no well active.
  void Close();
  /// The well the picker edits, or null.
  [[nodiscard]] ColorWell *ActiveWell() const;

 private:
  friend class ColorWell;
  friend class detail::CoreAccess;

  struct State;

  explicit ColorPicker(Application &application);

  /// Makes `well` the active well, shows its color and the window, raising
  /// the window when it was shown.
  void Activate(ColorWell &well);
  /// Makes the Colors window, with the controls showing the color.
  void Show();
  /// The active well's color was set by the app.
  void ActiveSet(ColorWell &well);

  std::unique_ptr<State> state_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_COLOR_PICKER_H_
