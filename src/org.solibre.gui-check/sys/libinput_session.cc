#include "libinput_session.h"

#include <fcntl.h>
#include <libinput.h>
#include <libudev.h>
#include <poll.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "core/lines.h"
#include "core/values.h"
#include "sys/deadline.h"
#include "sys/output.h"

namespace solibre::gui_check {
namespace {

constexpr const char *kSeat = "seat0";
constexpr const char *kCannotStart = "cannot start libinput";

// Room for a libinput message; a longer one is cut.
constexpr std::size_t kMessageSize = 1024;

// How long libinput may be quiet before its list of devices is complete.
constexpr std::chrono::milliseconds kQuiet{300};

// Opens the devnode libinput gives, with its flags and O_CLOEXEC; gives the
// negative errno on failure (R29).
int OpenRestricted(const char *path, int flags, void * /*user_data*/) {
  // open is variadic.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const int fd = ::open(path, flags | O_CLOEXEC);
  return fd >= 0 ? fd : -errno;
}

void CloseRestricted(int fd, void * /*user_data*/) { ::close(fd); }

const libinput_interface kInterface = {.open_restricted = OpenRestricted,
                                       .close_restricted = CloseRestricted};

// Prints libinput's messages of error priority as `gui-check: libinput:
// <message>` and counts them (R29). libinput formats them, so the format is
// libinput's.
void LogHandler(libinput *context, libinput_log_priority priority,
                const char *format, va_list arguments) {
  if (priority < LIBINPUT_LOG_PRIORITY_ERROR) {
    return;
  }
  std::array<char, kMessageSize> message{};
  // The format is libinput's own, never input.
  std::vsnprintf(message.data(), message.size(), format,  // Flawfinder: ignore
                 arguments);
  PrintError(LibinputMessageLine(message.data()));
  static_cast<LibinputSession *>(libinput_get_user_data(context))->CountError();
}

bool Has(libinput_device *device, libinput_device_capability capability) {
  return libinput_device_has_capability(device, capability) != 0;
}

InputDevice Describe(libinput_device *device) {
  return {.sysname = libinput_device_get_sysname(device),
          .name = libinput_device_get_name(device),
          .keyboard = Has(device, LIBINPUT_DEVICE_CAP_KEYBOARD),
          .pointer = Has(device, LIBINPUT_DEVICE_CAP_POINTER),
          .touch = Has(device, LIBINPUT_DEVICE_CAP_TOUCH),
          .tablet_tool = Has(device, LIBINPUT_DEVICE_CAP_TABLET_TOOL),
          .tablet_pad = Has(device, LIBINPUT_DEVICE_CAP_TABLET_PAD),
          .gesture = Has(device, LIBINPUT_DEVICE_CAP_GESTURE),
          .switch_device = Has(device, LIBINPUT_DEVICE_CAP_SWITCH)};
}

InputEvent ConvertKey(libinput_event *event) {
  libinput_event_keyboard *key = libinput_event_get_keyboard_event(event);
  return KeyEvent{.key = libinput_event_keyboard_get_key(key),
                  .pressed = libinput_event_keyboard_get_key_state(key) ==
                             LIBINPUT_KEY_STATE_PRESSED};
}

// Turns one libinput event into a core value; `Nothing` for a kind the checks
// don't use.
InputEvent Convert(libinput_event *event) {
  switch (libinput_event_get_type(event)) {
    case LIBINPUT_EVENT_DEVICE_ADDED:
      return DeviceAdded{Describe(libinput_event_get_device(event))};
    case LIBINPUT_EVENT_DEVICE_REMOVED:
      return DeviceRemoved{
          libinput_device_get_name(libinput_event_get_device(event))};
    case LIBINPUT_EVENT_KEYBOARD_KEY:
      return ConvertKey(event);
    default:
      return Nothing{};
  }
}

}  // namespace

std::expected<std::unique_ptr<LibinputSession>, std::string>
LibinputSession::Open() {
  std::unique_ptr<LibinputSession> session(new LibinputSession());
  session->udev_ = udev_new();
  if (session->udev_ == nullptr) {
    return std::unexpected(kCannotStart);
  }
  session->context_ =
      libinput_udev_create_context(&kInterface, session.get(), session->udev_);
  if (session->context_ == nullptr) {
    return std::unexpected(kCannotStart);
  }
  libinput_log_set_handler(session->context_, LogHandler);
  libinput_log_set_priority(session->context_, LIBINPUT_LOG_PRIORITY_ERROR);
  if (libinput_udev_assign_seat(session->context_, kSeat) != 0) {
    return std::unexpected(kCannotStart);
  }
  return session;
}

LibinputSession::~LibinputSession() {
  if (context_ != nullptr) {
    libinput_unref(context_);
  }
  if (udev_ != nullptr) {
    udev_unref(udev_);
  }
}

InputEvent LibinputSession::Next(Deadline deadline) {
  while (true) {
    libinput_dispatch(context_);
    if (libinput_event *event = libinput_get_event(context_)) {
      const InputEvent converted = Convert(event);
      libinput_event_destroy(event);
      if (!std::holds_alternative<Nothing>(converted)) {
        return converted;
      }
      continue;
    }
    pollfd waiting{
        .fd = libinput_get_fd(context_), .events = POLLIN, .revents = 0};
    const int ready = ::poll(&waiting, 1, deadline.RemainingMs());
    if (ready < 0 && errno == EINTR) {
      continue;
    }
    if (ready <= 0) {
      return Nothing{};
    }
  }
}

std::vector<InputDevice> LibinputSession::InitialDevices() {
  std::vector<InputDevice> devices;
  while (true) {
    const InputEvent event = Next(Deadline::In(kQuiet));
    const auto *added = std::get_if<DeviceAdded>(&event);
    if (added == nullptr) {
      break;
    }
    devices.push_back(added->device);
  }
  SortByEventNumber(devices);
  return devices;
}

}  // namespace solibre::gui_check
