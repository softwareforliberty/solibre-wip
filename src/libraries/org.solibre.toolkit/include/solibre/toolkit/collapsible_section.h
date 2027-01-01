// A collapsible section: a header over one content widget, which the user
// shows and hides (basic-widgets R15 to R19).
#ifndef SOLIBRE_TOOLKIT_COLLAPSIBLE_SECTION_H_
#define SOLIBRE_TOOLKIT_COLLAPSIBLE_SECTION_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <concepts>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Button;

namespace detail {
class ContentSlot;
}  // namespace detail

/// A header 28 units high, a chevron and the title, over one content widget 8
/// units below it. Expanded, as it is when made, the chevron points down and
/// the content shows; collapsed, it points right and the section is as high as
/// its header. The content of a collapsed section is hidden, not removed: it
/// draws nothing and takes no room, press or focus, and a field in it keeps
/// its text and caret. The header is one Tab stop, named `Collapse <title>`
/// or `Expand <title>`; a click on it, or Space or Enter while it has focus,
/// expands or collapses the section. The focus ring setting covers the header
/// only.
class SOLIBRE_TOOLKIT_EXPORT CollapsibleSection final : public Widget {
 public:
  /// An expanded section titled `title`, with no content, whose chevron is
  /// read for `application`, which must outlive the section.
  /// `Error::kOutOfRange` for a title that is not 1 to 128 bytes of display
  /// text.
  [[nodiscard]] static std::expected<std::unique_ptr<CollapsibleSection>, Error>
  Make(Application &application, const std::string &title);
  CollapsibleSection(const CollapsibleSection &) = delete;
  CollapsibleSection &operator=(const CollapsibleSection &) = delete;
  CollapsibleSection(CollapsibleSection &&) = delete;
  CollapsibleSection &operator=(CollapsibleSection &&) = delete;
  /// Takes the section out of its window, with its content.
  ~CollapsibleSection() override;

  /// Sets the title. `Error::kOutOfRange` for one `Make` refuses, changing
  /// nothing. In a turn already full of changes, the window may keep the old
  /// title.
  [[nodiscard]] std::expected<void, Error> SetTitle(std::string title);
  /// The title.
  [[nodiscard]] const std::string &Title() const;
  /// Expands or collapses the section, without calling `OnToggled`.
  void SetExpanded(bool expanded);
  /// Whether the content shows, which it does when the section is made.
  [[nodiscard]] bool IsExpanded() const;
  /// Sets what runs, on the thread of the event loop, with the new state when
  /// the user expands or collapses the section.
  void OnToggled(std::function<void(bool)> handler);

  /// Puts `content` under the header in place of any other, which is
  /// destroyed, and gives a reference to it, or the error of a rule it
  /// breaks, and the old content stays.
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
  explicit CollapsibleSection(Application &application);
  [[nodiscard]] std::expected<std::reference_wrapper<Widget>, Error> Place(
      std::unique_ptr<Widget> content);
  // Shows the state: the header's chevron and name, and the content's box.
  void Refresh();
  // What a click on the header does.
  void Click();

  Application *application_;
  std::string title_;
  bool expanded_ = true;
  bool has_content_ = false;
  std::function<void(bool)> on_toggled_;
  std::unique_ptr<Button> header_;
  std::unique_ptr<detail::ContentSlot> slot_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_COLLAPSIBLE_SECTION_H_
