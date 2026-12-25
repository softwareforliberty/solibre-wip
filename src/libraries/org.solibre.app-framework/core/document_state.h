// A document app's state (text-editor R19 to R22 and R24 to R28, made generic
// for every app by spreadsheet R52): its documents, which window last had the
// keyboard focus, and the dialogs and alerts shown. Each call says
// what happened and gives the effects to carry out; none touches a file or a
// window. Pure.
#ifndef SOLIBRE_APP_FRAMEWORK_CORE_DOCUMENT_STATE_H_
#define SOLIBRE_APP_FRAMEWORK_CORE_DOCUMENT_STATE_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/app-framework/document_files.h>

namespace solibre::appframework::detail {

/// What reading a path gave: the file's identity once the app took it, or
/// why not.
using OpenResult = std::variant<FileId, ReadFailure, Refusal>;

/// A document, named for as long as it is open. A number is never given
/// again.
using DocId = std::uint32_t;

/// A dialog or alert, named for as long as it is shown. A number is never
/// given again.
using DialogId = std::uint32_t;

/// What the state keeps of one document.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct OpenDocument {
  DocId id = 0;
  /// The file's path, or empty for a document with none.
  std::string path;
  /// The file's identity, when it has one.
  std::optional<FileId> file;
  /// The untitled number of a document with no file, from 1.
  int untitled = 0;
  bool edited = false;
  /// Whether a watch follows the file (R8): false until the edge says it made
  /// one with `Tracked`.
  bool tracked = false;
  /// Whether the file was deleted from under the document (R11); the document
  /// stays edited until a save gives it a file.
  bool deleted = false;
  /// Whether a Changed came while another alert or the Save window of the
  /// document showed, and so waits (R35).
  bool pending_changed = false;
  /// Whether the window holds the content it was last given (R33): from
  /// `Accepted`, after which a refusal never closes it.
  bool held = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The alerts a document app shows, each named for the dialog it opens.
enum class AlertKind : std::uint8_t {
  kNotAFile,
  kNoMemory,
  kUnreadable,
  kOpenFailed,
  kSaveFailed,
  kReplace,
  kSaveChanges,
  kTooBig,
  /// The file changed under the document (R14); `Effect::changed_flags`
  /// holds `kChangedEdited` and `kChangedUndoable` (R34).
  kChanged,
};

/// The flags of a Changed alert, in `Effect::changed_flags`: whether the
/// document is edited, and whether the reload can be undone (R34).
inline constexpr int kChangedEdited = 1;
inline constexpr int kChangedUndoable = 2;

/// The buttons of an alert.
enum class AlertButton : std::uint8_t {
  kOk,
  kCancel,
  kReplace,
  kDontSave,
  kSave,
  /// Changed's cancel (R16).
  kKeepAsIs,
  kReload,
};

/// Where the watcher says a document's file is now (R7).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Location {
  /// The file's current path, or none when it has no name left.
  std::optional<std::string> path;
  /// Whether `path` is below the Trash (R13).
  bool in_trash = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Something for the views to do.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Effect {
  enum class Kind : std::uint8_t {
    /// Read and decode `path`, then tell the state with `ReadDone`.
    kRead,
    /// Make `doc`'s window, titled `name`, holding the text just read from
    /// `path`, the document's file, or empty for an untitled document, whose
    /// `path` is empty.
    kShowDocument,
    /// Raise `doc`'s window and give it the focus.
    kRaiseDocument,
    /// Close `doc`'s window.
    kCloseDocument,
    /// Set `doc`'s window's title to `name`.
    kRetitle,
    /// Show the Save window `dialog` of `doc`, its name field holding `name`.
    /// It begins in `folder` when that isn't empty, else in the folder of
    /// `path`, the document's file, when that is below the home folder, else
    /// in `documents`.
    kShowSave,
    /// Show the Open window `dialog`, beginning in the folder of `path`, the
    /// focused document's file, as the Save window does.
    kShowOpen,
    /// Show an alert `dialog` of `alert` for `name`; `error` is the system's
    /// for `kOpenFailed` and `kSaveFailed`.
    kShowAlert,
    /// Close the dialog or alert `dialog`.
    kCloseDialog,
    /// Raise the dialog or alert `dialog`.
    kRaiseDialog,
    /// Write `doc`'s text as it stands to `path`, replacing the file when
    /// `replace` is true, which keeps its mode, else making a new one; then
    /// tell the state with `Written`.
    kWrite,
    /// Quit the application, with code 0: no edited document is left.
    kQuit,
    /// End any edit open in `doc`'s window, then tell the state with
    /// `Settled`: true to go on, false to drop what waited (R27).
    kSettle,
    /// Watch `file`, the file at `path` that `doc` holds (R8), then tell the
    /// state with `Tracked`, and with `Changed` when the file is no longer
    /// `file` (R3).
    kWatch,
    /// Make `doc`'s watch follow the file now at `path`, which a save just
    /// wrote (R12).
    kFollow,
    /// End `doc`'s watch.
    kUnwatch,
    /// Ask where `doc`'s file is now (R7, R10), then tell the state with
    /// `Located`.
    kLocate,
    /// Reload `doc` from `path`, its file (R15): snapshot its content, read
    /// the file as an open does and give the bytes to the document's `Read`;
    /// then tell the state with `Reloaded`.
    kReload,
    /// Put `path`, the document's file, first in the recent documents (R20).
    kRecentAdd,
    /// The recent entry `previous` takes the path `path` (R21).
    kRecentMove,
    /// Drop the recent entry `path` (R21).
    kRecentDrop,
  };

  Kind kind = Kind::kRead;
  DocId doc = 0;
  DialogId dialog = 0;
  AlertKind alert = AlertKind::kNotAFile;
  std::string path;
  /// For `kRecentMove`, the path the entry had.
  std::string previous;
  std::string folder;
  std::string name;
  /// For `kWatch`, the identity of the file to watch.
  std::optional<FileId> file;
  int error = 0;
  /// For a `kChanged` alert, its flags; the state sets edited, and the edge
  /// sets undoable from the snapshot's reservation before showing it.
  int changed_flags = 0;
  bool replace = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What a step asks of the outside world, in order.
using Effects = std::vector<Effect>;

/// Which of the File menu's items that act on a document window are enabled.
struct MenuState {
  bool close = false;
  bool save = false;
  bool save_as = false;
};

/// An app's documents and dialogs, as a state that takes events.
class DocumentState {
 public:
  /// A state whose Save window suggests `untitled` for a document with no
  /// file, and where a saved name with no `.` gains `extension` (R32).
  explicit DocumentState(std::string untitled = "Untitled",
                         std::string extension = "")
      : default_name_(std::move(untitled)), extension_(std::move(extension)) {}

  /// The app has started: with `opening` false, one untitled document;
  /// with it true, none, only those it is asked to open (R19).
  [[nodiscard]] Effects Start(bool opening);
  /// `reopen`: an untitled document (R19).
  [[nodiscard]] Effects Reopen();
  /// File ▸ New: an untitled document.
  [[nodiscard]] Effects New();

  /// The app is asked to open `path` (R22): it is read first.
  [[nodiscard]] static Effects Open(const std::string &path);
  /// What reading `path` gave: a document window, a raise of the one that
  /// holds the same file, or an alert.
  [[nodiscard]] Effects ReadDone(const std::string &path,
                                 const OpenResult &result);
  /// The worker refused the text of `doc`'s window (R10, R22): the window
  /// closes and No memory shows.
  [[nodiscard]] Effects ContentRefused(DocId doc);

  /// `doc`'s window has the keyboard focus. A window that isn't open is
  /// ignored.
  void Focused(DocId doc);
  /// Whether `doc`'s text differs from what is saved (R20): its title follows.
  [[nodiscard]] Effects Edited(DocId doc, bool edited);
  /// The edge made `doc`'s watch (`kWatch`), or could not: only a tracked
  /// document follows its file (R8).
  void Tracked(DocId doc, bool tracked);
  /// The watch reported `doc`'s file moved to `path` (R9): its path and title
  /// follow, edited as it was, and its recent entry. A move into the Trash,
  /// which `in_trash` says `path` is, is a deletion (R13). An untracked
  /// document ignores it.
  [[nodiscard]] Effects Moved(DocId doc, const std::string &path,
                              bool in_trash = false);
  /// The watch reported `doc`'s file deleted (R11): the document stays open,
  /// edited and untracked, its recent entry goes, and its Save acts as Save
  /// As. An untracked document ignores it.
  [[nodiscard]] Effects Deleted(DocId doc);
  /// The watch reported `doc`'s file changed by another process (R14): the
  /// Changed alert shows, whether `doc` is edited or not; nothing reloads
  /// until its Reload is pressed. While another alert or the Save window of
  /// `doc` shows, it waits, once however many came (R35). An untracked
  /// document ignores it.
  [[nodiscard]] Effects Changed(DocId doc);
  /// How a `kReload` of `doc` ended (R15): the file's identity the read took,
  /// or why not, as an open's. On success `doc` is not edited and its watch
  /// follows the file; otherwise it stays edited and the alert that failure
  /// shows on an open shows.
  [[nodiscard]] Effects Reloaded(DocId doc, const OpenResult &result);
  /// The window of `doc` holds the content it was last given (R33): from now
  /// on a refusal never closes it.
  void Accepted(DocId doc);
  /// The window of `doc` refused the content it was given after `Read`
  /// returned (R33, R40): before `Accepted` the window closes; after it, No
  /// memory shows and the window stays, `doc` edited when `of_reload` says the
  /// refusal is the reload's, whose step the edge then takes back (R15).
  [[nodiscard]] Effects Refused(DocId doc, bool of_reload);
  /// Where `doc`'s file is (`kLocate`, R10): taken as a move or a deletion
  /// when it differs, then what waited for the answer goes on, a Save writing
  /// to the file's current path and a Reload reading it (R15). An answer
  /// nothing waits for, such as one asked before the recent documents are
  /// written, only follows the file.
  [[nodiscard]] Effects Located(DocId doc, const Location &where);

  /// File ▸ Save for `doc` (R24): settles it, then writes its file, or on an
  /// untitled document acts as Save As. While `doc` has a Save window or an
  /// alert, raises that instead; while it settles, nothing.
  [[nodiscard]] Effects Save(DocId doc);
  /// File ▸ Save As… for `doc` (R25): settles it, then shows its Save window;
  /// raises the window instead when it is shown, and does nothing while `doc`
  /// settles.
  [[nodiscard]] Effects SaveAs(DocId doc);
  /// `doc` settled (`kSettle`): with `done` true what waited on it goes on,
  /// with false it is dropped. A document that waits on nothing is ignored. A
  /// quit that was held while the last wait ended starts then.
  [[nodiscard]] Effects Settled(DocId doc, bool done);
  /// The Save window `dialog` was pressed Save with the file `name` in
  /// `folder`, which `taken` says already exists: it closes, then Replace
  /// shows, or the write begins.
  [[nodiscard]] Effects SaveChosen(DialogId dialog, const std::string &folder,
                                   const std::string &name, bool taken);
  /// How a `kWrite` of `doc` ended: the file's identity, or the system's
  /// error. A document no longer open is ignored.
  [[nodiscard]] Effects Written(DocId doc,
                                const std::expected<FileId, int> &result);

  /// Closing `doc`'s window (R27), by its close button, Super+W or Close
  /// Window: it settles, then an unedited one closes and an edited one shows
  /// Save changes; one with a Save window or an alert has that raised instead;
  /// while it settles, nothing.
  [[nodiscard]] Effects Close(DocId doc);
  /// `doc`'s window is gone and nothing asked it to be (the display refused
  /// or ended it): the document and its dialogs go.
  [[nodiscard]] Effects Gone(DocId doc);

  /// Quitting (R28): every document settles, then every shown Save window,
  /// Open window and alert is closed and Save changes shows for each edited
  /// document in turn, one ending the quit by Cancel or a save that doesn't
  /// finish. It gives `kQuit` once none is left. A document that fails to
  /// settle drops the quit. While any document settles for another reason,
  /// the quit is held until that wait ends, either way.
  [[nodiscard]] Effects Quit();
  /// Whether quitting now loses nothing: no document is edited and no window
  /// of the app's but documents' is shown.
  [[nodiscard]] bool CanQuit() const;

  /// File ▸ Open… (R26): shows the Open window, or raises it.
  [[nodiscard]] Effects OpenWindow();
  /// The Open window `dialog` was pressed Open on `path`: it closes, then
  /// `path` is opened as R22 says.
  [[nodiscard]] Effects OpenChosen(DialogId dialog, const std::string &path);

  /// The button of the alert `dialog` was pressed.
  [[nodiscard]] Effects Pressed(DialogId dialog, AlertButton button);
  /// The dialog or alert `dialog` was escaped, closed by its close button or
  /// Super+W: a Save or Open window closes, an alert is as pressing its
  /// Cancel, or its OK.
  [[nodiscard]] Effects Escaped(DialogId dialog);

  /// The name a Save window's `name` saves as: with no `.` in it, gaining the
  /// extension the state was given (R32); the caller asks whether that name
  /// is taken, and gives it to `SaveChosen`.
  [[nodiscard]] std::string SavedName(const std::string &name) const;
  /// The document, or null when none is open with that id.
  [[nodiscard]] const OpenDocument *Find(DocId doc) const;
  /// The documents, in the order they were opened.
  [[nodiscard]] const std::vector<OpenDocument> &Documents() const {
    return documents_;
  }
  /// The title `doc`'s window has (R20), empty when it isn't open.
  [[nodiscard]] std::string Title(DocId doc) const;
  /// The document window that last had the keyboard focus, which the File
  /// menu acts on.
  [[nodiscard]] std::optional<DocId> FocusedDocument() const;
  /// Which menu items are enabled now.
  [[nodiscard]] MenuState Menu() const;
  /// The alerts shown, as dialog ids in the order they were shown.
  [[nodiscard]] std::vector<DialogId> Alerts() const;
  /// The Save window or alert `doc` has shown, if one.
  [[nodiscard]] std::optional<DialogId> DialogOf(DocId doc) const;
  /// The Open window shown, if it is.
  [[nodiscard]] std::optional<DialogId> OpenDialog() const;

 private:
  // A dialog or alert shown: its owner, and for a Save window or a Replace
  // alert what was typed, which Replace's Cancel shows again.
  struct ShownDialog {
    enum class Kind : std::uint8_t { kSave, kOpen, kAlert };

    DialogId id = 0;
    Kind kind = Kind::kAlert;
    AlertKind alert = AlertKind::kNotAFile;
    DocId doc = 0;
    std::string folder;
    std::string name;
  };
  // A write in progress for a document: where it goes, as `Written` says it
  // ended.
  struct Pending {
    DocId doc = 0;
    std::string path;
  };

  // What a document waits on the settle for.
  struct Wait {
    enum class Action : std::uint8_t { kSave, kSaveAs, kClose, kQuit, kReload };

    DocId doc = 0;
    Action action = Action::kSave;
  };

  /// R16: `doc` keeps its content, which now differs from the file: edited.
  Effects KeepAsIs(DocId doc);
  /// R15: the read of `doc`'s file, its path now known; none when the file
  /// has no name left.
  Effects ReadFile(DocId doc);
  /// Whether a reload of `doc` is between its press and the start of its read
  /// (R35).
  [[nodiscard]] bool ReloadStarting(DocId doc) const;
  /// What the press of `button` on the alert `dialog`, which is shown, asks
  /// for.
  Effects PressedAlert(DialogId dialog, AlertButton button);
  /// Whether a save of `doc` is settling, locating or writing (R35).
  [[nodiscard]] bool SaveInProgress(DocId doc) const;
  /// Whether `doc` has a dialog shown or a step under way that a Changed
  /// alert waits behind (R35).
  [[nodiscard]] bool DocumentBusy(DocId doc) const;
  /// Shows the Changed alert that waited (R35), once nothing of `doc`'s own
  /// is left to wait for.
  void ReleaseChanged(DocId doc, Effects &effects);
  /// The alert that a read of `name` ending in `result`, which isn't a file's
  /// identity, shows on an open.
  Effect ShowOpenFailure(const OpenResult &result, const std::string &name,
                         DocId doc);
  /// The Changed alert `doc` shows, if one.
  [[nodiscard]] std::optional<DialogId> ChangedAlertOf(DocId doc) const;
  /// What goes on once `doc`'s edit settled for `action`.
  Effects SettledDone(DocId doc, Wait::Action action);
  /// What goes on once `doc`'s file was located for `action`.
  Effects LocatedThen(DocId doc, Wait::Action action);
  /// Starts `doc`'s save: asking where its file is first when it has a watch
  /// (R10).
  Effects SaveNow(DocId doc);
  /// Writes `doc`'s file, its path now known, or asks where to save it.
  Effects SaveLocated(DocId doc);
  /// Shows `doc`'s Save window, asking where its file is first when it has a
  /// watch.
  Effects SaveAsNow(DocId doc);
  /// Shows `doc`'s Save window, its path now known.
  Effects SaveAsLocated(DocId doc);
  /// The `kLocate` of `doc`, which `Located` then goes on from with `action`.
  Effects Locate(DocId doc, Wait::Action action);
  Effects CloseNow(DocId doc);
  Effects QuitNow();
  /// Starts `action` of `doc`: its `kSettle`.
  Effect BeginWait(DocId doc, Wait::Action action);
  // What closing or saving a document as a new name does first: nothing for a
  // document that is gone or waits, the raise of the dialog it shows, or the
  // wait for `action`.
  [[nodiscard]] Effects BeginWhenFree(DocId doc, Wait::Action action);
  [[nodiscard]] bool Waiting(DocId doc) const;
  /// Runs the quit held during a wait, once no wait is left.
  Effects ReleaseHeldQuit();
  /// The quit's walk, when the wait that ended was the last of its settles and
  /// none of them failed.
  Effects EndedQuitWait();
  Effects ShowUntitled();
  /// The effect that gives `doc`'s window `title`.
  static Effect Retitled(DocId doc, std::string title);
  /// The effects that watch the file `document` holds (R8), follow it to
  /// `document`'s path after a save (R12), and put it first in the recent
  /// documents (R20).
  static Effect WatchOf(const OpenDocument &document);
  static Effect FollowOf(const OpenDocument &document);
  static Effect RecentAddOf(const OpenDocument &document);
  /// Takes `document`'s file as now at `path`.
  Effects Follow(OpenDocument &document, const std::string &path) const;
  /// The effect that ends `doc`'s watch before the document goes: none when
  /// it has no watch.
  [[nodiscard]] Effects UnwatchBeforeRemoval(DocId doc) const;
  /// Forgets `doc` and closes its window: its watch ends first.
  Effects Closed(DocId doc);
  Effect ShowAlert(AlertKind kind, const std::string &name, int error,
                   DocId doc = 0);
  Effect ShowSave(OpenDocument &document, const std::string &folder,
                  const std::string &name);
  Effect WriteTo(const OpenDocument &document, std::string path, bool replace);
  static Effect RaiseDialog(DialogId dialog);
  Effect CloseDialog(DialogId dialog);
  Effects Walk();
  Effects Finish(DocId doc);
  Effects Decided(DocId doc, AlertButton button, Effects effects);
  [[nodiscard]] ShownDialog *FindDialog(DialogId id);
  [[nodiscard]] OpenDocument *FindDocument(DocId doc);
  void Remove(DocId doc);

  std::string default_name_;
  std::string extension_;
  std::vector<OpenDocument> documents_;
  // The documents by when they last had the focus, the latest first.
  std::vector<DocId> recent_;
  std::vector<ShownDialog> dialogs_;
  std::vector<Pending> writes_;
  // The documents that close once their save ends in a write, as Save changes'
  // Save asked.
  std::vector<DocId> after_save_;
  // The documents waiting on the settle, and for what.
  std::vector<Wait> waits_;
  // The documents waiting on where their file is, and for what.
  std::vector<Wait> locating_;
  // The documents whose file a reload is reading (`kReload` given, `Reloaded`
  // not yet).
  std::vector<DocId> reading_;
  // Whether a quit was asked during a wait, which starts when the waits end,
  // and whether one of the quit's own waits ended in false.
  bool quit_held_ = false;
  bool quit_dropped_ = false;
  // Whether a quit is walking the edited documents.
  bool quitting_ = false;
  DocId next_doc_ = 1;
  DialogId next_dialog_ = 1;
};

}  // namespace solibre::appframework::detail

#endif  // SOLIBRE_APP_FRAMEWORK_CORE_DOCUMENT_STATE_H_
