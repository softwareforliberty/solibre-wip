// One document's window (text-editor R20, R22, Document window): a window
// holding a text area that fills it, wired to the document's view model.
#ifndef SOLIBRE_TEXT_EDITOR_DOCUMENT_WINDOW_H_
#define SOLIBRE_TEXT_EDITOR_DOCUMENT_WINDOW_H_

// jscpd:ignore-start (a header names the headers it uses, as its source does)
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/area_text.h>
#include <solibre/toolkit/text_area.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/document_text.h"
#include "document_model.h"

namespace solibre::texteditor {

/// One document's window.
class DocumentWindow {
 public:
  /// What a window tells its owner. Each runs on the thread of the event
  /// loop, and none after the owner has destroyed the window.
  struct Handlers {
    /// The close button or Super+W was pressed: the window stays until the
    /// owner calls `Close`.
    std::function<void()> on_close_asked;
    /// The window gained the keyboard focus.
    std::function<void()> on_focused;
    /// The text is edited, or is the saved text again.
    std::function<void(bool edited)> on_edited;
    /// The worker refused the text that was set (no memory).
    std::function<void()> on_refused;
    /// In the turn after `Close`, when the owner may destroy the window.
    std::function<void()> on_closed;
  };

  /// How `Open` ended.
  enum class Opened : std::uint8_t {
    kOpened,
    /// The display refused the window.
    kNoWindow,
    /// The text isn't UTF-8 text.
    kNotText,
    /// The toolkit can't hold the text.
    kNoMemory,
  };

  /// A window of `application`, which is connected. It outlives the window.
  DocumentWindow(toolkit::Application &application, Handlers handlers);
  DocumentWindow(const DocumentWindow &) = delete;
  DocumentWindow &operator=(const DocumentWindow &) = delete;
  DocumentWindow(DocumentWindow &&) = delete;
  DocumentWindow &operator=(DocumentWindow &&) = delete;
  /// Stops the handlers the toolkit keeps from running. The window, if open,
  /// is the toolkit's, and goes when the loop ends.
  ~DocumentWindow();

  /// Makes the window titled `title`, 640 by 480, holding `text`, which is set
  /// in the window's first transaction. After a failure no window is left.
  [[nodiscard]] Opened Open(const std::string &title, std::string_view text);
  /// Sets the window's title.
  void SetTitle(const std::string &title);
  /// Raises the window and gives it the focus.
  void Raise();
  /// Closes the window at the end of the turn, and tells `on_closed` after.
  void Close();
  /// The text area's text.
  [[nodiscard]] toolkit::AreaText Text() const;
  /// The line ending of the document's file, which a save writes.
  void SetEnding(Ending ending);
  [[nodiscard]] Ending LineEnding() const;
  /// The text written to the document's file: edits are compared with it.
  void Saved(toolkit::AreaText text);

 private:
  // What the handlers the toolkit keeps reach: it outlives the window, which
  // may be destroyed before the toolkit has closed its own.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  struct Shared {
    explicit Shared(Handlers given)
        : handlers(std::move(given)), model([this](bool edited) {
            if (live && handlers.on_edited) {
              handlers.on_edited(edited);
            }
          }) {}

    Handlers handlers;
    DocumentModel model;
    // The text area while the window is open, else null.
    toolkit::TextArea *area = nullptr;
    bool live = true;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  toolkit::Application *application_;
  std::shared_ptr<Shared> shared_;
  toolkit::Window *window_ = nullptr;
};

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_DOCUMENT_WINDOW_H_
