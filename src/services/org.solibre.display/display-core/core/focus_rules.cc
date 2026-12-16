#include "focus_rules.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>

#include "windows.h"

namespace solibre::display {

namespace {

const StackEntry *Find(std::span<const StackEntry> stack,
                       const std::optional<WindowKey> &key) {
  if (!key) {
    return nullptr;
  }
  const auto found = std::ranges::find(stack, *key, &StackEntry::key);
  return found == stack.end() ? nullptr : &*found;
}

// The topmost normal window of the app's current run (a found app's), if
// `app` is given, else of any found app.
const StackEntry *TopOf(std::span<const StackEntry> stack,
                        const std::optional<std::size_t> &app) {
  const auto found = std::ranges::find_if(
      stack.rbegin(), stack.rend(), [&app](const StackEntry &entry) {
        return HasFrame(entry.kind) && !entry.hidden &&
               entry.connection == Connection::kFoundApp &&
               (!app || entry.app == *app);
      });
  return found == stack.rend() ? nullptr : &*found;
}

FocusAnswer Focus(const StackEntry &entry) {
  FocusAnswer answer;
  answer.window = FocusChange::kSet;
  answer.key = entry.key;
  answer.app = FocusChange::kSet;
  answer.app_index = entry.app;
  return answer;
}

// R15: the window with keyboard focus makes its app the focused app; none,
// the desktop's windows and a window that isn't there leave it.
FocusAnswer AfterFocused(const FocusInput &input) {
  const StackEntry *entry = Find(input.stack, input.window);
  if (entry == nullptr || entry->connection == Connection::kDesktop) {
    return {};
  }
  FocusAnswer answer;
  if (entry->connection == Connection::kFoundApp) {
    answer.app = FocusChange::kSet;
    answer.app_index = entry->app;
  } else {
    answer.app = FocusChange::kNone;
  }
  return answer;
}

// R72: the focused app's topmost remaining window, else no window.
FocusAnswer AfterFocusedGone(const FocusInput &input) {
  FocusAnswer answer;
  const StackEntry *top =
      input.focused_app ? TopOf(input.stack, input.focused_app) : nullptr;
  if (top == nullptr) {
    answer.window = FocusChange::kNone;
  } else {
    answer.window = FocusChange::kSet;
    answer.key = top->key;
  }
  return answer;
}

// R26: a menu's window goes back to the one that had focus before it, if it
// is still there, else R72's answer.
FocusAnswer AfterMenuClosed(const FocusInput &input) {
  if (const StackEntry *back = Find(input.stack, input.window)) {
    FocusAnswer answer;
    answer.window = FocusChange::kSet;
    answer.key = back->key;
    return answer;
  }
  return AfterFocusedGone(input);
}

// R16: the topmost window whose app runs, else no app, with focus where it
// is.
FocusAnswer AfterAppStopped(const FocusInput &input) {
  if (const StackEntry *top = TopOf(input.stack, std::nullopt)) {
    return Focus(*top);
  }
  FocusAnswer answer;
  answer.app = FocusChange::kNone;
  return answer;
}

}  // namespace

FocusAnswer NextFocus(const FocusInput &input) {
  switch (input.event) {
    case FocusEvent::kFocused:
      return AfterFocused(input);
    case FocusEvent::kFocusedGone:
      return AfterFocusedGone(input);
    case FocusEvent::kAppStopped:
      return AfterAppStopped(input);
    case FocusEvent::kMenuClosed:
      return AfterMenuClosed(input);
  }
  return {};
}

}  // namespace solibre::display
