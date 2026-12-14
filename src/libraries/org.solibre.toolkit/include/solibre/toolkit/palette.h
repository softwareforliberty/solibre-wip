// A palette of swatches (image-editor R11).
#ifndef SOLIBRE_TOOLKIT_PALETTE_H_
#define SOLIBRE_TOOLKIT_PALETTE_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <vector>

#include <solibre/toolkit/color.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Box;
class PointerArea;

/// A grid of swatches, each 16 by 16 units with 2 units between, which the
/// user clicks with the left or the right button.
class SOLIBRE_TOOLKIT_EXPORT Palette final : public Widget {
 public:
  /// A palette of `DefaultColors()` in 10 columns.
  Palette();
  Palette(const Palette &) = delete;
  Palette &operator=(const Palette &) = delete;
  Palette(Palette &&) = delete;
  Palette &operator=(Palette &&) = delete;
  /// Takes the palette out of its window.
  ~Palette() override;

  /// The 20 colors of Image Editor's bottom bar, two rows of 10.
  [[nodiscard]] static std::span<const Color> DefaultColors();

  /// Shows `colors`, 1 to 256 of them, in `columns` columns, 1 to 32; else
  /// `Error::kOutOfRange`, changing nothing.
  [[nodiscard]] std::expected<void, Error> SetColors(
      std::span<const Color> colors, int columns);
  /// Sets what runs, on the thread of the event loop, when the user clicks a
  /// swatch, given its index and the button: a press and a release on the
  /// same swatch.
  void OnPicked(std::function<void(std::size_t index, PointerButton button)>
                    handler);

 private:
  /// Takes one event of a drag over the swatches.
  void Pointed(const PointerEvent &event);

  std::vector<std::unique_ptr<Box>> swatches_;
  std::unique_ptr<PointerArea> area_;
  int columns_ = 10;
  std::function<void(std::size_t, PointerButton)> on_picked_;
  // The swatch and button of a press that has not been released.
  std::size_t pressed_ = 0;
  bool has_pressed_ = false;
  PointerButton pressed_button_ = PointerButton::kLeft;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_PALETTE_H_
