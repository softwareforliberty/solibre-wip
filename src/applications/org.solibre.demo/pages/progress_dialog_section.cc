// The Progress dialog section: work that a dialog shows the progress of.
#include "pages/progress_dialog_section.h"

// jscpd:ignore-start (each file names the headers it uses)
#include <chrono>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/column.h>
#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/progress_dialog.h>

#include "core/demo_work.h"
#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"
// jscpd:ignore-end

// The lengths and places are the section's own, as the spec gives them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::Column;
using toolkit::FirstError;
using toolkit::Label;
using toolkit::ProgressDialog;

// One button's pretend work, and the dialog that shows it.
struct JobSpec {
  // The button's title, what the caption calls the work, and the dialog's
  // title and text.
  const char *button;
  const char *name;
  const char *title;
  const char *text;
  std::chrono::milliseconds length;
  // The places of the percentage, and whether the user may close the dialog
  // and cancel the work.
  int places;
  bool closeable;
};

// A pretend work, which its button starts and shows, and which says how far it
// has come in its caption. Its button and its timer share it.
class Job : public std::enable_shared_from_this<Job> {
 public:
  Job(std::shared_ptr<PageHost> host, const JobSpec &spec)
      : host_(std::move(host)), spec_(spec), work_(spec.name, spec.length) {}

  [[nodiscard]] const DemoWork &Work() const { return work_; }
  void SetCaption(Label &caption) { caption_ = &caption; }

  // Raises the dialog when it is open; else starts the work, unless it runs,
  // and shows it.
  void Show() {
    if (dialog_.Raise()) {
      return;
    }
    if (!work_.Running()) {
      work_.Start();
      Say();
      Wait();
    }
    Open();
  }

 private:
  void Open() {
    toolkit::ProgressDialogOptions options{.value = work_.Share(),
                                           .percentage_places = spec_.places,
                                           .closeable = spec_.closeable};
    if (spec_.closeable) {
      options.cancel_title = "Cancel";
    }
    const auto shown = ProgressDialog::Show(
        host_->App(), std::ref(host_->Win()), spec_.title, spec_.text, options);
    if (shown) {
      dialog_ = shown->get().Handle();
      shown_ = &shown->get();
      const auto job = shared_from_this();
      shown_->OnCanceled([job] { job->Cancel(); });
    }
  }

  void Cancel() {
    work_.Cancel();
    Say();
    if (dialog_.IsOpen()) {
      toolkit::Ignore(shown_->SetText("Canceled"));
    }
  }

  // Does a step of the work in a step's time, unless it is started again or the
  // demo's window closes first.
  void Wait() {
    const auto job = shared_from_this();
    const int start = work_.Starts();
    host_->App().After(DemoWork::kStep, [job, start] { job->Step(start); });
  }

  void Step(int start) {
    if (!host_->IsOpen() || start != work_.Starts() || !work_.Running()) {
      return;
    }
    work_.Tick();
    Say();
    if (work_.Running()) {
      if (dialog_.IsOpen()) {
        toolkit::Ignore(shown_->SetValue(work_.Share()));
      }
      Wait();
      return;
    }
    dialog_.Close();
  }

  void Say() {
    if (host_->IsOpen() && caption_ != nullptr) {
      toolkit::Ignore(caption_->SetText(work_.Caption()));
    }
  }

  std::shared_ptr<PageHost> host_;
  JobSpec spec_;
  DemoWork work_;
  toolkit::DialogHandle dialog_;
  // The dialog, used only while `dialog_` is open.
  ProgressDialog *shown_ = nullptr;
  Label *caption_ = nullptr;
};

// Adds the button of the pretend work `spec`, and the caption of how far it
// has come.
Result<void> AddJob(const std::shared_ptr<PageHost> &host, Column &section,
                    const JobSpec &spec) {
  const auto job = std::make_shared<Job>(host, spec);
  const auto show = AddButton(section, spec.button, [job] { job->Show(); });
  const auto caption = AddCaption(section, job->Work().Caption());
  if (const auto failed = FirstError(show, caption)) {
    return std::unexpected(*failed);
  }
  job->SetCaption(caption->get());
  return {};
}

}  // namespace

Result<void> AddProgressDialogs(const std::shared_ptr<PageHost> &host,
                                Column &section) {
  using std::chrono::seconds;
  if (const auto copying = AddJob(host, section,
                                  {.button = "Show Closeable Progress Dialog",
                                   .name = "Copying",
                                   .title = "Copying",
                                   .text = "Copying the sample files.",
                                   .length = seconds(10),
                                   .places = 0,
                                   .closeable = true});
      !copying) {
    return copying;
  }
  return AddJob(host, section,
                {.button = "Show Locked Progress Dialog",
                 .name = "Updating",
                 .title = "Updating",
                 .text = "Updating the sample data.",
                 .length = seconds(5),
                 .places = 1,
                 .closeable = false});
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
