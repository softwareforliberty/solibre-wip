// The port an app gives the document layer for the Save and Open windows
// (spreadsheet R53, app-framework R10): `MakeFileChoosers` makes one over the
// file-chooser library, and a test gives its own.
#ifndef SOLIBRE_APP_FRAMEWORK_FILE_CHOOSER_H_
#define SOLIBRE_APP_FRAMEWORK_FILE_CHOOSER_H_

#include <memory>
#include <optional>
#include <string>

namespace solibre::appframework {

// jscpd:ignore-start (the file-chooser library's own types, which the port
// adapts field by field, hold the same members: the port names nothing of
// the library, app-framework R30)

/// What a Save window chose: the folder, and the name as typed.
struct SaveTarget {
  /// The folder the Save window was pressed Save in.
  std::string folder;
  /// The name as typed, which may hold no extension.
  std::string name;
};

/// What a `FileChooser` tells the layer that made it, once, after its window
/// has gone (toolkit-parts R41): an Open window calls `OpenAnswered` and a
/// Save window `SaveAnswered`, each with none for nothing chosen: the window
/// escaped, or closed by its close button or Super+W, or by the chooser's
/// `Close`. It is called on the thread of the event loop, and the chooser may
/// be destroyed in it.
class ChooserAnswers {
 public:
  ChooserAnswers() = default;
  ChooserAnswers(const ChooserAnswers &) = delete;
  ChooserAnswers &operator=(const ChooserAnswers &) = delete;
  ChooserAnswers(ChooserAnswers &&) = delete;
  ChooserAnswers &operator=(ChooserAnswers &&) = delete;
  virtual ~ChooserAnswers() = default;

  /// An Open window was pressed Open on `path`, or chose nothing.
  virtual void OpenAnswered(std::optional<std::string> path) = 0;
  /// A Save window was pressed Save, or chose nothing.
  virtual void SaveAnswered(std::optional<SaveTarget> target) = 0;
};

/// One Save or Open window, made by `FileChoosers::Make`.
class FileChooser {
 public:
  FileChooser() = default;
  FileChooser(const FileChooser &) = delete;
  FileChooser &operator=(const FileChooser &) = delete;
  FileChooser(FileChooser &&) = delete;
  FileChooser &operator=(FileChooser &&) = delete;
  virtual ~FileChooser() = default;

  /// Shows the Save window, its name field holding `name`, beginning in
  /// `folder` when that isn't empty, else in the folder of `path`, the
  /// document's file, when that is below the home folder, else in the
  /// documents folder (text-editor's Save and Open windows). False when the
  /// display refuses it.
  [[nodiscard]] virtual bool ShowSave(const std::string &name,
                                      const std::string &folder,
                                      const std::string &path) = 0;
  /// Shows the Open window, beginning as the Save window does. False when
  /// the display refuses it.
  [[nodiscard]] virtual bool ShowOpen(const std::string &folder,
                                      const std::string &path) = 0;
  /// Raises the window and gives it the focus.
  virtual void Raise() = 0;
  /// Closes the window at the end of the turn, then answers none in the
  /// next.
  virtual void Close() = 0;
};

// jscpd:ignore-end

/// What an app gives the document layer to make its Save and Open windows.
class FileChoosers {
 public:
  FileChoosers() = default;
  FileChoosers(const FileChoosers &) = delete;
  FileChoosers &operator=(const FileChoosers &) = delete;
  FileChoosers(FileChoosers &&) = delete;
  FileChoosers &operator=(FileChoosers &&) = delete;
  virtual ~FileChoosers() = default;

  /// A chooser that tells `answers`, which outlives it.
  [[nodiscard]] virtual std::unique_ptr<FileChooser> Make(
      ChooserAnswers &answers) = 0;
};

}  // namespace solibre::appframework

#endif  // SOLIBRE_APP_FRAMEWORK_FILE_CHOOSER_H_
