#include <solibre/file-chooser/folder_chooser.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/file_chooser.h>

// jscpd:ignore-start (the headers of the entry header it implements)
#include <solibre/file-chooser/chooser.h>
#include <solibre/file-chooser/pins_port.h>
#include <solibre/file-operations/ports.h>
// jscpd:ignore-end

#include "chooser_window.h"

namespace solibre::filechooser {

namespace {

// Tells the toolkit port's answers what the window answered, for the document
// layer until it moves out of the toolkit.
class PortAnswers final : public ChooserAnswers {
 public:
  explicit PortAnswers(toolkit::ChooserAnswers &answers) : answers_(&answers) {}

  // The chooser that owns this may be destroyed in the answer, so the call
  // is the last thing either does.
  void OpenAnswered(std::optional<std::string> path) override {
    answers_->OpenAnswered(std::move(path));
  }
  void SaveAnswered(std::optional<SaveTarget> target) override {
    if (!target) {
      answers_->SaveAnswered(std::nullopt);
      return;
    }
    answers_->SaveAnswered(toolkit::SaveTarget{std::move(target->folder),
                                               std::move(target->name)});
  }

 private:
  toolkit::ChooserAnswers *answers_;
};

// A window as the toolkit's port gives it: the window, and the answers that
// adapt to the port's.
class PortChooser final : public toolkit::FileChooser {
 public:
  PortChooser(FolderChooser &choosers, toolkit::ChooserAnswers &answers)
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
  PortAnswers answers_;
  std::unique_ptr<filechooser::FileChooser> chooser_;
};

}  // namespace

FolderChooser::FolderChooser(
    toolkit::Application &application, fileoperations::FolderSource &source,
    std::string home, std::optional<std::reference_wrapper<PinStore>> pins)
    : application_(&application),
      source_(&source),
      home_(std::move(home)),
      pins_(pins),
      open_(std::make_shared<OpenWindows>()) {
  if (!pins_) {
    return;
  }
  // The store outlives this and has no way to drop a listener, so the
  // listener holds the windows only while they are there.
  pins_->get().OnChanged([held = std::weak_ptr<OpenWindows>(open_)] {
    if (const auto open = held.lock()) {
      open->PinsChanged();
    }
  });
}

std::unique_ptr<FileChooser> FolderChooser::Make(ChooserAnswers &answers) {
  return MakeChooserWindow(*application_, *source_, home_, answers,
                           pins_ ? &pins_->get() : nullptr, open_);
}

std::unique_ptr<toolkit::FileChooser> FolderChooser::Make(
    toolkit::ChooserAnswers &answers) {
  return std::make_unique<PortChooser>(*this, answers);
}

}  // namespace solibre::filechooser
