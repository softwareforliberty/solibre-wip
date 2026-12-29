#include "app_sessions.h"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "app_model.h"
#include "apps_record.h"
#include "desktop_feed.h"
#include "desktop_restarts.h"
#include "document_format.h"
#include "focus_rules.h"
#include "found_apps.h"
#include "input_events.h"
#include "messages.h"
#include "scene/kept_messages.h"
#include "scene/menus.h"
#include "shortcuts.h"
#include "windows.h"

namespace solibre::display {

namespace {

constexpr std::int32_t kSigKill = 9;
constexpr const char *kPastTheApps = "app past the found apps";

bool IsAppsNormalWindow(const StackEntry &entry, std::size_t app) {
  return HasFrame(entry.kind) && entry.connection == Connection::kFoundApp &&
         entry.app == app;
}

std::size_t WindowsOf(const WindowSnapshot &snapshot, std::size_t app) {
  return static_cast<std::size_t>(
      std::ranges::count_if(snapshot.stack, [app](const StackEntry &entry) {
        return IsAppsNormalWindow(entry, app);
      }));
}

std::vector<WindowKey> KeysOf(const WindowSnapshot &snapshot, std::size_t app) {
  std::vector<WindowKey> keys;
  for (const StackEntry &entry : snapshot.stack) {
    if (IsAppsNormalWindow(entry, app)) {
      keys.push_back(entry.key);
    }
  }
  return keys;
}

// The window the keyboard goes back to, or has: while a menu is shown, the
// one that had it before.
std::optional<WindowKey> TargetOf(const WindowSnapshot &snapshot) {
  return snapshot.menu_shown ? snapshot.menu_return : snapshot.focused;
}

bool IsClosable(const WindowSnapshot &snapshot, const WindowKey &key) {
  const auto found = std::ranges::find(snapshot.stack, key, &StackEntry::key);
  return found == snapshot.stack.end() || found->closable;
}

bool HasNormalWindow(const WindowSnapshot &snapshot,
                     const std::optional<WindowKey> &key) {
  return key &&
         std::ranges::any_of(snapshot.stack, [&key](const StackEntry &entry) {
           return entry.key == *key && HasFrame(entry.kind);
         });
}

}  // namespace

AppSessions::AppSessions(const WindowView &view, SessionOutput &output)
    : view_(&view), output_(&output) {}

void AppSessions::SetApps(FoundApps apps) {
  model_ = AppModel(std::move(apps));
  kept_.assign(model_.Size(), scene::KeptMessages{});
}

AppSessions::Problem AppSessions::Past(std::size_t app) const {
  return app >= model_.Size() ? Problem(kPastTheApps) : std::nullopt;
}

// R17: activating an app.
AppSessions::Problem AppSessions::Activate(std::size_t app, Millis now) {
  if (Problem past = Past(app)) {
    return past;
  }
  const WindowSnapshot snapshot = view_->Snapshot();
  const FoundApp &found = model_.Apps().At(app);
  switch (model_.Activate(app, WindowsOf(snapshot, app), view_->AtAppLimit())) {
    case Activation::kNothing:
      break;
    case Activation::kStart:
      model_.StartSent(app);
      output_->StartBundle(app, found);
      break;
    case Activation::kAtLimit:
      output_->Print(
          CannotStartFoundAppMessage(found.id, output_->Reason(EMFILE)));
      kept_[app].DropOpens();
      break;
    case Activation::kRaise:
      output_->RaiseAndFocus(KeysOf(snapshot, app));
      SetFocused(app);
      break;
    case Activation::kReopen:
      output_->FocusWindow(std::nullopt);
      SetFocused(app);
      Send(app, scene::MessageKind::kReopen);
      break;
  }
  Pump(now);
  return std::nullopt;
}

// text-editor R14, spreadsheet R31: an `open` for the first app that opens the
// path's format.
void AppSessions::OpenDocument(const std::string &path, Millis now) {
  const std::optional<std::size_t> opener = model_.Opener(FormatOf(path));
  if (!opener) {
    output_->Print(NoAppOpensMessage(path));
    return;
  }
  const std::size_t app = *opener;
  const scene::KeptMessage message{scene::MessageKind::kOpen, 0, path};
  if (model_.Running(app)) {
    if (!output_->SendToApp(app, message)) {
      static_cast<void>(kept_[app].KeepOpen(path));
    }
  } else {
    switch (model_.Activate(app, 0, view_->AtAppLimit())) {
      case Activation::kStart:
        model_.StartSent(app);
        output_->StartBundle(app, model_.Apps().At(app));
        static_cast<void>(kept_[app].KeepOpen(path));
        break;
      case Activation::kAtLimit:
        output_->Print(CannotStartFoundAppMessage(model_.Apps().At(app).id,
                                                  output_->Reason(EMFILE)));
        kept_[app].DropOpens();
        break;
      default:
        // The start is pending: the open waits for it.
        static_cast<void>(kept_[app].KeepOpen(path));
        break;
    }
  }
  Pump(now);
}

bool AppSessions::Opening(std::size_t app) const {
  return app < kept_.size() && kept_[app].HasOpen();
}

// R19: quitting.
AppSessions::Problem AppSessions::Quit(std::size_t app) {
  if (Problem past = Past(app)) {
    return past;
  }
  const WindowSnapshot snapshot = view_->Snapshot();
  const AppConnectionFacts facts =
      app < snapshot.apps.size() ? snapshot.apps[app] : AppConnectionFacts{};
  switch (model_.Quit(app, facts.connected && !facts.not_responding)) {
    case QuitAction::kNothing:
      break;
    case QuitAction::kQuit:
      Send(app, scene::MessageKind::kQuit);
      break;
    case QuitAction::kForceQuit:
      ForceQuit(app);
      break;
  }
  return std::nullopt;
}

void AppSessions::ForceQuit(std::size_t app) {
  output_->Signal(model_.Pid(app), kSigKill);
  output_->ForceEnd(app);
}

// R25, R34: Settings, for an app that runs and handles them.
AppSessions::Problem AppSessions::OpenSettings(std::size_t app) {
  if (Problem past = Past(app)) {
    return past;
  }
  if (model_.Running(app) && model_.Settings(app)) {
    Send(app, scene::MessageKind::kSettings);
  }
  return std::nullopt;
}

// Toolkit-parts R32: About, for an app that runs; a stopped app has none to
// show it, and its item is disabled.
AppSessions::Problem AppSessions::OpenAbout(std::size_t app) {
  if (Problem past = Past(app)) {
    return past;
  }
  if (model_.Running(app)) {
    Send(app, scene::MessageKind::kAbout);
  }
  return std::nullopt;
}

// R27, R34: an item of the focused app, which `pick` names. The core holds no
// menu: the app's worker drops an item that isn't enabled (file-tracking R29).
AppSessions::Problem AppSessions::Pick(std::size_t app, std::uint32_t item) {
  if (Problem past = Past(app)) {
    return past;
  }
  if (model_.Focused() == app && model_.Running(app)) {
    Send(app, scene::MessageKind::kPicked, item);
  }
  return std::nullopt;
}

// Sends the app's worker the message, keeping it while the worker has no
// channel (R28).
void AppSessions::Send(std::size_t app, scene::MessageKind kind,
                       std::uint32_t item) {
  if (!output_->SendToApp(app, scene::KeptMessage{kind, item})) {
    static_cast<void>(kept_[app].Keep(kind, item));
  }
}

// Keeps a message that was taken and not sent, an `open` with its path.
void AppSessions::KeepAgain(std::size_t app,
                            const scene::KeptMessage &message) {
  if (message.kind == scene::MessageKind::kOpen) {
    static_cast<void>(kept_[app].KeepOpen(message.path));
  } else {
    static_cast<void>(kept_[app].Keep(message.kind, message.item));
  }
}

// Sends what was kept, in order, until the worker refuses one; that and what
// follows stay kept. Whether any stays.
bool AppSessions::FlushKept(std::size_t app) {
  const std::vector<scene::KeptMessage> waiting = kept_[app].Take();
  for (std::size_t each = 0; each < waiting.size(); ++each) {
    if (!output_->SendToApp(app, waiting[each])) {
      for (std::size_t rest = each; rest < waiting.size(); ++rest) {
        KeepAgain(app, waiting[rest]);
      }
      return true;
    }
  }
  return false;
}

// R10, R13: found app `app`'s start was answered with its process, or failed.
void AppSessions::OnBundleReply(std::size_t app, const Reply &reply,
                                Millis now) {
  if (app >= model_.Size()) {
    return;
  }
  if (reply) {
    model_.Started(app, *reply);
  } else {
    output_->Print(CannotStartFoundAppMessage(model_.Apps().At(app).id,
                                              output_->Reason(reply.error())));
    model_.StartFailed(app);
    kept_[app].DropOpens();
    output_->EndFoundApp(app);
  }
  Pump(now);
}

// R11, R33: the desktop starts unless it runs, starts or is held, or has
// failed too often.
void AppSessions::StartDesktop(Millis now) {
  if (desktop_ != DesktopRun::kStopped || view_->DesktopHeld() ||
      restarts_.GivenUp()) {
    return;
  }
  desktop_ = DesktopRun::kPending;
  output_->StartDesktop();
  Pump(now);
}

void AppSessions::OnDesktopReply(const Reply &reply, Millis now) {
  if (reply) {
    desktop_ = DesktopRun::kRunning;
    desktop_pid_ = *reply;
    feed_.Reset();
  } else {
    output_->Print(CannotStartDesktopMessage(output_->Reason(reply.error())));
    desktop_ = DesktopRun::kStopped;
    OnDesktopEnded(now);
  }
  Pump(now);
}

// R33: the desktop's process ended, or never started: its connection goes,
// and it starts again after 1 second unless it keeps failing.
void AppSessions::OnDesktopEnded(Millis now) {
  output_->EndDesktopConnection();
  feed_.Reset();
  if (restarts_.Ended(now) == DesktopRestarts::End::kKeepsFailing) {
    output_->Print(DesktopKeepsFailingMessage());
  }
}

// R33: the desktop's connection ended while its process may run on.
void AppSessions::OnDesktopConnectionEnded() {
  output_->EndDesktopConnection();
  if (desktop_ == DesktopRun::kRunning) {
    output_->Signal(desktop_pid_, kSigKill);
  }
  feed_.Reset();
  // A new desktop is told the focused app and none of its menus: they come
  // again from the app.
  if (const auto focused = model_.Focused()) {
    AskAgain(*focused);
  }
}

void AppSessions::OnEnded(std::int32_t pid, Millis now) {
  if (desktop_ == DesktopRun::kRunning && pid == desktop_pid_) {
    desktop_ = DesktopRun::kStopped;
    desktop_pid_ = 0;
    OnDesktopEnded(now);
  } else if (const auto app = model_.Ended(pid)) {
    OnAppEnded(*app);
  }
  Pump(now);
}

// R16, R20: an app stopped running. Its windows stay, unresponsive, until
// closed; and when it was the focused app, the topmost window of an app that
// runs takes focus, else the focused app is none.
void AppSessions::OnAppEnded(std::size_t app) {
  const bool focused = model_.Focused() == app;
  static_cast<void>(kept_[app].Take());
  output_->AppStopped(app);
  if (!focused) {
    return;
  }
  const WindowSnapshot snapshot = view_->Snapshot();
  Apply(NextFocus(FocusInput{.event = FocusEvent::kAppStopped,
                             .stack = snapshot.stack,
                             .window = std::nullopt,
                             .focused_app = app}));
}

void AppSessions::OnWindowShown(std::size_t app) {
  if (app < model_.Size()) {
    model_.WindowShown(app);
  }
}

void AppSessions::OnMenusBegin(std::size_t app) {
  if (app < model_.Size()) {
    model_.Shortcuts(app).Begin();
  }
}

void AppSessions::OnMenuItems(std::size_t app,
                              const std::vector<scene::MenuItemSpec> &items) {
  if (app < model_.Size()) {
    model_.Shortcuts(app).Add(items);
  }
}

bool AppSessions::OnMenusEnd(std::size_t app, bool settings) {
  if (app >= model_.Size()) {
    return false;
  }
  model_.Shortcuts(app).End();
  if (model_.Settings(app) == settings) {
    return false;
  }
  model_.SetSettings(app, settings);
  AskAgain(app);
  return true;
}

void AppSessions::AskAgain(std::size_t app) {
  if (model_.Focused() == app) {
    ask_ = app;
  }
}

// The focused app is `app`: its worker is asked for its menus, which the
// desktop's worker is then given as they pass.
void AppSessions::SetFocused(std::optional<std::size_t> app) {
  if (app && app != model_.Focused() && model_.Running(*app)) {
    ask_ = app;
  }
  model_.Focused(app);
}

void AppSessions::Apply(const FocusAnswer &answer) {
  if (answer.window == FocusChange::kSet) {
    output_->FocusWindow(answer.key);
  } else if (answer.window == FocusChange::kNone) {
    output_->FocusWindow(std::nullopt);
  }
  if (answer.app == FocusChange::kSet) {
    SetFocused(answer.app_index);
  } else if (answer.app == FocusChange::kNone) {
    SetFocused(std::nullopt);
  }
}

// R15: the focused app follows the window with keyboard focus.
void AppSessions::OnFocused(const std::optional<WindowKey> &window) {
  const WindowSnapshot snapshot = view_->Snapshot();
  const FocusAnswer answer = NextFocus(FocusInput{.event = FocusEvent::kFocused,
                                                  .stack = snapshot.stack,
                                                  .window = window,
                                                  .focused_app = std::nullopt});
  if (answer.app == FocusChange::kSet) {
    SetFocused(answer.app_index);
  } else if (answer.app == FocusChange::kNone) {
    SetFocused(std::nullopt);
  }
}

// R29: a key the shortcuts take goes no further, and acts. An open menu is
// dismissed first, as Escape does.
bool AppSessions::OnKey(const InputEvent &event, Millis now) {
  const WindowSnapshot snapshot = view_->Snapshot();
  const std::optional<std::size_t> focused = model_.Focused();
  ShortcutFocus focus;
  if (focused && model_.Running(*focused)) {
    focus.shortcuts = &model_.Shortcuts(*focused);
    focus.settings = model_.Settings(*focused);
  }
  focus.window = HasNormalWindow(snapshot, TargetOf(snapshot));
  const ShortcutResult result = shortcuts_.OnKey(event, focus);
  if (result.action) {
    if (snapshot.menu_shown) {
      static_cast<void>(output_->SendToDesktop(DesktopDismiss{}));
    }
    RunShortcut(*result.action, snapshot);
    Pump(now);
  }
  return result.taken;
}

void AppSessions::RunShortcut(const ShortcutAction &action,
                              const WindowSnapshot &snapshot) {
  const std::optional<std::size_t> focused = model_.Focused();
  switch (action.kind) {
    case ShortcutAction::Kind::kQuit:
      if (focused) {
        static_cast<void>(Quit(*focused));
      }
      break;
    case ShortcutAction::Kind::kCloseWindow:
      // A window without the close button is not closed by Super+W (R10).
      if (const auto target = TargetOf(snapshot);
          target && IsClosable(snapshot, *target)) {
        output_->CloseWindow(*target);
      }
      break;
    case ShortcutAction::Kind::kSettings:
      if (focused) {
        Send(*focused, scene::MessageKind::kSettings);
      }
      break;
    case ShortcutAction::Kind::kPick:
      if (focused) {
        Send(*focused, scene::MessageKind::kPicked, action.item);
      }
      break;
  }
}

// What the desktop and the record are shown of each found app, from the
// owners of the facts.
AppsView AppSessions::ViewOf(const WindowSnapshot &snapshot) const {
  std::vector<AppFacts> facts(model_.Size());
  for (std::size_t app = 0; app < facts.size(); ++app) {
    facts[app].windows = WindowsOf(snapshot, app);
    facts[app].not_responding =
        app < snapshot.apps.size() && snapshot.apps[app].not_responding;
  }
  return model_.Snapshot(facts);
}

// R34: sends the desktop's worker what it has not been told, until its
// connection refuses one.
bool AppSessions::FeedDesktop(const AppsView &view, Millis now) {
  if (!view_->DesktopReady()) {
    return false;
  }
  const auto changes = feed_.Changes(model_.Apps(), view);
  const bool all_taken =
      std::ranges::all_of(changes, [this](const DesktopMessage &message) {
        if (!output_->SendToDesktop(message)) {
          return false;
        }
        feed_.Taken(message);
        return true;
      });
  if (!all_taken) {
    retry_ = now + kRetry;
  }
  return all_taken;
}

// File-tracking R42: the focused app's worker is asked for its menus once the
// desktop's worker has taken what it was proposed, which clears its menus
// first; the set then passes through the core to it.
void AppSessions::AskMenus(Millis now) {
  if (!ask_) {
    return;
  }
  if (model_.Focused() != ask_ || !model_.Running(*ask_) ||
      output_->SendMenus(*ask_)) {
    ask_.reset();
    return;
  }
  retry_ = now + kRetry;
}

void AppSessions::NoteRecord(const std::string &text, Millis now) {
  if (text_ == text) {
    return;
  }
  text_ = text;
  record_.Changed();
  if (!record_due_) {
    record_due_ = record_.NextWrite(now);
  }
}

void AppSessions::Pump(Millis now) {
  const AppsView view = ViewOf(view_->Snapshot());
  retry_.reset();
  if (FeedDesktop(view, now)) {
    AskMenus(now);
  }
  for (std::size_t app = 0; app < kept_.size(); ++app) {
    if (FlushKept(app)) {
      retry_ = now + kRetry;
    }
  }
  NoteRecord(AppsRecordText(model_.Apps(), view), now);
}

void AppSessions::OnTime(Millis now) {
  if (restarts_.Due(now)) {
    restarts_.Restarted();
    StartDesktop(now);
  }
  Pump(now);
  if (record_due_ && *record_due_ <= now) {
    record_.Attempted(now,
                      output_->WriteAppsRecord(text_.value_or(std::string())));
    record_due_ = record_.NextWrite(now);
  }
}

std::optional<AppSessions::Millis> AppSessions::NextDeadline() const {
  std::optional<Millis> earliest;
  for (const std::optional<Millis> &time :
       {record_due_, retry_, restarts_.Deadline()}) {
    if (time && (!earliest || *time < *earliest)) {
      earliest = time;
    }
  }
  return earliest;
}

}  // namespace solibre::display
