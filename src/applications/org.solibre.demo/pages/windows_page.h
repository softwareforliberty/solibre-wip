// The demo's Windows & dialogs page (toolkit-showcase R29, R38, R44, Demo
// window): the inspector, the options window, the dialogs, the file chooser,
// the About window and the input and progress dialogs (basic-widgets R41).
#ifndef SOLIBRE_DEMO_PAGES_WINDOWS_PAGE_H_
#define SOLIBRE_DEMO_PAGES_WINDOWS_PAGE_H_

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/window.h>

#include <solibre/file-chooser/chooser.h>

#include "demo_result.h"
#include "pages/chooser_maker.h"
#include "pages/page_host.h"
#include "pages/section.h"

namespace solibre::demo {

/// The windows and dialogs the page's buttons open, and what each answers. A
/// window or dialog that is open is raised, never opened a second time.
class WindowOpener final : public filechooser::ChooserAnswers {
 public:
  /// An opener for `host`'s pages, whose file windows are made with
  /// `choosers`, which must outlive the application's loop.
  WindowOpener(std::shared_ptr<PageHost> host, ChooserMaker &choosers)
      : host_(std::move(host)), choosers_(&choosers) {}

  /// Names the labels that show the answers: the dialog's, the open window's
  /// and the save window's.
  void SetCaptions(toolkit::Label &dialog, toolkit::Label &opened,
                   toolkit::Label &saved);

  /// Shows the inspector panel, or raises it when it is open.
  void ShowInspector();
  /// Shows the options window, or raises it when it is open.
  void ShowOptions();
  /// Shows the prompt dialog, or raises it when it is open.
  void ShowDialog();
  /// Shows the message dialog.
  void ShowMessage();
  /// Shows the file window that opens, or raises the one that is open.
  void ShowOpen();
  /// Shows the file window that saves, or raises the one that is open.
  void ShowSave();
  /// The count is now `count`: the inspector, when open, shows it.
  void CountChanged(int count);
  /// Closes the file window, as the demo's window is closing.
  void CloseChooser();

  void OpenAnswered(std::optional<std::string> path) override;
  void SaveAnswered(std::optional<filechooser::SaveTarget> target) override;

 private:
  // Shows the file window that saves or opens, unless one is open: then
  // raises it.
  void ShowChooser(bool saving);

  std::shared_ptr<PageHost> host_;
  ChooserMaker *choosers_;
  toolkit::DialogHandle dialog_;
  toolkit::Window *inspector_ = nullptr;
  toolkit::Label *inspector_count_ = nullptr;
  toolkit::Window *options_ = nullptr;
  toolkit::Label *dialog_caption_ = nullptr;
  toolkit::Label *opened_ = nullptr;
  toolkit::Label *saved_ = nullptr;
  std::unique_ptr<filechooser::FileChooser> chooser_;
};

/// The Windows & dialogs page: Inspector, Options window, Prompt dialog,
/// Message dialog, File chooser, About window, Input dialog and Progress
/// dialog, each a section. The window's closing closes the file window.
[[nodiscard]] Result<BuiltPage> BuildWindowsPage(
    const PageSpec &spec, const std::shared_ptr<PageHost> &host,
    ChooserMaker &choosers);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_WINDOWS_PAGE_H_
