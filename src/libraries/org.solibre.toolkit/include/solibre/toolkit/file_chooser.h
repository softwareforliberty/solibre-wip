// The port an app gives the document layer for the Save and Open windows
// (spreadsheet R53, Toolkit API).
#ifndef SOLIBRE_TOOLKIT_FILE_CHOOSER_H_
#define SOLIBRE_TOOLKIT_FILE_CHOOSER_H_

#include <memory>
#include <string>

namespace solibre::toolkit {

/// What a `FileChooser` tells the layer that made it. Each is called on the
/// thread of the event loop, and none after the chooser's `Closed`.
class ChooserAnswers {
 public:
  ChooserAnswers() = default;
  ChooserAnswers(const ChooserAnswers &) = delete;
  ChooserAnswers &operator=(const ChooserAnswers &) = delete;
  ChooserAnswers(ChooserAnswers &&) = delete;
  ChooserAnswers &operator=(ChooserAnswers &&) = delete;
  virtual ~ChooserAnswers() = default;

  /// A Save window was pressed Save with the name `name`, as typed, in
  /// `folder`.
  virtual void Saved(const std::string &folder, const std::string &name) = 0;
  /// An Open window was pressed Open on `path`.
  virtual void Opened(const std::string &path) = 0;
  /// The window was escaped, or closed by its close button or Super+W.
  virtual void Escaped() = 0;
  /// In the turn after `Close`, when the window has gone and the chooser may
  /// be destroyed.
  virtual void Closed() = 0;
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
  /// Closes the window at the end of the turn, then answers `Closed` in the
  /// next.
  virtual void Close() = 0;
};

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

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_FILE_CHOOSER_H_
