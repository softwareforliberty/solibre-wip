// A link: a button drawn as a link (toolkit-parts R72, R73).
#ifndef SOLIBRE_TOOLKIT_LINK_H_
#define SOLIBRE_TOOLKIT_LINK_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Box;
class Label;

/// A button with the accessibility role `link`, as GTK's `GtkLinkButton` and
/// WinUI's `HyperlinkButton` are: its text in `font.body` and `link.text`, or
/// `link.visited` once visited, always underlined 1 unit, with no fill or
/// border, one line ending in an ellipsis when wider than its box, and
/// `text.secondary` while disabled. It takes focus and Tab, and activation by a
/// click, Enter and Space, as a `Button` does. The pointer over an enabled
/// link is a pointing hand.
class SOLIBRE_TOOLKIT_EXPORT Link final : public Widget {
 public:
  /// A link of `text`, 1 to 255 bytes of display text, to `url`, if any, 9 to
  /// 255 bytes starting `https://`. A value outside those ranges is left out,
  /// as `SetText` and `SetUrl` would refuse it: the text then is empty.
  explicit Link(const std::string &text,
                std::optional<std::string> url = std::nullopt);
  Link(const Link &) = delete;
  Link &operator=(const Link &) = delete;
  Link(Link &&) = delete;
  Link &operator=(Link &&) = delete;
  /// Takes the link out of its window.
  ~Link() override;

  /// Sets the text; `Error::kOutOfRange` for a text outside 1 to 255 bytes of
  /// display text, changing nothing.
  [[nodiscard]] std::expected<void, Error> SetText(std::string text);
  /// Sets the URL, or takes it away with none; `Error::kOutOfRange` for one
  /// that is not 9 to 255 bytes starting `https://`, changing nothing.
  [[nodiscard]] std::expected<void, Error> SetUrl(
      std::optional<std::string> url);
  /// The URL, if it has one.
  [[nodiscard]] const std::optional<std::string> &Url() const { return url_; }
  /// Sets whether the link takes activation and focus, as `Button::SetEnabled`
  /// does.
  [[nodiscard]] std::expected<void, Error> SetEnabled(bool enabled);
  /// Sets what runs, on the thread of the event loop, when the link is
  /// activated. With none, activating it does nothing, as there is no web
  /// browser to open the URL.
  void OnClicked(std::function<void()> handler);
  /// Sets whether activating the link makes it visited. Off unless set.
  void SetTracksVisited(bool tracks);
  /// Sets whether the link is drawn visited, whether or not it tracks.
  void SetVisited(bool visited);
  /// Whether the link is drawn visited.
  [[nodiscard]] bool Visited() const { return visited_; }

 private:
  // Draws the text and the line in the colour the state says.
  void ApplyColor();

  std::function<void()> on_clicked_;
  std::optional<std::string> url_;
  bool tracks_ = false;
  bool visited_ = false;
  bool enabled_ = true;
  std::unique_ptr<Label> text_;
  std::unique_ptr<Box> line_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_LINK_H_
