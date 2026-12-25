// What a `DocumentController` is made of, shared by the files that carry out
// its work. Private to `api/`.
#ifndef SOLIBRE_APP_FRAMEWORK_API_DOCUMENT_IMPL_H_
#define SOLIBRE_APP_FRAMEWORK_API_DOCUMENT_IMPL_H_

#include <deque>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// jscpd:ignore-start (each file names the headers it uses)
#include <solibre/app-framework/document.h>
#include <solibre/app-framework/document_files.h>
#include <solibre/app-framework/file_chooser.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/menu.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/document_state.h"

namespace solibre::appframework {

namespace detail {

/// What a document calls to reach its controller, which empties it when the
/// controller goes.
struct DocumentLink {
  std::function<void()> refused;
};

/// What gives a document its link.
struct DocumentBinder {
  static void Bind(Document &document, std::shared_ptr<DocumentLink> link) {
    document.link_ = std::move(link);
  }
};

}  // namespace detail

/// What the controller is made of. Everything here runs on the thread of the
/// event loop.
// The members are the controller's own, shared by the files that work on it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct DocumentController::Impl {
  Impl(toolkit::Application &application, DocumentFiles &files,
       FileChoosers &choosers, MakeDocument make, DocumentOptions options)
      : application_(&application),
        files_(&files),
        choosers_(&choosers),
        make_(std::move(make)),
        options_(std::move(options)),
        state_(options_.untitled_name, options_.extension) {}
  ~Impl();
  Impl(const Impl &) = delete;
  Impl &operator=(const Impl &) = delete;
  Impl(Impl &&) = delete;
  Impl &operator=(Impl &&) = delete;

  /// What the controller keeps of an open document.
  struct Entry {
    std::unique_ptr<Document> document;
    std::shared_ptr<detail::DocumentLink> link;
    toolkit::Window *window = nullptr;
    // Whether the controller is closing the window, which is not the window
    // ending of itself.
    bool closing = false;
  };

  /// Hears one Save or Open window, naming its dialog.
  class ChooserLink final : public ChooserAnswers {
   public:
    ChooserLink(Impl &owner, detail::DialogId dialog)
        : owner_(&owner), dialog_(dialog) {}
    void OpenAnswered(std::optional<std::string> path) override;
    void SaveAnswered(std::optional<SaveTarget> target) override;
    /// The layer closed the window itself: its answer is not the user's.
    void LayerClosed() { layer_closed_ = true; }
    /// The controller is going: what the window answers now is not heard.
    void Detach() { owner_ = nullptr; }

   private:
    Impl *owner_;
    detail::DialogId dialog_;
    bool layer_closed_ = false;
  };

  struct Chooser {
    std::unique_ptr<ChooserLink> link;
    std::unique_ptr<FileChooser> chooser;
  };

  // Starting, the menus and what the app does to them (document.cc).
  [[nodiscard]] std::expected<void, toolkit::Error> Start();
  void BuildMenus();
  void UpdateMenus() const;
  /// `action`, as a function that does nothing once the controller is gone.
  [[nodiscard]] std::function<void()> Guarded(
      std::function<void()> action) const;
  void Focused(detail::DocId doc);
  void Gone(detail::DocId doc);
  void Bind(detail::DocId doc, Entry &entry);

  // Taking the state's effects, one after another, none within another
  // (document_effects.cc).
  void Apply(const detail::Effects &effects);
  detail::Effects Carry(const detail::Effect &effect);
  void Act(const detail::Effect &effect);
  detail::Effects Read(const std::string &path);
  detail::Effects ShowDocument(const detail::Effect &effect);
  detail::Effects Settle(detail::DocId doc);
  detail::Effects Write(const detail::Effect &effect);
  detail::Effects ShowAlert(const detail::Effect &effect);
  detail::Effects ShowChooser(const detail::Effect &effect);
  void ChosenToSave(detail::DialogId dialog, const std::string &folder,
                    const std::string &typed);
  void ChooserClosed(detail::DialogId dialog);
  void CloseDialog(detail::DialogId dialog);
  void RaiseDialog(detail::DialogId dialog);
  void CloseDocument(detail::DocId doc);

  toolkit::Application *application_;
  DocumentFiles *files_;
  FileChoosers *choosers_;
  MakeDocument make_;
  DocumentOptions options_;
  detail::DocumentState state_;
  // Ends every callback made for the controller once it is gone.
  std::shared_ptr<int> life_ = std::make_shared<int>(0);
  std::map<detail::DocId, Entry> entries_;
  // The document that read `staged_path_`, until its window is shown.
  std::unique_ptr<Document> staged_;
  std::string staged_path_;
  // Documents closed, kept until the effects being carried are done.
  std::vector<Entry> dropped_;
  std::map<detail::DialogId, toolkit::Dialog *> alerts_;
  std::map<detail::DialogId, Chooser> choosers_open_;
  // The links of choosers gone, kept until the effects being carried are done.
  std::vector<std::unique_ptr<ChooserLink>> dropped_chooser_links_;
  std::deque<detail::Effect> pending_;
  bool draining_ = false;
  std::optional<toolkit::Error> failed_;
  toolkit::MenuItem *close_ = nullptr;
  toolkit::MenuItem *save_ = nullptr;
  toolkit::MenuItem *save_as_ = nullptr;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::appframework

#endif  // SOLIBRE_APP_FRAMEWORK_API_DOCUMENT_IMPL_H_
