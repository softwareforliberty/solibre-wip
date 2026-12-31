#include "router.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "cursors.h"
#include "decorations.h"
#include "drawing/geometry.h"
#include "input_events.h"
#include "protocol/worker.h"
#include "windows.h"

namespace solibre::display {

namespace {

namespace worker = protocol::worker;

worker::Button ButtonOf(Button button) {
  switch (button) {
    case Button::kLeft:
      return worker::Button::kLeft;
    case Button::kRight:
      return worker::Button::kRight;
    case Button::kMiddle:
      return worker::Button::kMiddle;
    case Button::kOther:
      break;
  }
  return worker::Button::kNone;
}

worker::ScrollSource ScrollSourceOf(ScrollSource source) {
  switch (source) {
    case ScrollSource::kWheel:
      return worker::ScrollSource::kWheel;
    case ScrollSource::kFinger:
      return worker::ScrollSource::kFinger;
    case ScrollSource::kContinuous:
      break;
  }
  return worker::ScrollSource::kContinuous;
}

// A length in logical units as points, the whole points it holds.
std::int32_t Points(double units) {
  return static_cast<std::int32_t>(std::floor(units * kPointsPerUnit));
}

// The pointer's place in points (1/256 logical unit) from the window's content
// box. Its time and modifiers are stamped by `Route`.
worker::Pointer PointerAt(const Window &window, worker::PointerKind kind,
                          worker::Button button, const PointF &position) {
  return {.window = window.key.id,
          .kind = kind,
          .button = button,
          .x = Points(position.x - window.content.x),
          .y = Points(position.y - window.content.y),
          .time = 0};
}

void Send(std::vector<Routed> &out, const WindowKey &window,
          WorkerInput message) {
  out.emplace_back(ToWorker{.window = window, .message = std::move(message)});
}

// A scroll goes to the window whose content box is under the pointer, not the
// one with keyboard focus (R37); it changes no grab and no hover.
void SendScroll(std::vector<Routed> &out, const WindowStack &stack,
                const Scroll &scroll, const PointF &position) {
  const auto hit = stack.At(position);
  if (hit && hit->part == Part::kContent) {
    Send(out, hit->window,
         worker::Scroll{.window = hit->window.id,
                        .source = ScrollSourceOf(scroll.source),
                        .dx = scroll.dx,
                        .dy = scroll.dy,
                        .stop = scroll.stop});
  }
}

// The pointer's motion to a window, when the window is there.
void SendMotion(std::vector<Routed> &out, const WindowStack &stack,
                const WindowKey &key, const PointF &position) {
  if (const Window *window = stack.Find(key)) {
    Send(out, key,
         PointerAt(*window, worker::PointerKind::kMotion, worker::Button::kNone,
                   position));
  }
}

// Asks for the redraw of a part of the window's frame, when it is there.
void AddRedraw(std::vector<Routed> &out, const WindowStack &stack,
               const std::optional<WindowKey> &key,
               PixelRect FrameBoxes::*part) {
  if (const Window *window = key ? stack.Find(*key) : nullptr;
      window && HasFrame(*window)) {
    out.emplace_back(Redraw{FrameGeometry(window->content).*part});
  }
}

void AddFrameRedraw(std::vector<Routed> &out, const WindowStack &stack,
                    const std::optional<WindowKey> &key) {
  if (const Window *window = key ? stack.Find(*key) : nullptr) {
    out.emplace_back(Redraw{FrameOfWindow(*window)});
  }
}

// Raises and focuses a window a press is over, telling the workers whose focus
// changed, and asks for the redraw of what changed.
void Take(const WindowKey &key, WindowStack &stack, std::vector<Routed> &out) {
  const auto &windows = stack.BottomToTop();
  const bool topmost = !windows.empty() && windows.back().key == key;
  const auto before = stack.Focused();
  stack.Focus(key);
  stack.Raise(key);
  const bool changed = before != key;
  if (changed && before) {
    Send(out, *before, worker::Focus{.window = before->id, .focused = false});
    AddRedraw(out, stack, before, &FrameBoxes::title_bar);
  }
  if (changed) {
    Send(out, key, worker::Focus{.window = key.id, .focused = true});
  }
  // A raise redraws the frame, a focus change alone the title bar.
  if (!topmost) {
    AddFrameRedraw(out, stack, key);
  } else if (changed) {
    AddRedraw(out, stack, key, &FrameBoxes::title_bar);
  }
}

// Whether a press over `over` (none over no window) is the desktop's while a
// menu is shown: one on the bar or on a menu, not the dock (R26).
bool TakesPressWithMenu(const Window *over,
                        const std::optional<WindowKey> &pop_up) {
  if (pop_up) {
    // With an app's pop-up shown, only a press on it is taken (R26).
    return over != nullptr && over->key == *pop_up;
  }
  return over != nullptr &&
         (over->kind == WindowKind::kBar || over->kind == WindowKind::kMenu);
}

// Gives each pointer message the time of the input event that made it
// (desktop R73), and it and each scroll the modifiers held (canvas-slider R6,
// R22).
void Stamp(std::vector<Routed> &out, std::uint64_t time,
           std::uint8_t modifiers) {
  for (Routed &item : out) {
    if (auto *to = std::get_if<ToWorker>(&item)) {
      if (auto *pointer = std::get_if<worker::Pointer>(&to->message)) {
        pointer->time = time;
        pointer->modifiers = modifiers;
      } else if (auto *scroll = std::get_if<worker::Scroll>(&to->message)) {
        scroll->modifiers = modifiers;
      }
    }
  }
}

}  // namespace

std::vector<Routed> InputRouter::Route(const InputEvent &event,
                                       const PointF &position,
                                       WindowStack &stack,
                                       std::uint8_t modifiers) {
  std::vector<Routed> out;
  if (const auto *press = std::get_if<KeyPress>(&event)) {
    // With no focused window a key goes to no worker (system-settings R10).
    if (const auto focused = stack.Focused()) {
      Send(out, *focused,
           worker::Key{.window = focused->id,
                       .keysym = press->keysym,
                       .text = press->text,
                       .pressed = true,
                       .repeat = false});
    }
  } else if (const auto *release = std::get_if<KeyRelease>(&event)) {
    if (const auto focused = stack.Focused()) {
      Send(out, *focused,
           worker::Key{.window = focused->id,
                       .keysym = release->keysym,
                       .text = "",
                       .pressed = false,
                       .repeat = false});
    }
  } else if (const auto *button = std::get_if<PointerButton>(&event)) {
    OnButton(*button, position, stack, out);
  } else if (const auto *scroll = std::get_if<Scroll>(&event)) {
    SendScroll(out, stack, *scroll, position);
  } else {
    OnMotion(position, stack, out);
  }
  Stamp(out, InputTime(event), modifiers);
  return out;
}

CursorShape InputRouter::CursorFor(const std::optional<Hit> &hit,
                                   protocol::worker::CursorShape worker_shape) {
  if (hit && hit->part == Part::kResize) {
    return CursorForEdge(hit->edge);
  }
  if (!hit || hit->part != Part::kContent) {
    return CursorShape::kArrow;
  }
  switch (worker_shape) {
    case protocol::worker::CursorShape::kText:
      return CursorShape::kIBeam;
    case protocol::worker::CursorShape::kPointer:
      return CursorShape::kPointer;
    case protocol::worker::CursorShape::kAcross:
      return CursorShape::kHorizontal;
    case protocol::worker::CursorShape::kArrow:
      break;
  }
  return CursorShape::kArrow;
}

CursorShape InputRouter::CursorForEdge(ResizeEdge edge) {
  switch (edge) {
    case ResizeEdge::kLeft:
    case ResizeEdge::kRight:
      return CursorShape::kHorizontal;
    case ResizeEdge::kTop:
    case ResizeEdge::kBottom:
      return CursorShape::kVertical;
    case ResizeEdge::kTopLeft:
    case ResizeEdge::kBottomRight:
      return CursorShape::kDiagonalDown;
    case ResizeEdge::kTopRight:
    case ResizeEdge::kBottomLeft:
      return CursorShape::kDiagonalUp;
    case ResizeEdge::kNone:
      break;
  }
  return CursorShape::kArrow;
}

std::optional<ResizeEdge> InputRouter::ResizeGrab() const {
  if (grab_ != Grab::kResize) {
    return std::nullopt;
  }
  return resize_edge_;
}

void InputRouter::Forget(const WindowKey &key) {
  if (grab_ != Grab::kNone && grab_ != Grab::kSwallow && grabbed_ == key) {
    grab_ = Grab::kNone;
  }
  if (inside_ == key) {
    inside_.reset();
  }
  if (hovered_ == key) {
    hovered_.reset();
  }
}

// Gives a motion to what the pointer grabbed; false when nothing is grabbed.
bool InputRouter::MotionGrabbed(const PointF &position, WindowStack &stack,
                                std::vector<Routed> &out) {
  switch (grab_) {
    case Grab::kMove:
      MoveGrabbed(position, stack, out);
      return true;
    case Grab::kWindow:
      SendMotion(out, stack, grabbed_, position);
      return true;
    case Grab::kClose:
    case Grab::kSwallow:
      return true;
    case Grab::kResize:
      ResizeGrabbed(position, stack, out);
      return true;
    case Grab::kNone:
      break;
  }
  return false;
}

void InputRouter::OnMotion(const PointF &position, WindowStack &stack,
                           std::vector<Routed> &out) {
  if (MotionGrabbed(position, stack, out)) {
    return;
  }
  const auto before = inside_;
  Cross(position, stack, out);
  const bool entered = inside_ && inside_ != before;
  if (stack.At(position) && inside_ && !entered) {
    SendMotion(out, stack, *inside_, position);
  }
}

// Moves the window a title bar's press grabbed by the whole pixels the pointer
// has moved since, keeping the rest of a move for the next motion.
void InputRouter::MoveGrabbed(const PointF &position, WindowStack &stack,
                              std::vector<Routed> &out) {
  const int dx = static_cast<int>(std::lround(position.x - last_.x));
  const int dy = static_cast<int>(std::lround(position.y - last_.y));
  const Window *window = stack.Find(grabbed_);
  if (window == nullptr || (dx == 0 && dy == 0)) {
    return;
  }
  const PixelRect before = FrameOfWindow(*window);
  stack.MoveBy(grabbed_, dx, dy);
  out.emplace_back(Redraw{before});
  AddFrameRedraw(out, stack, grabbed_);
  last_.x += dx;
  last_.y += dy;
}

// Resizes the window a press in its resize area grabbed, by the pointer's
// motion since the press, whole units at a time, and tells the model when its
// box changed.
void InputRouter::ResizeGrabbed(const PointF &position, WindowStack &stack,
                                std::vector<Routed> &out) {
  const Window *window = stack.Find(grabbed_);
  if (window == nullptr) {
    return;
  }
  const PixelRect before = window->content;
  const int dx = static_cast<int>(std::lround(position.x - resize_anchor_.x));
  const int dy = static_cast<int>(std::lround(position.y - resize_anchor_.y));
  const PixelRect after =
      stack.Resize(grabbed_, resize_edge_, resize_start_, dx, dy);
  if (after == before) {
    return;
  }
  out.emplace_back(Redraw{FrameOf(before)});
  out.emplace_back(Redraw{FrameOf(after)});
  out.emplace_back(WindowResized{grabbed_});
}

// Sends `leave` and `enter` as the pointer crosses into and out of content
// boxes, and moves the close button's hover.
void InputRouter::Cross(const PointF &position, const WindowStack &stack,
                        std::vector<Routed> &out) {
  const auto hit = stack.At(position);
  std::optional<WindowKey> now;
  std::optional<WindowKey> over_close;
  if (hit && hit->part == Part::kContent) {
    now = hit->window;
  }
  if (hit && hit->part == Part::kCloseButton) {
    over_close = hit->window;
  }
  if (now != inside_) {
    if (inside_) {
      if (const Window *old = stack.Find(*inside_)) {
        Send(out, *inside_,
             PointerAt(*old, worker::PointerKind::kLeave, worker::Button::kNone,
                       position));
      }
    }
    if (now) {
      if (const Window *entered = stack.Find(*now)) {
        Send(out, *now,
             PointerAt(*entered, worker::PointerKind::kEnter,
                       worker::Button::kNone, position));
      }
    }
    inside_ = now;
  }
  Hover(over_close, stack, out);
}

void InputRouter::Hover(const std::optional<WindowKey> &now,
                        const WindowStack &stack, std::vector<Routed> &out) {
  if (now == hovered_) {
    return;
  }
  AddRedraw(out, stack, hovered_, &FrameBoxes::close_square);
  AddRedraw(out, stack, now, &FrameBoxes::close_square);
  hovered_ = now;
}

void InputRouter::OnButton(const PointerButton &button, const PointF &position,
                           WindowStack &stack, std::vector<Routed> &out) {
  if (button.button == Button::kOther) {
    return;
  }
  if (button.pressed) {
    if (grab_ != Grab::kNone) {
      ++held_;
      if (const Window *window =
              grab_ == Grab::kWindow ? stack.Find(grabbed_) : nullptr) {
        Send(out, grabbed_,
             PointerAt(*window, worker::PointerKind::kPress,
                       ButtonOf(button.button), position));
      }
      return;
    }
    Press(button, position, stack, out);
  } else {
    Release(button, position, stack, out);
  }
}

// Starts a grab of `grab` by the window `window`'s press.
void InputRouter::BeginGrab(Grab grab, WindowKey window) {
  grab_ = grab;
  held_ = 1;
  grabbed_ = window;
}

void InputRouter::Press(const PointerButton &button, const PointF &position,
                        WindowStack &stack, std::vector<Routed> &out) {
  const auto hit = stack.At(position);
  const Window *over = hit ? stack.Find(hit->window) : nullptr;
  const std::optional<WindowKey> pop_up = stack.PopUp();
  if (stack.MenuShown() && !TakesPressWithMenu(over, pop_up)) {
    // The desktop or the pop-up's app is told, and the press and its release
    // go no further.
    out.emplace_back(Dismissed{pop_up});
    BeginGrab(Grab::kSwallow, WindowKey{});
    return;
  }
  if (over != nullptr && !HasFrame(*over)) {
    // The desktop's windows are neither raised nor focused by a press.
    PressContent(over, over->key, button, position, out);
    return;
  }
  if (!hit) {
    PressBackground(stack, out);
    return;
  }
  Take(hit->window, stack, out);
  if (hit->part == Part::kContent) {
    PressContent(stack.Find(hit->window), hit->window, button, position, out);
  } else if (button.button == Button::kLeft) {
    PressFrame(*hit, position, stack);
  }
}

// A press on a window's content: the window grabs it, and is told of it if it
// is still there.
void InputRouter::PressContent(const Window *window, WindowKey key,
                               const PointerButton &button,
                               const PointF &position,
                               std::vector<Routed> &out) {
  BeginGrab(Grab::kWindow, key);
  inside_ = key;
  if (window != nullptr) {
    Send(out, key,
         PointerAt(*window, worker::PointerKind::kPress,
                   ButtonOf(button.button), position));
  }
}

// A press on no window: the focused window loses its focus, and the press and
// its release go no further (system-settings R10).
void InputRouter::PressBackground(WindowStack &stack,
                                  std::vector<Routed> &out) {
  const auto before = stack.Focused();
  stack.Focus(std::nullopt);
  if (before) {
    Send(out, *before, worker::Focus{.window = before->id, .focused = false});
    AddRedraw(out, stack, before, &FrameBoxes::title_bar);
  }
  grab_ = Grab::kSwallow;
  held_ = 1;
}

// The left press of a window's frame: the title bar moves it, the close
// button closes it and an edge or a corner resizes it.
void InputRouter::PressFrame(const Hit &hit, const PointF &position,
                             WindowStack &stack) {
  if (hit.part == Part::kTitleBar) {
    BeginGrab(Grab::kMove, hit.window);
    last_ = position;
  } else if (hit.part == Part::kCloseButton) {
    BeginGrab(Grab::kClose, hit.window);
  } else if (hit.part == Part::kResize) {
    if (const Window *window = stack.Find(hit.window)) {
      BeginGrab(Grab::kResize, hit.window);
      resize_edge_ = hit.edge;
      resize_start_ = window->content;
      resize_anchor_ = position;
    }
  }
}

void InputRouter::Release(const PointerButton &button, const PointF &position,
                          WindowStack &stack, std::vector<Routed> &out) {
  if (held_ > 0) {
    --held_;
  }
  if (grab_ == Grab::kNone) {
    return;
  }
  EndGrab(button, position, stack, out);
  if (held_ == 0) {
    grab_ = Grab::kNone;
    Cross(position, stack, out);
  }
}

// Gives a release to what the press grabbed: the window, a move
// that ends with the left button, or the close button's click.
void InputRouter::EndGrab(const PointerButton &button, const PointF &position,
                          WindowStack &stack, std::vector<Routed> &out) {
  const bool left = button.button == Button::kLeft;
  switch (grab_) {
    case Grab::kNone:
    case Grab::kSwallow:
      break;
    case Grab::kWindow:
      ReleaseToWindow(button, position, stack, out);
      break;
    case Grab::kMove:
    case Grab::kResize:
      if (left) {
        held_ = 0;
      }
      break;
    case Grab::kClose:
      if (left) {
        ClickClose(position, stack, out);
        held_ = 0;
      }
      break;
  }
}

// Gives the release to the window the press grabbed, if it is still there.
void InputRouter::ReleaseToWindow(const PointerButton &button,
                                  const PointF &position,
                                  const WindowStack &stack,
                                  std::vector<Routed> &out) const {
  if (const Window *window = stack.Find(grabbed_)) {
    Send(out, grabbed_,
         PointerAt(*window, worker::PointerKind::kRelease,
                   ButtonOf(button.button), position));
  }
}

// Asks the window to close when the release is over its close button.
void InputRouter::ClickClose(const PointF &position, const WindowStack &stack,
                             std::vector<Routed> &out) const {
  const auto hit = stack.At(position);
  if (hit && hit->window == grabbed_ && hit->part == Part::kCloseButton) {
    Send(out, grabbed_, worker::Close{grabbed_.id});
  }
}

}  // namespace solibre::display
