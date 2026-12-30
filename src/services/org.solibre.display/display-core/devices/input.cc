// libinput's events as the session's.
#include "devices/input.h"

#include <libinput.h>
#include <libudev.h>
#include <linux/input-event-codes.h>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/input_events.h"
#include "core/scroll_input.h"
#include "devices/keymap.h"
#include "sys/device_client.h"

namespace solibre::display {

namespace {

constexpr const char *kSeat = "seat0";
// The range libinput maps an absolute axis to, so that the core divides it
// back to 0 to 1.
constexpr std::uint32_t kAbsoluteRange = 65536;

struct UdevDeleter {
  void operator()(udev *context) const { udev_unref(context); }
};
struct LibinputDeleter {
  void operator()(libinput *input) const { libinput_unref(input); }
};
struct EventDeleter {
  void operator()(libinput_event *event) const {
    libinput_event_destroy(event);
  }
};

// libinput gives the callbacks a `void *`, which is the device client.
int OpenRestricted(const char *path, int flags, void *user_data) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
  auto *client = static_cast<DeviceClient *>(user_data);
  const auto fd = client->OpenRestricted(path, flags);
  return fd ? *fd : -fd.error();
}

void CloseRestricted(int fd, void *user_data) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
  static_cast<DeviceClient *>(user_data)->CloseRestricted(fd);
}

const libinput_interface kInterface = {.open_restricted = OpenRestricted,
                                       .close_restricted = CloseRestricted};

}  // namespace

struct Input::Impl {
  Keymap *keymap = nullptr;
  // The context comes first, so that it goes after libinput, which uses it.
  std::unique_ptr<udev, UdevDeleter> context;
  std::unique_ptr<libinput, LibinputDeleter> input;
};

Input::Input(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Input::~Input() = default;

std::expected<std::unique_ptr<Input>, std::string> Input::Open(
    DeviceClient &client, Keymap &keymap) {
  auto impl = std::make_unique<Impl>();
  impl->keymap = &keymap;
  impl->context.reset(udev_new());
  if (!impl->context) {
    return std::unexpected("udev_new failed");
  }
  impl->input.reset(
      libinput_udev_create_context(&kInterface, &client, impl->context.get()));
  if (!impl->input) {
    return std::unexpected("cannot start libinput");
  }
  if (libinput_udev_assign_seat(impl->input.get(), kSeat) != 0) {
    return std::unexpected("cannot assign libinput to seat0");
  }
  return std::unique_ptr<Input>(new Input(std::move(impl)));
}

std::expected<void, std::string> Input::Reopen() {
  libinput_suspend(impl_->input.get());
  if (libinput_resume(impl_->input.get()) != 0) {
    return std::unexpected("cannot resume libinput");
  }
  return {};
}

int Input::Fd() const { return libinput_get_fd(impl_->input.get()); }

namespace {

// The core's button for a Linux button code.
Button ButtonOf(std::uint32_t code) {
  switch (code) {
    case BTN_LEFT:
      return Button::kLeft;
    case BTN_RIGHT:
      return Button::kRight;
    case BTN_MIDDLE:
      return Button::kMiddle;
    default:
      return Button::kOther;
  }
}

// The amount of one scroll axis, 0 when the event has none on it: its v120
// value for a wheel, its value for the other sources.
double AxisAmount(libinput_event_pointer *pointer, libinput_pointer_axis axis,
                  bool v120) {
  if (libinput_event_pointer_has_axis(pointer, axis) == 0) {
    return 0;
  }
  return v120 ? libinput_event_pointer_get_scroll_value_v120(pointer, axis)
              : libinput_event_pointer_get_scroll_value(pointer, axis);
}

// A scroll event of `source`, each axis as libinput gives it (R37).
InputEvent ScrollOf(libinput_event *event, ScrollSource source) {
  libinput_event_pointer *pointer = libinput_event_get_pointer_event(event);
  const bool wheel = source == ScrollSource::kWheel;
  const double dx =
      AxisAmount(pointer, LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL, wheel);
  const double dy =
      AxisAmount(pointer, LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL, wheel);
  return wheel ? WheelScroll(dx, dy) : PointScroll(source, dx, dy);
}

// The session's event for one libinput event, or nothing for a kind it
// doesn't use.
std::optional<InputEvent> Translate(libinput_event *event, Keymap &keymap) {
  switch (libinput_event_get_type(event)) {
    case LIBINPUT_EVENT_KEYBOARD_KEY: {
      libinput_event_keyboard *key = libinput_event_get_keyboard_event(event);
      const bool pressed = libinput_event_keyboard_get_key_state(key) ==
                           LIBINPUT_KEY_STATE_PRESSED;
      return keymap.Key(libinput_event_keyboard_get_key(key), pressed);
    }
    case LIBINPUT_EVENT_POINTER_MOTION: {
      libinput_event_pointer *pointer = libinput_event_get_pointer_event(event);
      return InputEvent(PointerMotion{
          .dx = libinput_event_pointer_get_dx(pointer),
          .dy = libinput_event_pointer_get_dy(pointer),
          .time_us = libinput_event_pointer_get_time_usec(pointer)});
    }
    case LIBINPUT_EVENT_POINTER_MOTION_ABSOLUTE: {
      libinput_event_pointer *pointer = libinput_event_get_pointer_event(event);
      const double range = kAbsoluteRange;
      return InputEvent(PointerAbsolute{
          .x = libinput_event_pointer_get_absolute_x_transformed(
                   pointer, kAbsoluteRange) /
               range,
          .y = libinput_event_pointer_get_absolute_y_transformed(
                   pointer, kAbsoluteRange) /
               range,
          .time_us = libinput_event_pointer_get_time_usec(pointer)});
    }
    case LIBINPUT_EVENT_POINTER_BUTTON: {
      libinput_event_pointer *pointer = libinput_event_get_pointer_event(event);
      return InputEvent(PointerButton{
          .button = ButtonOf(libinput_event_pointer_get_button(pointer)),
          .pressed = libinput_event_pointer_get_button_state(pointer) ==
                     LIBINPUT_BUTTON_STATE_PRESSED,
          .time_us = libinput_event_pointer_get_time_usec(pointer)});
    }
    case LIBINPUT_EVENT_POINTER_SCROLL_WHEEL:
      return ScrollOf(event, ScrollSource::kWheel);
    case LIBINPUT_EVENT_POINTER_SCROLL_FINGER:
      return ScrollOf(event, ScrollSource::kFinger);
    case LIBINPUT_EVENT_POINTER_SCROLL_CONTINUOUS:
      return ScrollOf(event, ScrollSource::kContinuous);
    default:
      return std::nullopt;
  }
}

}  // namespace

std::expected<std::vector<InputEvent>, int> Input::Read() {
  const int error = libinput_dispatch(impl_->input.get());
  if (error < 0) {
    return std::unexpected(-error);
  }
  std::vector<InputEvent> events;
  while (true) {
    const std::unique_ptr<libinput_event, EventDeleter> event(
        libinput_get_event(impl_->input.get()));
    if (!event) {
      break;
    }
    if (auto translated = Translate(event.get(), *impl_->keymap)) {
      events.push_back(std::move(*translated));
    }
  }
  return events;
}

}  // namespace solibre::display
