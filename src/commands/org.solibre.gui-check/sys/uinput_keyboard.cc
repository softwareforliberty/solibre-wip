// The test keyboard, made through the uinput node.
#include "uinput_keyboard.h"

#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <utility>

#include <solibre/paths.h>

#include "core/checks.h"
#include "sys/errno_text.h"

namespace solibre::gui_check {
namespace {

// The kernel names the node `uinput`; the folder is the hierarchy's.
constexpr const char *kUinputName = "uinput";
constexpr unsigned kLastKey = 31;

static_assert(kTestKeyboardName.size() < UINPUT_MAX_NAME_SIZE);

// ioctl is variadic, so each form the keyboard needs is wrapped once.
bool Ioctl(int fd, int request) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::ioctl(fd, request) == 0;
}

bool Ioctl(int fd, int request, unsigned value) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::ioctl(fd, request, value) == 0;
}

bool Ioctl(int fd, int request, const uinput_setup &setup) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::ioctl(fd, request, &setup) == 0;
}

}  // namespace

std::expected<std::unique_ptr<UinputKeyboard>, std::string>
UinputKeyboard::Create() {
  const std::string node =
      std::string(SOLIBRE_PATH_VIRTUAL_DEVICES) + '/' + kUinputName;
  // open is variadic.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const int fd = ::open(node.c_str(), O_WRONLY | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0) {
    return std::unexpected(DescribeErrno("cannot open uinput"));
  }
  // The keyboard owns the descriptor from here, and closes it on any failure.
  auto keyboard = std::make_unique<UinputKeyboard>(Passkey{}, fd);
  bool ok = Ioctl(fd, UI_SET_EVBIT, EV_KEY);
  for (unsigned key = 1; ok && key <= kLastKey; ++key) {
    ok = Ioctl(fd, UI_SET_KEYBIT, key);
  }
  uinput_setup setup{};
  setup.id.bustype = BUS_VIRTUAL;
  std::ranges::copy(kTestKeyboardName, std::begin(setup.name));
  ok = ok && Ioctl(fd, UI_DEV_SETUP, setup) && Ioctl(fd, UI_DEV_CREATE);
  if (!ok) {
    return std::unexpected(DescribeErrno("cannot create the test keyboard"));
  }
  return keyboard;
}

bool UinputKeyboard::Write(std::uint16_t type, std::uint16_t code,
                           std::int32_t value) const {
  const input_event event{
      .time = {}, .type = type, .code = code, .value = value};
  const auto written = ::write(fd_, &event, sizeof(event));
  return std::cmp_equal(written, sizeof(event));
}

bool UinputKeyboard::Tap(std::uint32_t key) {
  const auto code = static_cast<std::uint16_t>(key);
  return Write(EV_KEY, code, 1) && Write(EV_SYN, SYN_REPORT, 0) &&
         Write(EV_KEY, code, 0) && Write(EV_SYN, SYN_REPORT, 0);
}

UinputKeyboard::~UinputKeyboard() {
  static_cast<void>(Ioctl(fd_, UI_DEV_DESTROY));
  ::close(fd_);
}

}  // namespace solibre::gui_check
