// A group box: a title above a bordered box of one content widget
// (basic-widgets R11 to R14).
#ifndef SOLIBRE_TOOLKIT_GROUP_BOX_H_
#define SOLIBRE_TOOLKIT_GROUP_BOX_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <concepts>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Label;
class Row;

namespace detail {
class ContentSlot;
}  // namespace detail

/// A title, one line ending in an ellipsis, 8 units above a rounded box with
/// a border, padded 12 units, which holds one content widget and takes the
/// height left. Without a title there is no line and no gap for one. The box
/// with no content is empty. The group's accessible name is its title, none
/// without one, unless `SetLabel` gives one. Disabling it dims the title and
/// disables the content.
class SOLIBRE_TOOLKIT_EXPORT GroupBox final : public Widget {
 public:
  /// A group box with `title`, or none, and no content. `Error::kOutOfRange`
  /// for a title that is not 1 to 255 bytes of display text.
  [[nodiscard]] static std::expected<std::unique_ptr<GroupBox>, Error> Make(
      const std::optional<std::string> &title);
  GroupBox(const GroupBox &) = delete;
  GroupBox &operator=(const GroupBox &) = delete;
  GroupBox(GroupBox &&) = delete;
  GroupBox &operator=(GroupBox &&) = delete;
  /// Takes the box out of its window, with its content.
  ~GroupBox() override;

  /// Sets or removes the title. `Error::kOutOfRange` for one `Make` refuses,
  /// changing nothing. In a turn already full of changes, the window may keep
  /// the old title.
  [[nodiscard]] std::expected<void, Error> SetTitle(
      std::optional<std::string> title);
  /// The title, or none.
  [[nodiscard]] const std::optional<std::string> &Title() const;

  /// Puts `content` in the box in place of any other, which is destroyed, and
  /// gives a reference to it, or the error of a rule it breaks, and the old
  /// content stays.
  // jscpd:ignore-start (a constrained template, so it is declared in each class
  // that takes content)
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> SetContent(
      std::unique_ptr<W> content) {
    return detail::AsPlaced<W>(
        Place(std::unique_ptr<Widget>(std::move(content))));
  }
  // jscpd:ignore-end

 private:
  GroupBox();
  [[nodiscard]] std::expected<std::reference_wrapper<Widget>, Error> Place(
      std::unique_ptr<Widget> content);

  std::optional<std::string> title_;
  std::unique_ptr<Row> title_row_;
  std::unique_ptr<Label> title_label_;
  std::unique_ptr<detail::ContentSlot> slot_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_GROUP_BOX_H_
