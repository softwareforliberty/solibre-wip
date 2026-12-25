// A text (toolkit-demo R27, R51).
#ifndef SOLIBRE_TOOLKIT_LABEL_H_
#define SOLIBRE_TOOLKIT_LABEL_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <expected>
#include <memory>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

/// A text, drawn in the theme's body font and text colour until changed.
class SOLIBRE_TOOLKIT_EXPORT Label final : public Widget {
 public:
  /// A label of `text`, which may be empty.
  explicit Label(const std::string &text);
  /// A label of `text` in `font.body` and `color`, a colour role or token of
  /// the theme or `#rrggbb`, or the error the font or colour is refused with.
  [[nodiscard]] static std::expected<std::unique_ptr<Label>, Error> Body(
      const std::string &text, const std::string &color);
  /// A label of `text` in `font`, a font role of the theme, and `color` as
  /// `Body` says, or the error either is refused with.
  [[nodiscard]] static std::expected<std::unique_ptr<Label>, Error> Styled(
      const std::string &text, const std::string &font,
      const std::string &color);
  Label(const Label &) = delete;
  Label &operator=(const Label &) = delete;
  Label(Label &&) = delete;
  Label &operator=(Label &&) = delete;
  /// Takes the label out of its window.
  ~Label() override;

  /// The text, which the app last set, or the label was made with.
  [[nodiscard]] const std::string &Text() const;
  /// Sets the text: at most 4,096 bytes. It is also the label assistive tools
  /// read, up to 256 bytes, unless `SetLabel` has said otherwise.
  [[nodiscard]] std::expected<void, Error> SetText(std::string text);
  /// Links the label to `control`, in place of any earlier link: assistive
  /// tools read the label's text as the control's name. A control has any
  /// number of linked labels. `Error::kOutOfRange` for a `Label`, this one
  /// included, changing nothing. The link ends when either is destroyed.
  [[nodiscard]] std::expected<void, Error> SetFor(Widget &control);
  /// Ends the label's link, if it has one.
  void ClearFor();
  /// Sets the font: a font role of the theme, such as `font.title`.
  [[nodiscard]] std::expected<void, Error> SetFont(const std::string &font);
  /// Sets the colour: a role or token of the theme, or `#rrggbb`.
  [[nodiscard]] std::expected<void, Error> SetColour(const std::string &colour);
  /// Sets where the lines sit in the label's box.
  [[nodiscard]] std::expected<void, Error> SetAlign(TextAlign align);
  /// Sets whether the text breaks into lines at word breaks.
  [[nodiscard]] std::expected<void, Error> SetWrap(Wrap wrap);
  /// Sets the most lines drawn, 0 to 1,000; 0 draws all of them.
  [[nodiscard]] std::expected<void, Error> SetMaxLines(int lines);
  /// Sets what happens to the text the last line cannot hold.
  [[nodiscard]] std::expected<void, Error> SetOverflow(Overflow overflow);
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_LABEL_H_
