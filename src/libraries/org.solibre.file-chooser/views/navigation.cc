#include <solibre/file-chooser/navigation.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>

#include <solibre/file-chooser/browser.h>
#include <solibre/file-chooser/go_to.h>
#include <solibre/file-chooser/path_bar.h>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/text_field.h>

#include <solibre/file-operations/ports.h>

namespace solibre::filechooser {

using toolkit::Ignore;

Navigation::Navigation(toolkit::Application &application, Browser &browser,
                       PathBar &path_bar, fileoperations::FolderSource &folders,
                       Hooks hooks)
    : application_(&application),
      browser_(&browser),
      path_bar_(&path_bar),
      folders_(&folders),
      hooks_(std::move(hooks)) {}

Navigation::~Navigation() { *alive_ = false; }

bool Navigation::Build(toolkit::Row &slot) {
  slot_ = &slot;
  return path_bar_->Build(slot);
}

void Navigation::Back() {
  browser_->Back();
  Shown();
}

void Navigation::Forward() {
  browser_->Forward();
  Shown();
}

void Navigation::Enclosing() {
  if (browser_->ShowEnclosing()) {
    Shown();
  }
}

void Navigation::Shown() const {
  if (hooks_.shown) {
    hooks_.shown();
  }
}

void Navigation::OpenGoTo() {
  if (slot_ == nullptr) {
    return;
  }
  ++serial_;
  field_ = nullptr;
  path_bar_->Detach();
  slot_->Clear();
  auto field = std::make_unique<toolkit::TextField>();
  field->SetJoinsUndo(false);
  Ignore(field->SetText(ShownText(browser_->Places(), browser_->Path())));
  Ignore(field->SetGrow(1));
  const std::uint64_t serial = serial_;
  field->OnSubmitted([this, serial] {
    Mark();
    Later(serial, [this, serial] { Submit(serial); });
  });
  field->OnFocusChanged([this, serial](bool focused) {
    Mark();
    if (!focused) {
      Later(serial, [this] { CloseGoTo(Closing::kFocusLost); });
    }
  });
  toolkit::TextField *const entry = field.get();
  if (!slot_->Add(std::move(field))) {
    static_cast<void>(path_bar_->Build(*slot_));
    return;
  }
  field_ = entry;
  entry->Focus();
}

void Navigation::CloseGoTo(Closing why) {
  if (field_ == nullptr || slot_ == nullptr) {
    return;
  }
  ++serial_;
  field_ = nullptr;
  path_bar_->Detach();
  slot_->Clear();
  static_cast<void>(path_bar_->Build(*slot_));
  if (hooks_.closed) {
    hooks_.closed(why);
  }
}

void Navigation::Mark() const {
  if (hooks_.mark) {
    hooks_.mark();
  }
}

// Enter, after the field's handler returned: the folder the text names is
// shown, or the refusal is told and the field stays.
void Navigation::Submit(std::uint64_t serial) {
  if (field_ == nullptr || serial != serial_) {
    return;
  }
  const std::string text = field_->Text();
  const auto folder =
      GoTo(text, *folders_, browser_->Places(), browser_->GetReach());
  if (!folder) {
    if (hooks_.refused) {
      hooks_.refused(folder.error());
    }
    return;
  }
  static_cast<void>(browser_->ShowFolder(*folder));
  CloseGoTo(Closing::kEnter);
  Shown();
}

// Runs `function` in a turn of its own, when the field of `serial` is still
// the one open and the navigation still lives.
void Navigation::Later(std::uint64_t serial, std::function<void()> function) {
  application_->Post(
      [this, alive = alive_, serial, function = std::move(function)] {
        if (*alive && serial == serial_) {
          function();
        }
      });
}

}  // namespace solibre::filechooser
