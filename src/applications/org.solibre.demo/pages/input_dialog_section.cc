// The Input dialog section: a dialog that asks for one line of text.
#include "pages/input_dialog_section.h"

// jscpd:ignore-start (each file names the headers it uses)
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/column.h>
#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/input_dialog.h>
#include <solibre/toolkit/label.h>

#include "core/demo_state.h"
#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"
// jscpd:ignore-end

namespace solibre::demo {
namespace {

using toolkit::Column;
using toolkit::FirstError;
using toolkit::InputDialog;
using toolkit::Label;

// What one button asks for and how its caption says the answer.
struct Question {
  // The button's title, the caption's name of the answer, and the dialog's
  // title and text.
  const char *button;
  const char *answer;
  const char *title;
  const char *text;
  // Whether it takes only ASCII digits, at least one.
  bool digits;
};

// Whether `text` is ASCII digits, at least one.
bool IsDigits(const std::string &text) {
  return !text.empty() && DemoState::Digits(text) == text;
}

// Asks a question and says the answer in its caption. Its button shares it.
class Asker {
 public:
  Asker(std::shared_ptr<PageHost> host, const Question &question)
      : host_(std::move(host)), question_(question) {}

  void SetCaption(Label &caption) { caption_ = &caption; }

  // Shows the dialog, or raises it when it is open.
  void Ask() {
    if (dialog_.Raise()) {
      return;
    }
    toolkit::InputDialogOptions options;
    if (question_.digits) {
      options.check = IsDigits;
    }
    const auto shown =
        InputDialog::Show(host_->App(), std::ref(host_->Win()), question_.title,
                          question_.text, std::move(options));
    if (!shown) {
      return;
    }
    dialog_ = shown->get().Handle();
    const std::shared_ptr<PageHost> host = host_;
    Label *const caption = caption_;
    const char *const name = question_.answer;
    shown->get().OnAnswer(
        [host, caption, name](const std::optional<std::string> &answer) {
          if (host->IsOpen() && caption != nullptr) {
            toolkit::Ignore(caption->SetText(DemoState::Answered(
                name, answer ? std::optional<std::string_view>(*answer)
                             : std::nullopt)));
          }
        });
  }

 private:
  std::shared_ptr<PageHost> host_;
  Question question_;
  toolkit::DialogHandle dialog_;
  Label *caption_ = nullptr;
};

// Adds the button that asks `question`, and the caption of its answer.
Result<void> AddQuestion(const std::shared_ptr<PageHost> &host, Column &section,
                         const Question &question) {
  const auto asker = std::make_shared<Asker>(host, question);
  const auto show =
      AddButton(section, question.button, [asker] { asker->Ask(); });
  const auto caption =
      AddCaption(section, DemoState::Answered(question.answer, std::nullopt));
  if (const auto failed = FirstError(show, caption)) {
    return std::unexpected(*failed);
  }
  asker->SetCaption(caption->get());
  return {};
}

}  // namespace

Result<void> AddInputDialogs(const std::shared_ptr<PageHost> &host,
                             Column &section) {
  if (const auto name = AddQuestion(host, section,
                                    {.button = "Show Input Dialog",
                                     .answer = "Name",
                                     .title = "Name",
                                     .text = "What is your name?",
                                     .digits = false});
      !name) {
    return name;
  }
  return AddQuestion(host, section,
                     {.button = "Show Checked Input Dialog",
                      .answer = "Number",
                      .title = "Number",
                      .text = "Type a number.",
                      .digits = true});
}

}  // namespace solibre::demo
