#include "toolkit_core.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/toolkit/types.h>

#include "events.h"
#include "flip_inputs.h"
#include "item_batches.h"
#include "node_state.h"
#include "ports.h"
#include "protocol/app.h"
#include "scene/limits.h"
#include "timers.h"
#include "values.h"
#include "watches.h"
#include "window_model.h"

namespace solibre::toolkit::detail {
namespace {

namespace app = display::protocol::app;
namespace scene = display::scene;

// What `Run` gives for a connection that ends or fails.
constexpr int kConnectionFailed = 1;

// The worker gives the scale in 256ths.
constexpr double kScaleSteps = 256;

// The messages of the handshake that answers a `session`.
std::vector<Outbound> Answer(std::uint32_t session) {
  std::vector<Outbound> answer;
  answer.push_back({.message = app::Hello{.min_version = app::kMinVersion,
                                          .max_version = app::kMaxVersion},
                    .pixels = nullptr});
  answer.push_back({.message = app::Join{session}, .pixels = nullptr});
  return answer;
}

// For each message, whether a later `flipped` of the same window and node
// follows it in the read: the app handles only the last flip of a switch
// (system-settings R32).
std::vector<bool> SupersededFlips(
    const std::vector<app::FromWorker> &messages) {
  std::vector<bool> superseded(messages.size(), false);
  std::set<std::pair<std::uint32_t, std::uint32_t>> followed;
  for (std::size_t at = messages.size(); at > 0; --at) {
    if (const auto *flipped = std::get_if<app::Flipped>(&messages[at - 1])) {
      superseded[at - 1] =
          !followed.emplace(flipped->window, flipped->node).second;
    }
  }
  return superseded;
}

}  // namespace

ToolkitCore::ToolkitCore(Platform &platform, AppEvents &app)
    : platform_(&platform),
      app_(&app),
      timers_(platform.Time()),
      posts_(platform.Wakeup()),
      dispatch_(windows_, closing_, stacks_, presses_),
      requests_(changes_),
      layouts_(platform.Fonts()),
      field_texts_(windows_, stacks_, layouts_, app) {
  dispatch_.SetTextEvents(&field_texts_);
}

void ToolkitCore::Register(WindowModel &model) {
  model.SetTextMemory(platform_->Text());
  windows_[model.Id()] = &model;
}

std::int64_t ToolkitCore::WindowPixels(double scale) const {
  return std::accumulate(windows_.begin(), windows_.end(), std::int64_t{0},
                         [scale](std::int64_t total, const auto &entry) {
                           return total + entry.second->DevicePixels(scale);
                         });
}

std::size_t ToolkitCore::WindowCountOf(WindowKind kind) const {
  return static_cast<std::size_t>(std::ranges::count_if(
      windows_,
      [kind](const auto &entry) { return entry.second->Kind() == kind; }));
}

void ToolkitCore::Unregister(std::uint32_t window) {
  windows_.erase(window);
  closing_.erase(window);
  stacks_.Remove(window);
  field_texts_.WindowGone(window);
}

void ToolkitCore::CloseWindow(std::uint32_t window) {
  if (windows_.contains(window)) {
    closing_.insert(window);
  }
}

void ToolkitCore::Post(std::function<void()> function) {
  posts_.Post(std::move(function));
}

TimerHandle ToolkitCore::After(std::chrono::milliseconds delay,
                               std::function<void()> function) {
  return timers_.After(delay, std::move(function));
}

void ToolkitCore::Quit(int code) {
  if (!status_) {
    status_ = code;
  }
}

void ToolkitCore::CloseAll() {
  for (const auto &[id, model] : windows_) {
    closing_.insert(id);
  }
}

bool ToolkitCore::AwaitEnvironment() {
  while (!environment_seen_) {
    if (Turn(platform_->Wait(std::nullopt, watches_->Descriptors()))) {
      return false;
    }
  }
  return true;
}

void ToolkitCore::Fail(const std::string &cause) {
  if (failure_.empty()) {
    failure_ = cause;
  }
  Quit(kConnectionFailed);
}

bool ToolkitCore::Send(const Outbound &outbound) {
  if (platform_->Out().Send(outbound.message, outbound.pixels.get())) {
    return true;
  }
  Fail(platform_->Out().Failure());
  return false;
}

bool ToolkitCore::SendAll(const std::vector<Outbound> &messages) {
  return std::ranges::all_of(
      messages, [this](const Outbound &outbound) { return Send(outbound); });
}

namespace {

// Appends the messages to `out` in transactions of at most the worker's limit
// on changes, each ending in a `commit`. Removals can't be refused, so a turn
// may hold more than one transaction's worth. Every window's messages come
// parents first, so a split never breaks the tree's rules.
void AppendTransactions(std::vector<Outbound> messages,
                        std::vector<Outbound> &out) {
  std::size_t changes = 0;
  for (Outbound &message : messages) {
    // A list's batches and end are no change of their own, and no split falls
    // inside a list (R42).
    const bool is_list_part = IsListPart(message.message);
    if (!is_list_part && changes == scene::kMaxChanges) {
      out.push_back({.message = app::Commit{}, .pixels = nullptr});
      changes = 0;
    }
    out.push_back(std::move(message));
    changes += is_list_part ? 0 : 1;
  }
  if (changes > 0) {
    out.push_back({.message = app::Commit{}, .pixels = nullptr});
  }
}

// The desktop's requests join the transaction (desktop R51); a pop-up's
// opening follows it, since the worker checks the node it names against what
// it has committed, which an app that adds a widget and shows a menu at it in
// one turn needs this turn's commit to hold.
void SortRequests(std::vector<Outbound> requests,
                  std::vector<Outbound> &transaction,
                  std::vector<Outbound> &after) {
  for (Outbound &request : requests) {
    const bool later =
        std::holds_alternative<app::OpenPopUp>(request.message) ||
        PopUpListOf(request.message).has_value();
    (later ? after : transaction).push_back(std::move(request));
  }
}

}  // namespace

void ToolkitCore::OnSession(const app::Session &session) {
  // The first session and every later one are answered alike: the whole of
  // every window as it is now, with nothing from the app (R54), in as few
  // transactions as the worker's limit on changes allows. A window about to
  // go is not made again, so the new worker is never told to destroy what it
  // never knew. The old worker's presses end first, so that what their
  // handlers change is in the replay (canvas-slider R9).
  presses_.EndAll();
  std::vector<Outbound> answer = Answer(session.session);
  std::vector<Outbound> replay;
  for (const auto &[id, model] : windows_) {
    if (closing_.contains(id)) {
      model->Forget();
      continue;
    }
    std::ranges::move(model->Replay(), std::back_inserter(replay));
    CheckTextKept(*model);
  }
  // The menus join the windows' messages before the split (R50).
  std::ranges::move(app_->ReplayMenus(), std::back_inserter(replay));
  AppendTransactions(std::move(replay), answer);
  joined_ = true;
  changes_.Reset();
  [[maybe_unused]] const bool sent = SendAll(answer);
}

void ToolkitCore::AnswerRefusedGrids(WindowModel &model) {
  // A grid whose cells could not be built into a group tells its app, after
  // this flush and in the loop's next turn (spreadsheet R49).
  const std::uint32_t window = model.Id();
  for (const std::uint32_t node : model.TakeRefusedGrids()) {
    Post([this, window, node] {
      const auto found = windows_.find(window);
      const NodeState *state =
          found == windows_.end() ? nullptr : found->second->Find(node);
      if (state != nullptr && state->Events() != nullptr) {
        state->Events()->GridAnswer(true);
      }
    });
  }
}

void ToolkitCore::CheckTextKept(WindowModel &model) {
  if (model.TakeTextLost()) {
    // A text area's copy could not be sealed again: the worker would show it
    // empty (text-editor R12).
    Fail("out of memory");
  }
}

void ToolkitCore::CheckHello(const app::Hello &hello) {
  if (!app::Agree(hello)) {
    Fail("the display's version is not one the toolkit speaks");
  }
}

void ToolkitCore::OnQuitRequest() {
  if (app_->OnQuit()) {
    CloseAll();
    Quit(0);
  }
}

bool ToolkitCore::TakeText(app::FromWorker &message) {
  if (const auto *theme = std::get_if<app::TextTheme>(&message)) {
    const auto mapped = platform_->Text().Map(theme->text);
    if (mapped) {
      layouts_.OnTheme(std::string(mapped->bytes), theme->fonts);
    }
    return true;
  }
  if (auto *font = std::get_if<app::TextFont>(&message)) {
    layouts_.OnFont(std::move(font->font));
    if (layouts_.Ready()) {
      field_texts_.LayoutReady();
    }
    return true;
  }
  return false;
}

void ToolkitCore::Handle(const app::FromWorker &message) {
  if (const auto *hello = std::get_if<app::Hello>(&message)) {
    CheckHello(*hello);
  } else if (const auto *session = std::get_if<app::Session>(&message)) {
    OnSession(*session);
  } else if (const auto *ping = std::get_if<app::Ping>(&message)) {
    // R53: its pong here, after the callbacks of the messages before it and
    // before those of the messages after it, whatever the app is doing.
    [[maybe_unused]] const bool sent =
        Send({.message = app::Pong{ping->serial}, .pixels = nullptr});
  } else if (const auto *environment =
                 std::get_if<app::Environment>(&message)) {
    environment_seen_ = true;
    layouts_.SetScale(environment->scale / kScaleSteps);
    app_->OnEnvironment(Environment{
        .scale = environment->scale / kScaleSteps,
        .screen =
            Size{.width = environment->width, .height = environment->height},
        .desktop = environment->desktop,
        .bundle = NoneIfEmpty(environment->bundle),
        .opening = environment->opening,
        .theme = environment->theme,
        .about = AboutOf(environment->about)});
  } else if (const auto *variant = std::get_if<app::Variant>(&message)) {
    app_->OnVariant(variant->variant == app::ThemeVariant::kDark
                        ? Variant::kDark
                        : Variant::kLight);
  } else if (!HandleForApp(message) && !desktop_.Handle(message)) {
    dispatch_.Handle(message);
  }
}

bool ToolkitCore::HandleForApp(const app::FromWorker &message) {
  if (std::holds_alternative<app::Quit>(message)) {
    OnQuitRequest();
  } else if (std::holds_alternative<app::Reopen>(message)) {
    app_->OnReopen();
  } else if (std::holds_alternative<app::Settings>(message)) {
    app_->OnSettings();
  } else if (std::holds_alternative<app::About>(message)) {
    app_->OnAbout();
  } else if (const auto *picked = std::get_if<app::Picked>(&message)) {
    app_->Picked(picked->item);
  } else if (!HandleForStacks(message)) {
    return HandleOpen(message);
  }
  return true;
}

// The answers a pop-up menu waits for.
bool ToolkitCore::HandleForStacks(const app::FromWorker &message) {
  if (const auto *answer = std::get_if<app::PopUpAnswer>(&message)) {
    // An answer nothing waits for is no one's: it was answered already.
    [[maybe_unused]] const bool waited =
        pop_ups_.Answer(answer->pop_up, answer->item);
    return true;
  }
  return false;
}

// A document the core asks the app to open.
bool ToolkitCore::HandleOpen(const app::FromWorker &message) {
  if (const auto *open = std::get_if<app::Open>(&message)) {
    // Kept until the app has a handler, a ninth dropped (text-editor R15).
    if (!app_->OnOpen(open->path) && opens_.size() < scene::kMaxKeptOpens) {
      opens_.push_back(open->path);
    }
  } else {
    return false;
  }
  return true;
}

void ToolkitCore::RunPosted() {
  for (const auto &function : posts_.Drain()) {
    function();
  }
}

void ToolkitCore::RunTimers() {
  for (const auto &function : timers_.TakeDue()) {
    function();
  }
}

// A handler runs on a copy of the set's own pointer: it may drop the last
// watch, which is no reason for the set to go while it runs.
void ToolkitCore::RunWatches(const std::vector<int> &ready) {
  const std::shared_ptr<Watches> watches = watches_;
  watches->Run(ready);
}

void ToolkitCore::Flush() {
  if (!joined_) {
    return;
  }
  std::vector<Outbound> transaction;
  for (const auto &[id, model] : windows_) {
    if (!closing_.contains(id)) {
      std::ranges::move(model->Flush(), std::back_inserter(transaction));
      CheckTextKept(*model);
      AnswerRefusedGrids(*model);
    }
  }
  std::ranges::move(app_->FlushMenus(), std::back_inserter(transaction));
  std::vector<Outbound> after;
  std::vector<Outbound> requests = requests_.Flush();
  AnswerGonePopUps(requests);
  SortRequests(std::move(requests), transaction, after);
  for (const std::uint32_t id : closing_) {
    const auto found = windows_.find(id);
    if (found != windows_.end() && found->second->Created()) {
      transaction.push_back(
          {.message = found->second->Destroy(), .pixels = nullptr});
    }
  }
  if (transaction.empty() && after.empty()) {
    return;
  }
  std::vector<Outbound> sending;
  AppendTransactions(std::move(transaction), sending);
  AppendTransactions(std::move(after), sending);
  [[maybe_unused]] const bool sent = SendAll(sending);
  changes_.Reset();
}

// Whether the worker, which checks a pop-up's owner and anchor against what it
// has committed, will find them there once this turn's transaction is in: the
// owner is not closing, and the anchor, if there is one, is in the owner and
// not in a hidden box.
bool ToolkitCore::PopUpCanOpen(const app::OpenPopUp &open) const {
  const auto owner = windows_.find(open.owner);
  if (owner == windows_.end() || closing_.contains(open.owner)) {
    return false;
  }
  if (open.anchor < 0) {
    return true;
  }
  const NodeState *anchor =
      owner->second->Find(static_cast<std::uint32_t>(open.anchor));
  return anchor != nullptr && !anchor->InHiddenBox();
}

// A pop-up that cannot open is answered with none, as the worker would answer
// one for an owner that has no focus, in a later turn so the app's handler
// never runs in the middle of this one's flush (R14, R26).
void ToolkitCore::AnswerGonePopUps(std::vector<Outbound> &requests) {
  std::vector<Outbound> kept;
  std::set<std::uint32_t> gone;
  for (Outbound &request : requests) {
    const auto *open = std::get_if<app::OpenPopUp>(&request.message);
    const auto listed = PopUpListOf(request.message);
    if (listed && gone.contains(*listed)) {
      continue;
    }
    if (open == nullptr || PopUpCanOpen(*open)) {
      kept.push_back(std::move(request));
      continue;
    }
    gone.insert(open->pop_up);
    posts_.Post([this, id = open->pop_up] { pop_ups_.Answer(id, 0); });
  }
  requests = std::move(kept);
}

const NodeState *ToolkitCore::FindOpen(std::uint32_t window,
                                       std::uint32_t node) const {
  const auto found = windows_.find(window);
  return found == windows_.end() || closing_.contains(window)
             ? nullptr
             : found->second->Find(node);
}

void ToolkitCore::EndLostPresses() {
  presses_.EndLost([this](std::uint32_t window, std::uint32_t node) {
    return FindOpen(window, node);
  });
}

void ToolkitCore::DestroyClosed() {
  const std::set<std::uint32_t> closing = std::exchange(closing_, {});
  for (const std::uint32_t id : closing) {
    if (windows_.erase(id) > 0) {
      field_texts_.WindowGone(id);
      app_->DestroyWindow(id);
    }
  }
}

std::optional<int> ToolkitCore::Turn(Received &received) {
  if (received.ended) {
    Fail(received.failure);
  }
  const std::vector<bool> superseded = SupersededFlips(received.messages);
  // Found before any message is handled, as a handled one may destroy a
  // control (controls-state-in-app-part-1 R9).
  const FlipInputs flips(received.messages,
                         [this](std::uint32_t window, std::uint32_t node) {
                           return FindOpen(window, node);
                         });
  for (std::size_t at = 0; at < received.messages.size(); ++at) {
    if (!superseded[at] && !TakeText(received.messages[at])) {
      Handle(received.messages[at]);
    }
    if (const auto control = flips.SettledBy(at)) {
      control->Settle();
    }
  }
  RunPosted();
  RunTimers();
  RunWatches(received.ready);
  EndLostPresses();
  app_->EndTurn();
  // Nothing reaches a connection that has ended, and a send that failed there
  // would give an orderly end the cause of its own (R57).
  if (!received.ended) {
    Flush();
  }
  DestroyClosed();
  return status_;
}

int ToolkitCore::Run() {
  // What the app made after `Connect` took the session goes first: nothing
  // may come to wake the loop for it. A send that fails here ends the loop at
  // its first turn.
  Flush();
  while (true) {
    if (const auto status =
            Turn(platform_->Wait(NextDeadline(), watches_->Descriptors()))) {
      return *status;
    }
  }
}

}  // namespace solibre::toolkit::detail
