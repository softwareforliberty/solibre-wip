// What a `DocumentController` is made of, shared by the files that carry out
// its work. Private to `api/`.
#ifndef SOLIBRE_APP_FRAMEWORK_API_DOCUMENT_IMPL_H_
#define SOLIBRE_APP_FRAMEWORK_API_DOCUMENT_IMPL_H_

#include <cstdint>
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
#include <solibre/app-framework/recent_store.h>
#include <solibre/file-operations/watcher.h>
#include <solibre/memory/memory.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/descriptor_watch.h>
#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/menu.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/document_state.h"
#include "core/recent_documents.h"

namespace solibre::appframework {

namespace detail {

/// What a document calls to reach its controller, which empties it when the
/// controller goes.
struct DocumentLink {
  std::function<void()> refused;
  /// The window holds what `Read` last gave.
  std::function<void()> accepted;
  /// An Undo or Redo of the document has returned.
  std::function<void()> asked;
};

/// What one reload keeps (document_reload.cc).
struct ReloadRecord;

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
  /// `watcher` and `recent` are null when the controller makes its own at
  /// `Start`.
  Impl(toolkit::Application &application, DocumentFiles &files,
       FileChoosers &choosers, MakeDocument make, DocumentOptions options,
       fileoperations::FileWatcher *watcher, RecentStore *recent)
      : application_(&application),
        files_(&files),
        choosers_(&choosers),
        make_(std::move(make)),
        options_(std::move(options)),
        state_(options_.untitled_name, options_.extension),
        watcher_(watcher),
        recent_store_(recent) {}
  ~Impl();
  Impl(const Impl &) = delete;
  Impl &operator=(const Impl &) = delete;
  Impl(Impl &&) = delete;
  Impl &operator=(Impl &&) = delete;

  /// What the controller keeps of an open document.
  struct Entry {
    std::unique_ptr<Document> document;
    /// The room kept for the snapshot of a Reload, in the document's stack's
    /// memory, from the Changed alert to the press (R34). Declared after the
    /// document, so it is freed before the stack goes.
    std::unique_ptr<memory::FallibleText> reserved;
    /// How many reloads the document has had, which number its steps' keys.
    std::uint32_t reloads = 0;
    /// What the window has been given and not yet held (R15, R33): nothing,
    /// the content of a reload's `Read`, or of an Undo or Redo of one.
    enum class Unheld : std::uint8_t { kNone, kReload, kReversal };
    Unheld unheld = Unheld::kNone;
    /// The reloads whose steps may still be on the stack, by the low half of
    /// their keys; an expired one is gone from it.
    std::map<std::uint64_t, std::weak_ptr<detail::ReloadRecord>> records;
    /// The key of the record whose `Read` ran last, the reload's or a
    /// reversal's.
    std::optional<std::uint64_t> last_read;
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

  // Following each document's file and keeping the recent documents
  // (document_tracking.cc).
  void StartTracking();
  /// Whether anything, a link included, is at `path`, as the app's files say.
  [[nodiscard]] bool PathExists(const std::string &path) const;
  /// Carries out the effects of following the file and the recent documents,
  /// and gives any other to `Act`.
  detail::Effects Track(const detail::Effect &effect);
  /// `kWatch`: watches the file `doc` holds (R8, R3).
  detail::Effects Watch(const detail::Effect &effect);
  /// `kFollow`: the watch follows the file saved or reloaded (R12).
  void Follow(const detail::Effect &effect);
  /// `kLocate`: where `doc`'s file is now (R7, R10, R13).
  detail::Effects Locate(detail::DocId doc);
  /// The recent effects (R20, R21): the list changes, and is kept once the
  /// effects being carried are done.
  void Recent(const detail::Effect &effect);
  /// What the watcher reports, each as R9, R11, R13 and R14 say.
  void OnReports();
  /// Writes the recent documents when they differ from those kept, after
  /// asking where each tracked document's file is (R10, R26).
  void KeepRecent();
  /// Makes the File menu's Open Recent submenu in `menu`, after the item
  /// before it (R19; open_recent.cc).
  void AddRecentMenu(toolkit::Menu &menu);
  /// Rebuilds the Open Recent submenu when the recent documents differ from
  /// what it shows (R22, R25).
  void RebuildRecentMenu();
  /// Picking the Open Recent entry of `path`: nothing at the path drops the
  /// entry first, then the path is opened (R23).
  void OpenRecent(const std::string &path);
  [[nodiscard]] detail::Location WhereIs(detail::DocId doc) const;
  /// The folder the Save window `effect` shows begins in (R11): the one the
  /// state gave, but a deleted document's last folder only while it is below
  /// the home folder, outside the Trash, and there.
  [[nodiscard]] std::string SaveFolder(const detail::Effect &effect) const;

  // Reload (document_reload.cc).
  /// `kReload`: reads `doc`'s file again into the same document, as one undo
  /// step named `Reload` (R15, R34).
  detail::Effects Reload(detail::DocId doc);
  /// Keeps room for the snapshot of a reload of `doc`, as the Changed alert
  /// shows; whether the room could be had, which the alert says (R34).
  [[nodiscard]] bool ReserveSnapshot(detail::DocId doc);
  /// Puts the step of a reload that `Read` took on the stack (R15, R34).
  void PushReloadStep(detail::DocId doc, Entry &entry,
                      const std::shared_ptr<detail::ReloadRecord> &record,
                      bool held);
  /// The window of `doc` holds what `Read` last gave (R33).
  void WindowAccepted(detail::DocId doc);
  /// The window of `doc` refused what `Read` gave after it returned (R15,
  /// R33): the reload's own is taken back, a reversal's put back, and any
  /// other is only No memory.
  void WindowRefused(detail::DocId doc);
  /// An Undo or Redo of `doc` has returned: the step of a reversal whose
  /// `Read` failed at the call goes back where it was (R15).
  void AskedDone(detail::DocId doc);
  /// The latest reload of the document `entry` of `doc`, or null.
  [[nodiscard]] static std::shared_ptr<detail::ReloadRecord> LatestReload(
      const Entry &entry);

  toolkit::Application *application_;
  DocumentFiles *files_;
  FileChoosers *choosers_;
  MakeDocument make_;
  DocumentOptions options_;
  detail::DocumentState state_;
  // The watcher, the controller's own or the one it was given, and the watch
  // on its descriptor, which goes before it.
  fileoperations::FileWatcher *watcher_;
  std::unique_ptr<fileoperations::FileWatcher> own_watcher_;
  std::optional<toolkit::DescriptorWatch> watch_;
  RecentStore *recent_store_;
  std::unique_ptr<RecentStore> own_recent_store_;
  detail::RecentDocuments recent_;
  // The list as the store last took it, and whether it may differ now.
  std::vector<std::string> kept_;
  bool recent_changed_ = false;
  bool keeping_ = false;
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
  // The Open Recent submenu, and the paths it shows once built.
  toolkit::Submenu *recent_menu_ = nullptr;
  std::optional<std::vector<std::string>> shown_recent_;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::appframework

#endif  // SOLIBRE_APP_FRAMEWORK_API_DOCUMENT_IMPL_H_
