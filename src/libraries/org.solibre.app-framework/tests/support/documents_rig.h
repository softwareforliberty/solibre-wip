// What the document layer's tests share: fakes of the app's ports and of its
// document, and an application over a fake worker, wired to a controller.
#ifndef TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_DOCUMENTS_RIG_H_
#define TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_DOCUMENTS_RIG_H_

#include <algorithm>
#include <cerrno>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <expected>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "../../../../../tests/support/cxx/expect.h"
#include "fake_recent_store.h"
#include "harness.h"
#include "piped_watcher.h"
#include "protocol/app.h"
#include "solibre/app-framework/document.h"
#include "solibre/app-framework/document_files.h"
#include "solibre/app-framework/file_chooser.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"
#include "solibre/undo/undo_stack.h"

namespace solibre::appframework::testing {

// What the toolkit's own test helpers and types give the rig.
using toolkit::Application;
using toolkit::Environment;
using toolkit::Error;
using toolkit::Size;
using toolkit::Window;
using toolkit::testing::Batch;
using toolkit::testing::FirstEnvironment;
using toolkit::testing::Harness;
using toolkit::testing::Messages;
using toolkit::testing::SentOf;

// The fakes and the rig are plain bundles of what a test sets and reads, and
// the numbers are a window's sizes.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

namespace app = solibre::display::protocol::app;

/// What the fake files were asked.
struct SavedFile {
  std::string path;
  std::string text;
  bool replace = false;
};

/// Files that hold what a test gives them.
class FakeFiles final : public DocumentFiles {
 public:
  std::map<std::string, std::string> contents;
  std::map<std::string, ReadFailure> failures;
  std::set<std::string> existing;
  std::vector<SavedFile> saved;
  std::optional<int> save_error;
  std::uint64_t next_inode = 100;
  /// The identity a read of a path gives, where the test sets one: a real
  /// file's, for a real watcher.
  std::map<std::string, FileId> identities;

  [[nodiscard]] std::expected<FileBytes, ReadFailure> Read(
      const std::string &path) override {
    if (const auto failure = failures.find(path); failure != failures.end()) {
      return std::unexpected(failure->second);
    }
    const auto found = contents.find(path);
    if (found == contents.end()) {
      return std::unexpected(
          ReadFailure{.kind = ReadFailure::Kind::kError, .error = ENOENT});
    }
    FileBytes bytes;
    // The block is a `malloc`'d one, as `FileBytes` frees it.
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
    char *block = static_cast<char *>(std::malloc(found->second.size() + 1));
    bytes.data.reset(block);
    std::memcpy(bytes.data.get(), found->second.data(), found->second.size());
    bytes.size = found->second.size();
    // The same path is the same file; two paths of one content are two files.
    bytes.file =
        identities.contains(path)
            ? identities.at(path)
            : FileId{.device = 1, .inode = std::hash<std::string>()(path)};
    return bytes;
  }

  [[nodiscard]] std::expected<FileId, int> Save(const std::string &path,
                                                const Chunks &chunks,
                                                bool replace) override {
    if (save_error) {
      return std::unexpected(*save_error);
    }
    SavedFile file{.path = path, .text = {}, .replace = replace};
    chunks([&file](std::string_view chunk) { file.text += chunk; });
    saved.emplace_back(file);
    contents[path] = file.text;
    return FileId{.device = 1, .inode = std::hash<std::string>()(path)};
  }

  [[nodiscard]] bool Exists(const std::string &folder,
                            const std::string &name) override {
    return existing.contains(folder + "/" + name);
  }
};

/// The heap, but for what a test makes it refuse: every block, or the blocks
/// above a size.
class LimitedMemory final : public memory::MemoryPort {
 public:
  [[nodiscard]] std::optional<void *> Allocate(std::size_t bytes) override {
    if (refusing || bytes > largest) {
      return std::nullopt;
    }
    return memory::HeapMemory().Allocate(bytes);
  }
  void Free(void *memory, std::size_t bytes) override {
    memory::HeapMemory().Free(memory, bytes);
  }

  bool refusing = false;
  std::size_t largest = std::numeric_limits<std::size_t>::max();
};

/// What the fake documents share: how they behave, and what happened to them.
struct DocumentLog {
  /// Where each document's undo stack gets its memory.
  LimitedMemory memory;
  /// A limit on the steps each document's stack keeps, which its constructor
  /// sets as an app's may.
  std::optional<std::size_t> limit;
  /// Why every `Read` of a document fails, when a test sets it.
  std::optional<Refusal> read_error;
  std::vector<class FakeDocument *> alive;
  int created = 0;
  int destroyed = 0;
  /// What `Settle` does: answers at once (inside the call, which the layer
  /// must not take as done in it), answers later, answers false, or never.
  enum class Settling : std::uint8_t { kAtOnce, kLater, kFalse, kNever };
  Settling settling = Settling::kLater;
  /// Whether `Show` fails with the display's refusal, or with no memory.
  std::optional<Error> show_error;
  std::vector<std::string> shown_titles;
  std::vector<std::string> events;
  /// Whether a `Settle` is in its own call.
  bool in_settle = false;
  /// What runs as a document is destroyed: where a test sees what the display
  /// was sent by then.
  std::function<void()> on_destroyed;
};

/// A step of a fake document: logs its direction and registers the opposite.
struct Step {
  DocumentLog *log;
  undo::UndoStack *stack;
  bool undo;
  undo::UndoResult operator()() const {
    log->events.emplace_back(undo ? "undo" : "redo");
    [[maybe_unused]] const auto again = stack->Register(
        "Change", Step{.log = log, .stack = stack, .undo = !undo});
    return undo::UndoResult::kChanged;
  }
};

/// A document of text, which refuses a text that starts `bad`, `big` or `mem`.
class FakeDocument final : public Document {
 public:
  FakeDocument(Application &application, DocumentLog &log)
      : Document(application, log.memory),
        application_(&application),
        log_(&log) {
    log_->alive.emplace_back(this);
    ++log_->created;
    if (log_->limit) {
      [[maybe_unused]] const auto set = UndoStack().SetLimit(*log_->limit);
    }
  }
  FakeDocument(const FakeDocument &) = delete;
  FakeDocument &operator=(const FakeDocument &) = delete;
  FakeDocument(FakeDocument &&) = delete;
  FakeDocument &operator=(FakeDocument &&) = delete;
  ~FakeDocument() override {
    std::erase(log_->alive, this);
    ++log_->destroyed;
    if (log_->on_destroyed) {
      log_->on_destroyed();
    }
  }

  [[nodiscard]] std::expected<void, Refusal> Read(FileBytes bytes) override {
    const std::string text(bytes.data.get(), bytes.size);
    if (log_->read_error) {
      return std::unexpected(*log_->read_error);
    }
    if (text.starts_with("bad")) {
      return std::unexpected(Refusal::kUnreadable);
    }
    if (text.starts_with("big")) {
      return std::unexpected(Refusal::kTooBig);
    }
    if (text.starts_with("mem")) {
      return std::unexpected(Refusal::kNoMemory);
    }
    text_ = text;
    log_->events.push_back("read " + text);
    return {};
  }

  [[nodiscard]] std::expected<std::reference_wrapper<Window>, Error> Show(
      const std::string &title) override {
    log_->shown_titles.emplace_back(title);
    if (log_->show_error) {
      return std::unexpected(*log_->show_error);
    }
    auto made = application_->CreateWindow(
        title, Size{.width = 800, .height = 560},
        {.minimum = Size{.width = 400, .height = 240}});
    if (made) {
      window_ = &made->get();
    }
    return made;
  }

  [[nodiscard]] Chunks Write() override {
    log_->events.emplace_back(log_->in_settle ? "write in settle" : "write");
    return [text = text_](const ChunkSink &sink) { sink(text); };
  }

  void Saved() override { log_->events.emplace_back("saved"); }

  void Settle(std::function<void(bool)> done) override {
    log_->events.emplace_back("settle");
    switch (log_->settling) {
      case DocumentLog::Settling::kAtOnce:
        log_->in_settle = true;
        done(true);
        log_->in_settle = false;
        break;
      case DocumentLog::Settling::kLater:
        application_->Post([done] { done(true); });
        break;
      case DocumentLog::Settling::kFalse:
        application_->Post([done] { done(false); });
        break;
      case DocumentLog::Settling::kNever:
        break;
    }
  }

  // What the tests make a document do, made public for them. A change
  // registers a step that logs `undo` and registers one that logs `redo`; an
  // edit is such a change, and its end a save's clean mark.
  void Edit(bool edited) {
    if (edited) {
      Change();
    } else {
      [[maybe_unused]] const auto marked = UndoStack().SetClean();
    }
  }
  void Change() {
    [[maybe_unused]] const auto kept = UndoStack().Register(
        "Change", Step{.log = log_, .stack = &UndoStack(), .undo = true});
  }
  void Refuse() { Refused(); }
  void Accept() { Accepted(); }
  [[nodiscard]] Window *TheWindow() const { return window_; }
  void SetText(std::string text) { text_ = std::move(text); }

 private:
  Application *application_;
  DocumentLog *log_;
  Window *window_ = nullptr;
  std::string text_;
};

/// What a fake chooser was asked, kept after the chooser is gone.
struct ChooserRecord {
  std::string kind;
  std::string name;
  std::string folder;
  std::string path;
  int raises = 0;
  int closes = 0;
};

/// One fake Save or Open window.
class FakeChooser final : public FileChooser {
 public:
  FakeChooser(Application &application, ChooserAnswers &answers,
              ChooserRecord &record)
      : application_(&application), answers_(&answers), record_(&record) {}

  [[nodiscard]] bool ShowSave(const std::string &name_in,
                              const std::string &folder_in,
                              const std::string &path_in) override {
    record_->kind = "save";
    record_->name = name_in;
    record_->folder = folder_in;
    record_->path = path_in;
    if (accept && shown) {
      shown(*this);
    }
    return accept;
  }
  [[nodiscard]] bool ShowOpen(const std::string &folder_in,
                              const std::string &path_in) override {
    record_->kind = "open";
    record_->folder = folder_in;
    record_->path = path_in;
    if (accept && shown) {
      shown(*this);
    }
    return accept;
  }
  void Raise() override { ++record_->raises; }
  void Close() override {
    ++record_->closes;
    // The close is answered none in the next turn.
    application_->Post([this] { AnswerNone(); });
  }

  // What the user does, in the window.
  void UserSaves(const std::string &in_folder, const std::string &typed) {
    answers_->SaveAnswered(SaveTarget{.folder = in_folder, .name = typed});
  }
  void UserOpens(const std::string &chosen) { answers_->OpenAnswered(chosen); }
  void UserEscapes() { AnswerNone(); }
  // Runs `action` in a later part of the turn, as a user's answer comes.
  void Later(std::function<void()> action) {
    application_->Post(std::move(action));
  }

  bool accept = true;
  // What runs when the window is shown, to script what the user does.
  std::function<void(FakeChooser &)> shown;

 private:
  // Nothing chosen, as the kind of window answers it.
  void AnswerNone() {
    if (record_->kind == "save") {
      answers_->SaveAnswered(std::nullopt);
    } else {
      answers_->OpenAnswered(std::nullopt);
    }
  }

  Application *application_;
  ChooserAnswers *answers_;
  ChooserRecord *record_;
};

/// Makes the fake choosers, and keeps each.
class FakeChoosers final : public FileChoosers {
 public:
  explicit FakeChoosers(Application &application)
      : application_(&application) {}

  [[nodiscard]] std::unique_ptr<FileChooser> Make(
      ChooserAnswers &answers) override {
    auto chooser = std::make_unique<FakeChooser>(*application_, answers,
                                                 records.emplace_back());
    chooser->accept = accept;
    chooser->shown = shown;
    return chooser;
  }

  std::deque<ChooserRecord> records;
  bool accept = true;
  std::function<void(FakeChooser &)> shown;

 private:
  Application *application_;
};

/// An application over a fake worker with a controller of fake documents.
class DocumentRig {
 public:
  /// The factory of an app's documents, given the rig's `harness`.
  using Factory = std::function<std::unique_ptr<Document>(Harness &)>;

  /// A controller over the rig's fake watcher and recent store, or, with
  /// `own_watcher`, one that makes its own as an app's does. Its documents
  /// are the fake ones, or `factory`'s: an app's own, which the factory
  /// makes with the rig's `harness`, when `Start` asks for the first.
  explicit DocumentRig(DocumentOptions options = DocumentOptions(),
                       bool own_watcher = false, Factory factory = nullptr)
      : choosers(harness.App()),
        controller(Build(std::move(options), own_watcher, std::move(factory))) {
  }

  /// Destroys the controller while the application goes on. `controller` must
  /// not be used after it.
  void DestroyController() { held_.reset(); }

  /// The id of the item `title` in the menu `menu`, as the worker was last
  /// sent it; 0 when there is none.
  [[nodiscard]] std::uint32_t ItemId(const std::string &menu,
                                     const std::string &title) {
    std::uint32_t found = 0;
    for (const auto &set : SentOf<app::SetMenu>(harness.Platform())) {
      if (set.title != menu) {
        continue;
      }
      found = 0;
      for (const auto &item : set.items) {
        if (item.title == title) {
          found = item.item;
        }
      }
    }
    return found;
  }

  /// Whether the item is enabled, as the worker was last sent it.
  [[nodiscard]] bool Enabled(const std::string &menu,
                             const std::string &title) {
    bool enabled = false;
    for (const auto &set : SentOf<app::SetMenu>(harness.Platform())) {
      if (set.title != menu) {
        continue;
      }
      for (const auto &item : set.items) {
        if (item.title == title) {
          enabled = item.enabled;
        }
      }
    }
    return enabled;
  }

  /// The items of the submenu item `title` of the menu `menu`, as the worker
  /// was last sent its list; none when there is no such list.
  [[nodiscard]] std::vector<app::MenuItem> SubmenuItems(
      const std::string &menu, const std::string &title) {
    const std::uint32_t list = ItemId(menu, title);
    std::vector<app::MenuItem> items;
    for (const auto &batch : SentOf<app::MenuItems>(harness.Platform())) {
      if (batch.list == list) {
        items = batch.items;
      }
    }
    return items;
  }

  /// The titles of the windows created, in order.
  [[nodiscard]] std::vector<std::string> WindowTitles() {
    std::vector<std::string> titles;
    for (const auto &created : SentOf<app::CreateWindow>(harness.Platform())) {
      titles.emplace_back(created.title);
    }
    return titles;
  }

  /// The title `window` was last given, from its creation or `SetTitle`.
  [[nodiscard]] std::string TitleOf(std::uint32_t window) {
    std::string title;
    for (const auto &created : SentOf<app::CreateWindow>(harness.Platform())) {
      if (created.window == window) {
        title = created.title;
      }
    }
    for (const auto &set : SentOf<app::SetTitle>(harness.Platform())) {
      if (set.window == window) {
        title = set.title;
      }
    }
    return title;
  }

  /// Whether some label sent to the worker says `text`.
  [[nodiscard]] bool SaidText(const std::string &text) {
    const auto sets = SentOf<app::SetText>(harness.Platform());
    return std::ranges::any_of(
        sets, [&text](const auto &set) { return set.text == text; });
  }

  /// The fill the last record sent for button `node` of window `window` gave
  /// it; empty when none was sent.
  [[nodiscard]] std::string FillOfButton(std::uint32_t window,
                                         std::uint32_t node) {
    std::string fill;
    for (const auto &set : SentOf<app::SetButton>(harness.Platform())) {
      if (set.window == window && set.node == node) {
        fill = set.container.fill;
      }
    }
    return fill;
  }

  /// Whether some label sent to the worker begins with `text`.
  [[nodiscard]] bool SaidTextStartingWith(const std::string &text) {
    const auto sets = SentOf<app::SetText>(harness.Platform());
    return std::ranges::any_of(sets, [&text](const auto &set) {
      return std::string(set.text).starts_with(text);
    });
  }

  /// One turn of a run: what the test does as it begins, then the messages
  /// the worker sends in it.
  struct Sent {
    // Shared, since a braced list of turns copies them and a message may not
    // be copied.
    std::shared_ptr<std::vector<app::FromWorker>> messages =
        std::make_shared<std::vector<app::FromWorker>>();

    Sent() = default;
    template <typename First, typename... Rest>
      requires(!std::same_as<std::remove_cvref_t<First>, Sent>)
    // NOLINTNEXTLINE(google-explicit-constructor,hicpp-explicit-conversions)
    Sent(First &&first, Rest &&...rest) {
      messages->emplace_back(std::forward<First>(first));
      (messages->emplace_back(std::forward<Rest>(rest)), ...);
    }
  };
  struct Turn {
    std::function<void()> act;
    Sent sent;
  };

  /// Runs the loop over `turns`, a turn each wait, and gives the status.
  int Turns(std::vector<Turn> turns) {
    // Each turn's first message is an `environment`, whose handler is where
    // the test acts; the handshake has the first.
    const auto acts = std::make_shared<std::vector<std::function<void()>>>();
    acts->emplace_back(nullptr);
    std::vector<Batch> batches;
    for (Turn &turn : turns) {
      acts->emplace_back(std::move(turn.act));
      toolkit::detail::Received received = Messages(FirstEnvironment());
      for (app::FromWorker &message : *turn.sent.messages) {
        received.messages.emplace_back(std::move(message));
      }
      batches.emplace_back(std::move(received));
    }
    const auto next = std::make_shared<std::size_t>(0);
    harness.App().OnEnvironment([acts, next](const Environment & /*env*/) {
      if (*next < acts->size() && (*acts)[*next]) {
        const auto act = (*acts)[*next];
        ++*next;
        act();
      } else {
        ++*next;
      }
    });
    return harness.Run(batches);
  }

  Harness harness;
  FakeFiles files;
  FakeChoosers choosers;
  DocumentLog log;
  // What the controller follows its files with, and keeps its recent
  // documents in (file-tracking R8, R26).
  PipedWatcher watcher;
  FakeRecentStore recent;

 private:
  DocumentController &Build(DocumentOptions options, bool own_watcher,
                            Factory factory) {
    const auto make = [this, factory = std::move(factory)] {
      return factory ? factory(harness)
                     : std::unique_ptr<Document>(
                           std::make_unique<FakeDocument>(harness.App(), log));
    };
    if (own_watcher) {
      held_.emplace(harness.App(), files, choosers, make, std::move(options));
    } else {
      held_.emplace(harness.App(), files, choosers, make, std::move(options),
                    watcher, recent);
    }
    return *held_;
  }

  std::optional<DocumentController> held_;

 public:
  DocumentController &controller;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

}  // namespace solibre::appframework::testing

#endif  // TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_DOCUMENTS_RIG_H_
