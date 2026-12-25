#include "chooser_bridge.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/app-framework/file_chooser.h>
#include <solibre/app-framework/save_and_open.h>
#include <solibre/toolkit/application.h>

#include <solibre/file-chooser/chooser.h>
#include <solibre/file-chooser/folder_chooser.h>
#include <solibre/file-operations/ports.h>
#include <solibre/file-operations/system.h>

namespace solibre::appframework {

namespace {

// Tells the port's answers what the library's window answered, field by
// field.
class Answers final : public filechooser::ChooserAnswers {
 public:
  explicit Answers(appframework::ChooserAnswers &answers)
      : answers_(&answers) {}

  // The chooser that owns this may be destroyed in the answer, so the call
  // is the last thing either does.
  void OpenAnswered(std::optional<std::string> path) override {
    answers_->OpenAnswered(std::move(path));
  }
  void SaveAnswered(std::optional<filechooser::SaveTarget> target) override {
    if (!target) {
      answers_->SaveAnswered(std::nullopt);
      return;
    }
    answers_->SaveAnswered(appframework::SaveTarget{std::move(target->folder),
                                                    std::move(target->name)});
  }

 private:
  appframework::ChooserAnswers *answers_;
};

// One window as the port gives it: the library's window, and the answers that
// adapt to the port's.
class BridgedChooser final : public FileChooser {
 public:
  BridgedChooser(filechooser::FolderChooser &choosers, ChooserAnswers &answers)
      : answers_(answers), chooser_(choosers.Make(answers_)) {}

  [[nodiscard]] bool ShowSave(const std::string &name,
                              const std::string &folder,
                              const std::string &path) override {
    return chooser_->ShowSave(name, folder, path);
  }
  [[nodiscard]] bool ShowOpen(const std::string &folder,
                              const std::string &path) override {
    return chooser_->ShowOpen(folder, path);
  }
  void Raise() override { chooser_->Raise(); }
  void Close() override { chooser_->Close(); }

 private:
  Answers answers_;
  std::unique_ptr<filechooser::FileChooser> chooser_;
};

}  // namespace

namespace detail {

ChooserBridge::ChooserBridge(
    toolkit::Application &application,
    std::unique_ptr<fileoperations::FolderSource> owned,
    fileoperations::FolderSource &source, std::string home, Pins pins)
    : owned_(std::move(owned)),
      choosers_(application, source, std::move(home), pins) {}

std::unique_ptr<FileChooser> ChooserBridge::Make(ChooserAnswers &answers) {
  return std::make_unique<BridgedChooser>(choosers_, answers);
}

}  // namespace detail

std::unique_ptr<FileChoosers> MakeFileChoosers(
    toolkit::Application &application, Pins pins) {
  auto folders = std::make_unique<fileoperations::SysFolders>();
  fileoperations::FolderSource &source = *folders;
  return std::make_unique<detail::ChooserBridge>(
      application, std::move(folders), source, fileoperations::HomeFolder(),
      pins);
}

std::unique_ptr<FileChoosers> MakeFileChoosers(
    toolkit::Application &application, fileoperations::FolderSource &source,
    std::string home, Pins pins) {
  return std::make_unique<detail::ChooserBridge>(application, nullptr, source,
                                                 std::move(home), pins);
}

}  // namespace solibre::appframework
