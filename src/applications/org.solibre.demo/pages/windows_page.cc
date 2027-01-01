#include "pages/windows_page.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/card_layout.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include <solibre/file-chooser/chooser.h>

#include "core/demo_state.h"
#include "core/pages.h"
#include "demo_result.h"
#include "pages/input_dialog_section.h"
#include "pages/page_host.h"
#include "pages/progress_dialog_section.h"
#include "pages/section.h"
// jscpd:ignore-end

// The sizes and texts are the Windows & dialogs page's own, as the spec gives
// them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::All;
using toolkit::Button;
using toolkit::ButtonRole;
using toolkit::Column;
using toolkit::FirstError;
using toolkit::Label;
using toolkit::Size;

constexpr Size kInspectorSize{.width = 240, .height = 200};
constexpr Size kOptionsSize{.width = 320, .height = 160};

// Makes the window `window` a card's column, which holds a label of `text`,
// and gives the label.
toolkit::Label *FillWindow(toolkit::Window &window, const std::string &text) {
  const auto column = toolkit::SetCardContent(window);
  if (!column) {
    return nullptr;
  }
  const auto label = AddTo(column->get(), std::make_unique<Label>(text));
  return label ? &label->get() : nullptr;
}

}  // namespace

void WindowOpener::SetCaptions(Label &dialog, Label &opened, Label &saved) {
  dialog_caption_ = &dialog;
  opened_ = &opened;
  saved_ = &saved;
}

void WindowOpener::ShowInspector() {
  if (inspector_ != nullptr) {
    toolkit::Ignore(inspector_->Raise());
    return;
  }
  const auto made = host_->App().CreatePanelWindow(std::ref(host_->Win()),
                                                   "Inspector", kInspectorSize);
  if (!made) {
    return;
  }
  toolkit::Window &panel = made->get();
  inspector_count_ = FillWindow(
      panel,
      DemoState::Caption("Count", std::to_string(host_->State().Count())));
  inspector_ = &panel;
  panel.OnClose([this] {
    inspector_ = nullptr;
    inspector_count_ = nullptr;
    return true;
  });
}

void WindowOpener::ShowOptions() {
  if (options_ != nullptr) {
    toolkit::Ignore(options_->Raise());
    return;
  }
  toolkit::WindowOptions options;
  options.resizable = false;
  options.minimum = kOptionsSize;
  const auto made = host_->App().CreateWindow("Options", kOptionsSize, options);
  if (!made) {
    return;
  }
  FillWindow(made->get(), "Close button only, fixed size");
  options_ = &made->get();
  options_->OnClose([this] {
    options_ = nullptr;
    return true;
  });
}

void WindowOpener::ShowDialog() {
  if (dialog_.Raise()) {
    return;
  }
  auto shown = toolkit::PromptDialog<bool>::Show(
      host_->App(), std::ref(host_->Win()), "Delete Sample",
      "Delete the sample item?",
      {{.title = "Cancel", .role = ButtonRole::kCancel, .value = std::nullopt},
       {.title = "Delete", .role = ButtonRole::kDestructive, .value = true}});
  if (!shown) {
    return;
  }
  dialog_ = shown->get().Handle();
  const std::shared_ptr<PageHost> host = host_;
  Label *const caption = dialog_caption_;
  shown->get().OnAnswer([host, caption](const std::optional<bool> &answer) {
    if (host->IsOpen() && caption != nullptr) {
      toolkit::Ignore(caption->SetText(DemoState::Answered(
          "Answer",
          answer ? std::optional<std::string_view>("Delete") : std::nullopt)));
    }
  });
}

void WindowOpener::ShowMessage() {
  toolkit::Ignore(toolkit::MessageDialog::Show(host_->App(),
                                               std::ref(host_->Win()), "Saved",
                                               "The sample item was saved."));
}

void WindowOpener::ShowChooser(bool saving) {
  if (chooser_ != nullptr) {
    chooser_->Raise();
    return;
  }
  chooser_ = choosers_->Make(*this);
  const bool shown = saving ? chooser_->ShowSave("Untitled.txt", "", "")
                            : chooser_->ShowOpen("", "");
  if (!shown) {
    chooser_.reset();
  }
}

void WindowOpener::ShowOpen() { ShowChooser(false); }

void WindowOpener::ShowSave() { ShowChooser(true); }

void WindowOpener::CountChanged(int count) {
  if (inspector_count_ != nullptr) {
    toolkit::Ignore(inspector_count_->SetText(
        DemoState::Caption("Count", std::to_string(count))));
  }
}

void WindowOpener::CloseChooser() {
  if (chooser_ != nullptr) {
    chooser_->Close();
    chooser_.reset();
  }
}

void WindowOpener::OpenAnswered(std::optional<std::string> path) {
  chooser_.reset();
  if (host_->IsOpen() && opened_ != nullptr) {
    toolkit::Ignore(opened_->SetText(DemoState::Answered(
        "Opened",
        path ? std::optional<std::string_view>(*path) : std::nullopt)));
  }
}

void WindowOpener::SaveAnswered(std::optional<filechooser::SaveTarget> target) {
  chooser_.reset();
  if (host_->IsOpen() && saved_ != nullptr) {
    const std::string path =
        target ? DemoState::SavePath(target->folder, target->name) : "";
    toolkit::Ignore(saved_->SetText(DemoState::Answered(
        "Save to",
        target ? std::optional<std::string_view>(path) : std::nullopt)));
  }
}

namespace {

// The button section: one button, whose click is `act`, and the captions that
// follow it.
Result<void> AddOpenButton(Column &section, const std::string &title,
                           std::function<void()> act) {
  const auto button = AddButton(section, title, std::move(act));
  if (!button) {
    return std::unexpected(button.error());
  }
  return {};
}

// The Prompt dialog section: a button and the answer it gave.
Result<Label *> AddPrompt(const std::shared_ptr<WindowOpener> &opener,
                          Column &section) {
  const auto shown =
      AddButton(section, "Show Dialog", [opener] { opener->ShowDialog(); });
  const auto caption =
      AddCaption(section, DemoState::Answered("Answer", std::nullopt));
  if (const auto failed = FirstError(shown, caption)) {
    return std::unexpected(*failed);
  }
  return &caption->get();
}

// The File chooser section: Open and Save buttons, and what each answered.
Result<std::pair<Label *, Label *>> AddChooser(
    const std::shared_ptr<WindowOpener> &opener, Column &section) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  const auto open =
      AddTo(line->get(), std::make_unique<Button>("Open\xE2\x80\xA6"));
  const auto save =
      AddTo(line->get(), std::make_unique<Button>("Save\xE2\x80\xA6"));
  const auto opened =
      AddCaption(section, DemoState::Answered("Opened", std::nullopt));
  const auto saved =
      AddCaption(section, DemoState::Answered("Save to", std::nullopt));
  if (const auto failed = FirstError(open, save, opened, saved)) {
    return std::unexpected(*failed);
  }
  open->get().OnClicked([opener] { opener->ShowOpen(); });
  save->get().OnClicked([opener] { opener->ShowSave(); });
  if (const auto set =
          All({open->get().SetShrink(0), save->get().SetShrink(0)});
      !set) {
    return std::unexpected(set.error());
  }
  return std::pair<Label *, Label *>(&opened->get(), &saved->get());
}

// The sections that are one button which opens a window.
Result<void> AddInspectorSection(PageBuilder &page,
                                 const std::shared_ptr<WindowOpener> &opener) {
  return InSection(page, [&opener](Column &section) {
    return AddOpenButton(section, "Show Inspector",
                         [opener] { opener->ShowInspector(); });
  });
}

Result<void> AddOptionsSection(PageBuilder &page,
                               const std::shared_ptr<WindowOpener> &opener) {
  return InSection(page, [&opener](Column &section) {
    return AddOpenButton(section, "Show Options Window",
                         [opener] { opener->ShowOptions(); });
  });
}

Result<void> AddMessageSection(PageBuilder &page,
                               const std::shared_ptr<WindowOpener> &opener) {
  return InSection(page, [&opener](Column &section) {
    return AddOpenButton(section, "Show Message",
                         [opener] { opener->ShowMessage(); });
  });
}

Result<void> AddAboutSection(PageBuilder &page,
                             const std::shared_ptr<PageHost> &host) {
  return InSection(page, [&host](Column &section) {
    toolkit::Application *const application = &host->App();
    return AddOpenButton(section, "Show About", [application] {
      toolkit::Ignore(application->ShowAbout());
    });
  });
}

}  // namespace

Result<BuiltPage> BuildWindowsPage(const PageSpec &spec,
                                   const std::shared_ptr<PageHost> &host,
                                   ChooserMaker &choosers) {
  auto page = PageBuilder::Make(spec);
  if (!page) {
    return std::unexpected(page.error());
  }
  const auto opener = std::make_shared<WindowOpener>(host, choosers);
  Label *answer = nullptr;
  std::pair<Label *, Label *> files{nullptr, nullptr};
  if (const auto built = All(
          {AddInspectorSection(*page, opener), AddOptionsSection(*page, opener),
           InSection(*page,
                     [&](Column &section) -> Result<void> {
                       const auto caption = AddPrompt(opener, section);
                       if (!caption) {
                         return std::unexpected(caption.error());
                       }
                       answer = *caption;
                       return {};
                     }),
           AddMessageSection(*page, opener),
           InSection(*page,
                     [&](Column &section) -> Result<void> {
                       const auto captions = AddChooser(opener, section);
                       if (!captions) {
                         return std::unexpected(captions.error());
                       }
                       files = *captions;
                       return {};
                     }),
           AddAboutSection(*page, host),
           InSection(*page,
                     [&host](Column &section) {
                       return AddInputDialogs(host, section);
                     }),
           InSection(*page,
                     [&host](Column &section) {
                       return AddProgressDialogs(host, section);
                     })});
      !built) {
    return std::unexpected(built.error());
  }
  opener->SetCaptions(*answer, *files.first, *files.second);
  host->OnCountChanged([weak = std::weak_ptr<WindowOpener>(opener)](int count) {
    if (const auto kept = weak.lock()) {
      kept->CountChanged(count);
    }
  });
  host->OnClosing([weak = std::weak_ptr<WindowOpener>(opener)] {
    if (const auto kept = weak.lock()) {
      kept->CloseChooser();
    }
  });
  return page->Finish();
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
