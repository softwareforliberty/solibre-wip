// Covers: scene-workers R1, R4, R5, R6, R7, R64; seat-helper-split R26, R27;
// toolkit-demo R8; desktop R22, R27, R28, R33, R34, R39
//
// The shipped interfaces' codecs: every message of each over a real
// socket pair, each interface's limits, its descriptor counts and senders, a
// packet that was truncated or came with stray control data, `no common
// version`, and that each `Out` struct encodes as the message it was decoded
// from. With WRITE_SEEDS=<folder> the test also writes one real message per id
// for each decoder, as the fuzzers' seed corpora.
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "kit/unique_fd.h"
#include "packet_ends.h"
#include "protocol/app.h"
#include "protocol/devices.h"
#include "protocol/processes.h"
#include "protocol/worker.h"
#include "shared/transport.h"

// The values below are test data: the limits of the schemas, byte counts and
// the socket constants.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

namespace devices = solibre::display::protocol::devices;
namespace processes = solibre::display::protocol::processes;
namespace worker = solibre::display::protocol::worker;
namespace app = solibre::display::protocol::app;
using solibre::display::Incoming;
using solibre::display::Outgoing;
using solibre::display::Send;
using solibre::display::testing::MakePacketEnds;
using solibre::display::testing::PacketEnds;
using solibre::display::testing::TakePacket;
using solibre::kit::UniqueFd;
using Bytes = std::vector<std::byte>;

// A check that takes no branch of its own, so a table of limits stays one
// simple function: the line and the text are those of the call.
void Expect(bool holds, int line, const char *text) {
  if (!holds) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg,modernize-use-std-print)
    std::printf("%s:%d: check failed: %s\n", __FILE__, line, text);
    ++check_failures;
  }
}
// NOLINTNEXTLINE(cppcoreguidelines-macro-usage)
#define EXPECT(...) Expect((__VA_ARGS__), __LINE__, #__VA_ARGS__)

constexpr std::uint32_t kIdMax = 2147483647U;

// The least width and height a window may have.
constexpr std::uint32_t kSmallestWindow = 64;

// Descriptors that stay open while packets that name them are in flight.
class Descriptors {
 public:
  int Next() {
    std::array<int, 2> ends{};
    CHECK(::pipe(ends.data()) == 0);
    held_.emplace_back(ends[0]);
    held_.emplace_back(ends[1]);
    return ends[0];
  }

 private:
  std::vector<UniqueFd> held_;
};

// One message: its id, which side sends it (0 or 1, in the schema's order),
// and its encoding.
struct Sample {
  std::uint8_t id = 0;
  int side = 0;
  Outgoing wire;
};

template <typename M>
Sample Make(int side, const M &message) {
  auto encoded = Encode(message);
  CHECK(encoded.has_value());
  Sample sample;
  sample.side = side;
  if (encoded.has_value()) {
    sample.id = static_cast<std::uint8_t>(encoded->bytes[0]);
    sample.wire = std::move(*encoded);
  }
  return sample;
}

std::string Text(std::size_t size) {
  std::string text(size, 'a');
  return text;
}

Incoming Copy(const Outgoing &wire, Descriptors *descriptors) {
  Incoming incoming;
  incoming.bytes = wire.bytes;
  for (std::size_t i = 0; i < wire.fds.size(); ++i) {
    incoming.fds.emplace_back(::dup(descriptors->Next()));
  }
  return incoming;
}

// Encodes a decoded message again, borrowing its descriptors when it has any.
template <typename M>
Outgoing Again(const M &message) {
  if constexpr (requires { Borrow(message); }) {
    auto encoded = Encode(Borrow(message));
    CHECK(encoded.has_value());
    return encoded.has_value() ? std::move(*encoded) : Outgoing{};
  } else {
    auto encoded = Encode(message);
    CHECK(encoded.has_value());
    return encoded.has_value() ? std::move(*encoded) : Outgoing{};
  }
}

template <typename Decoded>
std::optional<Outgoing> Reencode(const Decoded &decoded) {
  EXPECT(decoded.has_value());
  if (!decoded.has_value()) {
    return std::nullopt;
  }
  return std::visit([](const auto &message) { return Again(message); },
                    *decoded);
}

// Whether the encoder allows the message (R7). One it allows must also be
// accepted by the side that receives it, and decode to a message that encodes
// as the same bytes (R4): so every limit that holds at its edge is held by
// the decoder too.
template <typename T, typename M>
bool Allowed(const M &message) {
  const auto encoded = Encode(message);
  if (!encoded.has_value()) {
    return false;
  }
  Descriptors fds;
  const auto first = T::DecodeFirst(Copy(*encoded, &fds));
  const auto second = T::DecodeSecond(Copy(*encoded, &fds));
  EXPECT(first.has_value() || second.has_value());
  const std::optional<Outgoing> again =
      first.has_value() ? Reencode(first) : Reencode(second);
  EXPECT(again.has_value() && again->bytes == encoded->bytes);
  return true;
}

// The packet of a message that has one text field, holding `text`. The
// encoder refuses a text that is no UTF-8, so the packet is made with a text of
// `Z`s as long, which is then put over with `text`.
template <typename Make>
Outgoing WithText(const Make &make, std::string_view text) {
  const std::string stand_in(text.size(), 'Z');
  auto encoded = make(stand_in);
  CHECK(encoded.has_value());
  Outgoing wire = encoded.has_value() ? std::move(*encoded) : Outgoing{};
  const auto at =
      std::search(wire.bytes.begin(), wire.bytes.end(), stand_in.begin(),
                  stand_in.end(), [](std::byte byte, char letter) {
                    return static_cast<char>(byte) == letter;
                  });
  CHECK(at != wire.bytes.end());
  if (at != wire.bytes.end()) {
    std::ranges::transform(
        text, at, [](char letter) { return static_cast<std::byte>(letter); });
  }
  return wire;
}

// Whether the receiving side takes the packet as a message.
template <typename T>
bool Decodes(const Outgoing &wire) {
  Descriptors fds;
  return T::DecodeFirst(Copy(wire, &fds)).has_value() ||
         T::DecodeSecond(Copy(wire, &fds)).has_value();
}

// The two sides of a helper's interface: its core and the helper.
struct CoreAndHelper {
  static const char *Side(int side) { return side == 0 ? "core" : "helper"; }
};

// ------------------------------------------------------------ devices

struct Devices : CoreAndHelper {
  static constexpr const char *kName = "devices";
  using Hello = devices::Hello;
  static constexpr std::size_t kMaxSize = devices::kMaxSize;
  static constexpr int kVersion = 1;
  static auto DecodeFirst(Incoming &&incoming) {
    return devices::DecodeFromCore(std::move(incoming));
  }
  static auto DecodeSecond(Incoming &&incoming) {
    return devices::DecodeFromHelper(std::move(incoming));
  }
  static std::optional<std::uint16_t> Agree(const Hello &hello) {
    return devices::Agree(hello);
  }
  static std::vector<Sample> Samples(Descriptors *fds) {
    std::vector<Sample> all;
    all.push_back(Make(0, devices::Hello{.min_version = 1, .max_version = 1}));
    all.push_back(Make(0, devices::Open{.flags = 0x80002U, .path = "/a/b"}));
    all.push_back(Make(0, devices::Close{0x7000007U}));
    all.push_back(Make(1, devices::Hello{.min_version = 1, .max_version = 1}));
    all.push_back(Make(1, devices::Reply{.status = devices::ReplyStatus::kError,
                                         .value = 0x10000D}));
    all.push_back(Make(1, devices::OpenedOut{.handle = 0x7000007U,
                                             .descriptor = fds->Next()}));
    all.push_back(Make(1, devices::Stopping{}));
    return all;
  }
};

// Each interface speaks one version, with a limit of 512 bytes to a packet,
// but for the app's, which speaks version 3 with 16,384 (toolkit-demo R8).
void TestInterfaceVersionsAndSizes() {
  EXPECT(devices::kMinVersion == 1 && devices::kMaxVersion == 1);
  EXPECT(devices::kMaxSize == 512);
  EXPECT(processes::kMinVersion == 3 && processes::kMaxVersion == 3);
  EXPECT(processes::kMaxSize == 1024);
  EXPECT(worker::kMinVersion == 13 && worker::kMaxVersion == 13);
  EXPECT(app::kMinVersion == 14 && app::kMaxVersion == 14);
  EXPECT(app::kMaxSize == 16384);
}

void TestDevicesLimits() {
  devices::Open open{.flags = 0, .path = "x"};
  EXPECT(Allowed<Devices>(open));
  open.path = Text(255);
  EXPECT(Allowed<Devices>(open));
  open.path = Text(256);
  EXPECT(!Allowed<Devices>(open));
  open.path.clear();
  EXPECT(!Allowed<Devices>(open));
  EXPECT(Allowed<Devices>(devices::Stopping{}));
  EXPECT(Allowed<Devices>(devices::Close{0}));
}

void TestDevicesDescriptorIsRequired() {
  Descriptors fds;

  EXPECT(Allowed<Devices>(devices::OpenedOut{1, fds.Next()}));
  EXPECT(!Allowed<Devices>(devices::OpenedOut{1, -1}));
}

// ----------------------------------------------------------- processes

struct Processes : CoreAndHelper {
  static constexpr const char *kName = "processes";
  using Hello = processes::Hello;
  static constexpr std::size_t kMaxSize = processes::kMaxSize;
  static constexpr int kVersion = 3;
  static auto DecodeFirst(Incoming &&incoming) {
    return processes::DecodeFromCore(std::move(incoming));
  }
  static auto DecodeSecond(Incoming &&incoming) {
    return processes::DecodeFromHelper(std::move(incoming));
  }
  static std::optional<std::uint16_t> Agree(const Hello &hello) {
    return processes::Agree(hello);
  }
  static std::vector<Sample> Samples(Descriptors *fds) {
    std::vector<Sample> all;
    all.push_back(
        Make(0, processes::Hello{.min_version = 3, .max_version = 3}));
    all.push_back(Make(0, processes::Claim{.workers = {{4321}, {55}},
                                           .apps = {{77}, {2147483647}},
                                           .desktop = {{88}}}));
    all.push_back(Make(0, processes::StartWorkerOut{.app = fds->Next(),
                                                    .channel = fds->Next()}));
    all.push_back(Make(0, processes::StartTestClient{"Solibre"}));
    all.push_back(Make(
        0, processes::StartBundleOut{.root = processes::BundleRoot::kMachine,
                                     .folder = "one.app",
                                     .entry = "run",
                                     .app = fds->Next()}));
    all.push_back(Make(0, processes::StartDesktopOut{fds->Next()}));
    all.push_back(Make(0, processes::Signal{.pid = 4321, .signal = 15}));
    all.push_back(
        Make(1, processes::Hello{.min_version = 3, .max_version = 3}));
    all.push_back(
        Make(1, processes::Reply{.status = processes::ReplyStatus::kError,
                                 .value = 0x10000D}));
    all.push_back(Make(
        1, processes::Ended{
               .pid = 4321, .how = processes::EndedHow::kGone, .value = 0}));
    all.push_back(Make(1, processes::Stopping{}));
    return all;
  }
};

// A claim of the workers' and apps' lists of `count` processes each, every
// pid `pid`.
processes::Claim ClaimOf(std::size_t count, std::int32_t pid) {
  const std::vector<processes::Process> list(count, processes::Process{pid});
  return processes::Claim{.workers = list, .apps = list, .desktop = {}};
}

void TestProcessesLimits() {
  EXPECT(Allowed<Processes>(processes::Claim{}));
  EXPECT(Allowed<Processes>(ClaimOf(1, 1)));
  EXPECT(Allowed<Processes>(ClaimOf(16, 2147483647)));
  EXPECT(!Allowed<Processes>(ClaimOf(18, 5)));
  EXPECT(!Allowed<Processes>(ClaimOf(1, 0)));
  EXPECT(!Allowed<Processes>(ClaimOf(1, -1)));
  // The lists' limits are 17 workers, 16 apps and 1 desktop (desktop Limits),
  // each over its limit with the others within theirs.
  processes::Claim workers = ClaimOf(16, 5);
  workers.workers.push_back(processes::Process{6});
  EXPECT(Allowed<Processes>(workers));
  workers.workers.push_back(processes::Process{7});
  EXPECT(!Allowed<Processes>(workers));
  processes::Claim long_apps = ClaimOf(16, 5);
  long_apps.apps.push_back(processes::Process{6});
  EXPECT(!Allowed<Processes>(long_apps));
  processes::Claim desktop = ClaimOf(1, 5);
  desktop.desktop.push_back(processes::Process{6});
  EXPECT(Allowed<Processes>(desktop));
  desktop.desktop.push_back(processes::Process{7});
  EXPECT(!Allowed<Processes>(desktop));
  desktop.desktop = {processes::Process{0}};
  EXPECT(!Allowed<Processes>(desktop));
  processes::Claim zero_app = ClaimOf(2, 5);
  zero_app.apps.back().pid = 0;
  EXPECT(!Allowed<Processes>(zero_app));
  processes::StartTestClient start{Text(64)};
  EXPECT(Allowed<Processes>(start));
  start.title = Text(65);
  EXPECT(!Allowed<Processes>(start));
  // The test client's title is one byte or more (desktop R12).
  start.title.clear();
  EXPECT(!Allowed<Processes>(start));
  // A bundle's folder and entry are 1 to 255 bytes (desktop R10).
  Descriptors fds;
  EXPECT(Allowed<Processes>(processes::StartDesktopOut{fds.Next()}));
  EXPECT(!Allowed<Processes>(processes::StartDesktopOut{-1}));
  const auto bundle = [&fds](std::string folder, std::string entry) {
    return processes::StartBundleOut{.root = processes::BundleRoot::kEdition,
                                     .folder = std::move(folder),
                                     .entry = std::move(entry),
                                     .app = fds.Next()};
  };
  EXPECT(Allowed<Processes>(bundle(Text(255), Text(255))));
  EXPECT(!Allowed<Processes>(bundle(Text(256), "run")));
  EXPECT(!Allowed<Processes>(bundle("one.app", Text(256))));
  EXPECT(!Allowed<Processes>(bundle("", "run")));
  EXPECT(!Allowed<Processes>(bundle("one.app", "")));
  EXPECT(Allowed<Processes>(processes::Signal{1, 1}));
  EXPECT(Allowed<Processes>(processes::Signal{2147483647, 64}));
  EXPECT(!Allowed<Processes>(processes::Signal{0, 15}));
  EXPECT(!Allowed<Processes>(processes::Signal{-1, 15}));
  EXPECT(!Allowed<Processes>(processes::Signal{5, 0}));
  EXPECT(!Allowed<Processes>(processes::Signal{5, 65}));
  EXPECT(
      Allowed<Processes>(processes::Ended{1, processes::EndedHow::kExited, 0}));
  EXPECT(
      Allowed<Processes>(processes::Ended{1, processes::EndedHow::kGone, 0}));
  EXPECT(
      !Allowed<Processes>(processes::Ended{0, processes::EndedHow::kGone, 0}));
  EXPECT(Allowed<Processes>(processes::Stopping{}));
}

void TestProcessesDescriptorsAreRequired() {
  Descriptors fds;

  EXPECT(Allowed<Processes>(processes::StartWorkerOut{fds.Next(), fds.Next()}));
  EXPECT(!Allowed<Processes>(processes::StartWorkerOut{-1, fds.Next()}));
  EXPECT(!Allowed<Processes>(processes::StartWorkerOut{fds.Next(), -1}));
}

// ------------------------------------------------------------- worker

// The About values of either interface, every field at its longest.
template <typename Values>
Values SampleAboutOf() {
  Values about;
  about.name = Text(64);
  about.id = Text(128);
  about.icon = Text(255);
  about.version = Text(32);
  about.build = Text(32);
  about.developer = Text(64);
  about.summary = Text(255);
  about.copyright = Text(128);
  about.website = Text(255);
  about.support = Text(255);
  about.issues = Text(255);
  about.license = Text(64);
  about.credits = Text(512);
  return about;
}

worker::AboutValues SampleWorkerAbout() {
  return SampleAboutOf<worker::AboutValues>();
}

// The one item of either interface's sample batch of menu items: the largest
// id, opening a submenu.
template <typename Item>
Item SampleMenuItem() {
  return {.item = 2147483647,
          .title = "More",
          .enabled = true,
          .shortcut = "",
          .checkable = false,
          .checked = false,
          .submenu = true};
}

// `message` once `change` has been made to it: a later version's sample made
// from an earlier one.
template <typename Message, typename Change>
Message With(Message message, const Change &change) {
  change(message);
  return message;
}

struct Worker {
  static constexpr const char *kName = "worker";
  using Hello = worker::Hello;
  static constexpr std::size_t kMaxSize = worker::kMaxSize;
  static constexpr int kVersion = 13;
  static auto DecodeFirst(Incoming &&incoming) {
    return worker::DecodeFromCore(std::move(incoming));
  }
  static auto DecodeSecond(Incoming &&incoming) {
    return worker::DecodeFromWorker(std::move(incoming));
  }
  static std::optional<std::uint16_t> Agree(const Hello &hello) {
    return worker::Agree(hello);
  }
  static const char *Side(int side) { return side == 0 ? "core" : "worker"; }

  static std::vector<Sample> Samples(Descriptors *fds) {
    using worker::Button;
    using worker::PointerKind;
    using worker::ThemeVariant;
    std::vector<Sample> all;
    all.push_back(Make(0, worker::Hello{.min_version = 8, .max_version = 8}));
    all.push_back(Make(
        0,
        worker::Start{.session = 0xFFFFFFF3U, .desktop = false, .bundle = ""}));
    all.push_back(
        Make(0, worker::Start{.session = 0xFFFFFFF3U,
                              .desktop = true,
                              .bundle = "/bundles/org.solibre.files"}));
    all.push_back(
        Make(0, worker::Start{.session = 0xFFFFFFF3U,
                              .desktop = false,
                              .bundle = "/bundles/org.solibre.text-editor",
                              .opening = true}));
    all.push_back(
        Make(0, worker::Start{.session = 0xFFFFFFF3U,
                              .desktop = false,
                              .bundle = "/bundles/org.solibre.system-settings",
                              .opening = false,
                              .theme = true}));
    all.push_back(Make(0, worker::Open{"/users/user/downloads/notes.txt"}));
    all.push_back(Make(0, worker::Screen{.width = 1920, .height = 1080}));
    all.push_back(
        Make(0, worker::ThemeOut{.text = {.fd = fds->Next(), .bytes = 40000},
                                 .variant = ThemeVariant::kDark,
                                 .scale = 512,
                                 .fonts = 2}));
    all.push_back(Make(0, worker::FontOut{fds->Next()}));
    all.push_back(Make(0, worker::Variant{.variant = ThemeVariant::kLight}));
    all.push_back(Make(
        0, worker::Variant{.variant = ThemeVariant::kDark, .requested = true}));
    all.push_back(Make(0, worker::Pointer{.window = 1,
                                          .kind = PointerKind::kPress,
                                          .button = Button::kLeft,
                                          .x = -256,
                                          .y = 512,
                                          .time = 0x1122334455667788ULL,
                                          .modifiers = 5}));
    all.push_back(Make(0, worker::Key{.window = 2,
                                      .keysym = 0x1000041,
                                      .text = "\xC3\xA9",
                                      .pressed = true,
                                      .repeat = false}));
    all.push_back(Make(0, worker::Key{.window = 2,
                                      .keysym = 0x1000041,
                                      .text = "\xC3\xA9",
                                      .pressed = true,
                                      .repeat = true}));
    all.push_back(
        Make(0, worker::Scroll{.window = 2,
                               .source = worker::ScrollSource::kFinger,
                               .dx = -2147483647 - 1,
                               .dy = 2147483647,
                               .stop = true,
                               .modifiers = 2}));
    all.push_back(Make(0, worker::Focus{.window = 2, .focused = true}));
    all.push_back(
        Make(0, worker::Resize{.window = 2, .width = 4096, .height = 64}));
    all.push_back(Make(0, worker::Close{2}));
    all.push_back(Make(0, worker::Sync{0xDEADBEEFU}));
    all.push_back(Make(0, worker::Release{0x7FFFFF04U}));
    all.push_back(Make(0, worker::Quit{}));
    all.push_back(Make(0, worker::Reopen{}));
    all.push_back(Make(0, worker::Settings{}));
    all.push_back(Make(0, worker::Picked{2147483647}));
    all.push_back(
        Make(0, worker::FoundApp{.app = 15,
                                 .count = 16,
                                 .id = "org.solibre.files",
                                 .name = "Files",
                                 .bundle = "/bundles/org.solibre.files",
                                 .icon = "icons/files"}));
    all.push_back(Make(
        0, worker::AppState{
               .app = 15, .state = worker::RunState::kRunning, .windows = 8}));
    all.push_back(Make(0, worker::FocusedApp{.app = -1, .settings = true}));
    all.push_back(
        Make(0, worker::FocusedMenu{.menu = 7, .title = "File", .count = 2}));
    all.push_back(Make(0, worker::FocusedMenusEnd{}));
    all.push_back(Make(0, worker::FocusedMenuItems{
                              .target = 7,
                              .list = 2147483647,
                              .count = 10000,
                              .items = {SampleMenuItem<worker::MenuItem>()}}));
    all.push_back(
        Make(0, worker::FocusedMenuItemsEnd{.target = 7, .list = 2147483647}));
    all.push_back(Make(0, worker::SendMenus{}));
    all.push_back(Make(0, worker::Dismiss{}));
    // Version 7 (toolkit-parts R14).
    all.push_back(Make(0, worker::Start{.session = 0xFFFFFFF3U,
                                        .desktop = false,
                                        .bundle = "/bundles/x",
                                        .opening = false,
                                        .theme = false,
                                        .about = SampleWorkerAbout()}));
    all.push_back(Make(0, worker::About{}));
    // Version 12 (steadier-speed-checks R21).
    all.push_back(Make(0, worker::Settle{}));
    all.push_back(Make(1, worker::Hello{.min_version = 8, .max_version = 8}));
    all.push_back(Make(1, worker::Synced{0xDEADBEEFU}));
    all.push_back(Make(1, worker::Window{.window = 0x7FFFFF02U,
                                         .title = "Title",
                                         .width = 320,
                                         .height = 200,
                                         .min_width = 100,
                                         .min_height = 80,
                                         .resizable = true}));
    all.push_back(Make(1, worker::Window{.window = 3,
                                         .title = "",
                                         .width = 1,
                                         .height = 1,
                                         .min_width = 64,
                                         .min_height = 64,
                                         .resizable = false,
                                         .kind = worker::WindowKind::kMenu,
                                         .x = 8192,
                                         .y = 8192}));
    all.push_back(Make(1, worker::Window{.window = 4,
                                         .title = "Inspector",
                                         .width = 240,
                                         .height = 200,
                                         .min_width = 64,
                                         .min_height = 64,
                                         .resizable = true,
                                         .kind = worker::WindowKind::kPanel,
                                         .x = 0,
                                         .y = 0,
                                         .buttons = 3,
                                         .owner = 2}));
    all.push_back(Make(1, worker::Window{.window = 5,
                                         .title = "",
                                         .width = 160,
                                         .height = 56,
                                         .min_width = 64,
                                         .min_height = 64,
                                         .resizable = false,
                                         .kind = worker::WindowKind::kPopUp,
                                         .x = 8192,
                                         .y = 8192,
                                         .buttons = 1,
                                         .owner = 2147483647}));
    all.push_back(Make(
        1,
        worker::Cursor{.window = 2, .shape = worker::CursorShape::kPointer}));
    all.push_back(Make(1, worker::OpenAbout{15}));
    all.push_back(Make(1, worker::WindowGone{2}));
    all.push_back(
        Make(1, worker::BufferOut{.window = 2,
                                  .buffer = 0x7FFFFF04U,
                                  .pixels = {.fd = fds->Next(), .bytes = 4096},
                                  .width = 32,
                                  .height = 32,
                                  .stride = 128}));
    all.push_back(
        Make(1, worker::Frame{.window = 2,
                              .buffer = 0x7FFFFF04U,
                              .damage = {worker::Rect{
                                  .x = 0, .y = 0, .width = 32, .height = 32}},
                              .draw_time = 1234}));
    all.push_back(
        Make(1, worker::Resized{.window = 2, .width = 64, .height = 4096}));
    all.push_back(Make(
        1, worker::Cursor{.window = 2, .shape = worker::CursorShape::kText}));
    all.push_back(Make(1, worker::AppGone{}));
    all.push_back(Make(1, worker::NotResponding{}));
    all.push_back(Make(1, worker::Responding{}));
    all.push_back(Make(1, worker::MenusBegin{}));
    all.push_back(
        Make(1, worker::Menu{.menu = 7, .title = "File", .count = 2}));
    all.push_back(Make(
        1, worker::MenuItems{.target = 7,
                             .list = 2147483647,
                             .count = 10000,
                             .items = {SampleMenuItem<worker::MenuItem>()}}));
    all.push_back(Make(1, worker::MenuItemsEnd{.target = 7, .list = 0}));
    all.push_back(Make(1, worker::MenusEnd{.settings = true, .count = 8}));
    all.push_back(Make(1, worker::MenusDropped{}));
    all.push_back(Make(1, worker::Activate{15}));
    all.push_back(Make(1, worker::QuitApp{0}));
    all.push_back(Make(1, worker::OpenSettings{7}));
    all.push_back(Make(1, worker::Pick{.app = 15, .item = 2147483647}));
    all.push_back(Make(1, worker::RaiseWindow{2147483647}));
    all.push_back(
        Make(1, worker::OpenDocument{"/users/user/downloads/notes.txt"}));
    all.push_back(Make(1, worker::SetVariant{ThemeVariant::kDark}));
    all.push_back(Make(
        1, worker::WindowTitle{.window = 2147483647, .title = "Documents"}));
    all.push_back(Make(1, worker::Settled{}));
    return all;
  }
};

worker::ThemeOut ValidTheme(Descriptors *fds) {
  return {.text = {.fd = fds->Next(), .bytes = 1},
          .variant = worker::ThemeVariant::kLight,
          .scale = 256,
          .fonts = 1};
}

worker::BufferOut ValidBuffer(Descriptors *fds) {
  return {.window = 1,
          .buffer = 1,
          .pixels = {.fd = fds->Next(), .bytes = 4},
          .width = 1,
          .height = 1,
          .stride = 4};
}

void TestWorkerThemeLimits() {
  Descriptors fds;
  worker::ThemeOut theme = ValidTheme(&fds);
  EXPECT(Allowed<Worker>(theme));
  theme.text.bytes = 65536;
  EXPECT(Allowed<Worker>(theme));
  theme.text.bytes = 65537;
  EXPECT(!Allowed<Worker>(theme));
  theme.text.bytes = 0;
  EXPECT(!Allowed<Worker>(theme));
  theme = ValidTheme(&fds);
  theme.text.fd = -1;
  EXPECT(!Allowed<Worker>(theme));
  theme = ValidTheme(&fds);
  theme.scale = 0;
  EXPECT(!Allowed<Worker>(theme));
  theme.scale = 4096;
  EXPECT(Allowed<Worker>(theme));
  theme.scale = 4097;
  EXPECT(!Allowed<Worker>(theme));
  theme = ValidTheme(&fds);
  theme.fonts = 0;
  EXPECT(!Allowed<Worker>(theme));
  theme.fonts = 8;
  EXPECT(Allowed<Worker>(theme));
  theme.fonts = 9;
  EXPECT(!Allowed<Worker>(theme));
  EXPECT(!Allowed<Worker>(worker::FontOut{-1}));
}

// Window and buffer ids run from 1 to 2^31 - 1.
void TestWorkerIdLimits() {
  Descriptors fds;
  const worker::Pointer pointer{.window = 1,
                                .kind = worker::PointerKind::kMotion,
                                .button = worker::Button::kNone,
                                .x = 0,
                                .y = 0,
                                .time = 0};
  worker::Pointer low = pointer;
  low.window = 0;
  worker::Pointer high = pointer;
  high.window = kIdMax;
  worker::Pointer past = pointer;
  past.window = kIdMax + 1;
  EXPECT(Allowed<Worker>(pointer));
  EXPECT(!Allowed<Worker>(low));
  EXPECT(Allowed<Worker>(high));
  EXPECT(!Allowed<Worker>(past));
  EXPECT(!Allowed<Worker>(worker::Focus{0, true}));
  // Covers: toolkit-demo R37: a scroll names a window from 1 to 2^31 - 1.
  const worker::Scroll scroll{.window = 1,
                              .source = worker::ScrollSource::kWheel,
                              .dx = 0,
                              .dy = 120,
                              .stop = false};
  EXPECT(Allowed<Worker>(scroll));
  EXPECT(!Allowed<Worker>(worker::Scroll{0, scroll.source, 0, 120, false}));
  EXPECT(Allowed<Worker>(worker::Scroll{kIdMax, scroll.source, 0, 120, false}));
  EXPECT(!Allowed<Worker>(
      worker::Scroll{kIdMax + 1, scroll.source, 0, 120, false}));
  // Covers: canvas-slider R6, R22: a pointer and a scroll carry the four
  // modifier keys and no other bit.
  EXPECT(Allowed<Worker>(
      With(pointer, [](worker::Pointer &sent) { sent.modifiers = 15; })));
  EXPECT(!Allowed<Worker>(
      With(pointer, [](worker::Pointer &sent) { sent.modifiers = 16; })));
  EXPECT(Allowed<Worker>(
      With(scroll, [](worker::Scroll &sent) { sent.modifiers = 15; })));
  EXPECT(!Allowed<Worker>(
      With(scroll, [](worker::Scroll &sent) { sent.modifiers = 16; })));
  EXPECT(!Allowed<Worker>(worker::Close{0}));
  EXPECT(!Allowed<Worker>(worker::Close{kIdMax + 1}));
  EXPECT(!Allowed<Worker>(worker::Release{0}));
  EXPECT(Allowed<Worker>(worker::Release{kIdMax}));
  EXPECT(!Allowed<Worker>(worker::WindowGone{0}));
  EXPECT(!Allowed<Worker>(worker::Frame{0, 1, {worker::Rect{0, 0, 1, 1}}}));
  EXPECT(!Allowed<Worker>(worker::Frame{1, 0, {worker::Rect{0, 0, 1, 1}}}));
  worker::BufferOut buffer = ValidBuffer(&fds);
  buffer.window = 0;
  EXPECT(!Allowed<Worker>(buffer));
  buffer = ValidBuffer(&fds);
  buffer.buffer = kIdMax + 1;
  EXPECT(!Allowed<Worker>(buffer));
}

// Covers: toolkit-demo R47: `resize` and `resized` name a window from 1 to
// 2^31 - 1 and a size from 64 to 4,096 units along each edge; `window` adds a
// minimum of the same range.
void TestWorkerResizeLimits() {
  EXPECT(Allowed<Worker>(worker::Resize{1, 64, 4096}));
  EXPECT(!Allowed<Worker>(worker::Resize{0, 64, 64}));
  EXPECT(!Allowed<Worker>(worker::Resize{kIdMax + 1, 64, 64}));
  EXPECT(!Allowed<Worker>(worker::Resize{1, 63, 64}));
  EXPECT(!Allowed<Worker>(worker::Resize{1, 64, 63}));
  EXPECT(!Allowed<Worker>(worker::Resize{1, 4097, 64}));
  EXPECT(!Allowed<Worker>(worker::Resize{1, 64, 4097}));
  EXPECT(Allowed<Worker>(worker::Resized{kIdMax, 4096, 64}));
  EXPECT(!Allowed<Worker>(worker::Resized{0, 64, 64}));
  EXPECT(!Allowed<Worker>(worker::Resized{kIdMax + 1, 64, 64}));
  EXPECT(!Allowed<Worker>(worker::Resized{1, 63, 64}));
  EXPECT(!Allowed<Worker>(worker::Resized{1, 64, 4097}));
  worker::Window window{.window = 1,
                        .title = "t",
                        .width = 320,
                        .height = 200,
                        .min_width = 64,
                        .min_height = 4096,
                        .resizable = true};
  EXPECT(Allowed<Worker>(window));
  window.min_width = 63;
  EXPECT(!Allowed<Worker>(window));
  window.min_width = 4097;
  EXPECT(!Allowed<Worker>(window));
  window.min_width = 64;
  window.min_height = 63;
  EXPECT(!Allowed<Worker>(window));
  window.min_height = 4097;
  EXPECT(!Allowed<Worker>(window));
  // A `window` that gives no minimum has the smallest.
  const worker::Window plain{
      .window = 1, .title = "t", .width = 320, .height = 200};
  EXPECT(plain.min_width == 64 && plain.min_height == 64 && !plain.resizable);
}

// Covers: toolkit-demo Limits: a cursor names a window from 1 to 2^31 - 1.
void TestWorkerCursorLimits() {
  worker::Cursor cursor{.window = 1, .shape = worker::CursorShape::kArrow};
  EXPECT(Allowed<Worker>(cursor));
  cursor.window = 0;
  EXPECT(!Allowed<Worker>(cursor));
  cursor.window = 2147483648U;
  EXPECT(!Allowed<Worker>(cursor));
}

void TestWorkerKeyAndWindowLimits() {
  worker::Key key{.window = 1, .keysym = 0, .text = Text(32), .pressed = false};
  EXPECT(Allowed<Worker>(key));
  key.text = Text(33);
  EXPECT(!Allowed<Worker>(key));
  key.text = std::string("a\0", 2);
  EXPECT(!Allowed<Worker>(key));
  worker::Window window{
      .window = 1, .title = Text(128), .width = 64, .height = 64};
  EXPECT(Allowed<Worker>(window));
  window.title = Text(129);
  EXPECT(!Allowed<Worker>(window));
  window = {.window = 1, .title = "", .width = 4096, .height = 4096};
  EXPECT(Allowed<Worker>(window));
  window.width = 1;
  EXPECT(Allowed<Worker>(window));
  window.width = 0;
  EXPECT(!Allowed<Worker>(window));
  window.width = 4097;
  EXPECT(!Allowed<Worker>(window));
  window.width = 64;
  window.height = 0;
  EXPECT(!Allowed<Worker>(window));
  window.height = 4097;
  EXPECT(!Allowed<Worker>(window));
}

// The worker's `start` and `screen`, and a window's kind and place, with the
// bounds of the schema (scene-workers R34, R35).
void TestWorkerDesktopLimits() {
  worker::Start start{.session = 1, .desktop = true, .bundle = Text(255)};
  EXPECT(Allowed<Worker>(start));
  start.bundle = Text(256);
  EXPECT(!Allowed<Worker>(start));
  EXPECT(Allowed<Worker>(worker::Screen{1, 1}));
  EXPECT(Allowed<Worker>(worker::Screen{8192, 8192}));
  EXPECT(!Allowed<Worker>(worker::Screen{0, 1}));
  EXPECT(!Allowed<Worker>(worker::Screen{1, 0}));
  EXPECT(!Allowed<Worker>(worker::Screen{8193, 1}));
  EXPECT(!Allowed<Worker>(worker::Screen{1, 8193}));
  worker::Window window{.window = 1,
                        .title = "",
                        .width = 64,
                        .height = 64,
                        .min_width = 64,
                        .min_height = 64,
                        .resizable = false,
                        .kind = worker::WindowKind::kBar,
                        .x = 8192,
                        .y = 8192};
  EXPECT(Allowed<Worker>(window));
  window.x = 8193;
  EXPECT(!Allowed<Worker>(window));
  window.x = 0;
  window.y = 8193;
  EXPECT(!Allowed<Worker>(window));
}

void TestWorkerBufferAndFrameLimits() {
  Descriptors fds;
  worker::BufferOut buffer = ValidBuffer(&fds);
  EXPECT(Allowed<Worker>(buffer));
  buffer.width = 8192;
  buffer.height = 8192;
  buffer.stride = 33024;
  buffer.pixels.bytes = 270532608;
  EXPECT(Allowed<Worker>(buffer));
  buffer.width = 8193;
  EXPECT(!Allowed<Worker>(buffer));
  buffer.width = 0;
  EXPECT(!Allowed<Worker>(buffer));
  buffer.width = 8192;
  buffer.height = 8193;
  EXPECT(!Allowed<Worker>(buffer));
  buffer.height = 0;
  EXPECT(!Allowed<Worker>(buffer));
  buffer.height = 8192;
  buffer.stride = 33025;
  EXPECT(!Allowed<Worker>(buffer));
  buffer.stride = 3;
  EXPECT(!Allowed<Worker>(buffer));
  buffer.stride = 33024;
  buffer.pixels.bytes = 270532609;
  EXPECT(!Allowed<Worker>(buffer));
  buffer.pixels.bytes = 0;
  EXPECT(!Allowed<Worker>(buffer));
  buffer.pixels.fd = -1;
  buffer.pixels.bytes = 4;
  EXPECT(!Allowed<Worker>(buffer));
}

void TestWorkerDamageLimits() {
  const worker::Rect rect{.x = 0, .y = 0, .width = 1, .height = 1};
  worker::Frame frame{
      .window = 1, .buffer = 1, .damage = std::vector<worker::Rect>(16, rect)};
  EXPECT(Allowed<Worker>(frame));
  frame.damage.push_back(rect);
  EXPECT(!Allowed<Worker>(frame));
  frame.damage.clear();
  EXPECT(!Allowed<Worker>(frame));
  EXPECT(Allowed<Worker>(
      worker::Frame{1, 1, {worker::Rect{8192, 8192, 8192, 8192}}}));
  EXPECT(!Allowed<Worker>(worker::Frame{1, 1, {worker::Rect{-1, 0, 1, 1}}}));
  EXPECT(!Allowed<Worker>(worker::Frame{1, 1, {worker::Rect{0, 8193, 1, 1}}}));
  EXPECT(!Allowed<Worker>(worker::Frame{1, 1, {worker::Rect{0, 0, 0, 1}}}));
  EXPECT(!Allowed<Worker>(worker::Frame{1, 1, {worker::Rect{0, 0, 8193, 1}}}));
  EXPECT(!Allowed<Worker>(worker::Frame{1, 1, {worker::Rect{0, 0, 1, 0}}}));
  // `draw-time`: microseconds from 0 to 10,000,000 (toolkit-demo R8).
  const std::vector<worker::Rect> one{
      worker::Rect{.x = 0, .y = 0, .width = 1, .height = 1}};
  EXPECT(Allowed<Worker>(worker::Frame{1, 1, one, 0}));
  EXPECT(Allowed<Worker>(worker::Frame{1, 1, one, 10000000}));
  EXPECT(!Allowed<Worker>(worker::Frame{1, 1, one, 10000001}));
}

// ---------------------------------------------------------------- app

// The properties of the samples, each field a value of its own.
app::Item SampleItem() {
  app::Item item;
  item.role = "r";
  item.label = "l";
  item.opacity = 128;
  item.offset_x = "10%";
  item.offset_y = "-4";
  item.x = 1;
  item.y = 2;
  item.width = 30;
  item.height = -1;
  item.min_width = 4;
  item.min_height = 5;
  item.max_width = 600;
  item.max_height = -1;
  item.grow = 2;
  item.shrink = 0;
  item.align_self = app::AlignSelf::kEnd;
  item.enabled = false;
  item.selection_focus = true;
  item.focus_ring = false;
  item.overlay = app::Overlay::kBottomStart;
  return item;
}

app::Container SampleContainer() {
  app::Container container;
  container.fill = "fill";
  container.border = "border";
  container.border_width = 2;
  container.radius = "radius";
  container.border_edges = 5;
  container.radius_corners = 10;
  container.clip = true;
  container.padding_top = "4";
  container.padding_right = "space.small";
  container.padding_bottom = "8";
  container.padding_left = "1000";
  return container;
}

app::AboutValues SampleAbout() { return SampleAboutOf<app::AboutValues>(); }

// A menu window `window` titled `title` at the farthest place, every field of
// the first version at its limit.
app::CreateWindow MenuWindow(std::uint32_t window, const std::string &title) {
  return {.window = window,
          .title = title,
          .width = 0,
          .height = 0,
          .min_width = 64,
          .min_height = 64,
          .resizable = false,
          .kind = app::WindowKind::kMenu,
          .x = 8192,
          .y = 8192,
          .anchor = 2147483647};
}

// The sample box of the first version: its later fields at their defaults.
app::SetBox SampleBox() {
  return {.window = 2,
          .node = 0,
          .item = SampleItem(),
          .container = SampleContainer(),
          .direction = app::Direction::kRow,
          .justify = app::Justify::kSpaceBetween,
          .align = app::Align::kStretch,
          .gap = "gap"};
}

// The sample field, focused first or not.
app::SetField SampleField(bool first_focus) {
  return {.window = 2,
          .node = 7,
          .item = SampleItem(),
          .container = SampleContainer(),
          .text = "text",
          .placeholder = "hint",
          .font = "font.body",
          .colour = "colour",
          .max_length = 1024,
          .first_focus = first_focus};
}

// The sample text area.
app::SetTextArea SampleTextArea() {
  return {.window = 2,
          .node = 8,
          .item = SampleItem(),
          .container = SampleContainer(),
          .font = "font.mono",
          .colour = "colour"};
}

struct App {
  static constexpr const char *kName = "app";
  using Hello = app::Hello;
  static constexpr std::size_t kMaxSize = app::kMaxSize;
  static constexpr int kVersion = 14;
  static auto DecodeFirst(Incoming &&incoming) {
    return app::DecodeFromApp(std::move(incoming));
  }
  static auto DecodeSecond(Incoming &&incoming) {
    return app::DecodeFromWorker(std::move(incoming));
  }
  static std::optional<std::uint16_t> Agree(const Hello &hello) {
    return app::Agree(hello);
  }
  static const char *Side(int side) { return side == 0 ? "app" : "worker"; }

  static std::vector<Sample> Samples(Descriptors *fds) {
    std::vector<Sample> all;
    all.push_back(Make(0, app::Hello{.min_version = 9, .max_version = 9}));
    all.push_back(Make(0, app::Join{0xFFFFFFF3U}));
    all.push_back(Make(0, app::CreateWindow{.window = 2,
                                            .title = "Title",
                                            .width = 320,
                                            .height = 200,
                                            .min_width = 64,
                                            .min_height = 64,
                                            .resizable = true}));
    all.push_back(Make(0, MenuWindow(3, "Menu")));
    all.push_back(Make(0, app::CreateWindow{.window = 4,
                                            .title = "Bar",
                                            .width = 0,
                                            .height = 0,
                                            .min_width = 64,
                                            .min_height = 64,
                                            .resizable = false,
                                            .kind = app::WindowKind::kBar,
                                            .x = 0,
                                            .y = 0,
                                            .anchor = -1}));
    all.push_back(Make(0, app::DestroyWindow{2}));
    all.push_back(Make(0, app::NodeAdd{.window = 2,
                                       .node = 0x7FFFFF01U,
                                       .parent = 0x7FFFFF00U,
                                       .kind = app::NodeKind::kText,
                                       .row = 7,
                                       .before = 0x7FFFFF02U}));
    all.push_back(Make(0, SampleBox()));
    all.push_back(Make(0, app::SetText{.window = 2,
                                       .node = 1,
                                       .item = SampleItem(),
                                       .text = "Hello",
                                       .font = "font.body",
                                       .colour = "colour",
                                       .align = app::TextAlign::kEnd,
                                       .wrap = app::TextWrap::kWords,
                                       .max_lines = 3,
                                       .overflow = app::Overflow::kEllipsis,
                                       .label_for = 9}));
    all.push_back(
        Make(0, app::SetSurfaceOut{.window = 2,
                                   .node = 2,
                                   .item = SampleItem(),
                                   .pixels = {.fd = fds->Next(), .bytes = 256},
                                   .pixel_width = 8,
                                   .pixel_height = 8,
                                   .stride = 32,
                                   .alpha = true}));
    all.push_back(
        Make(0, app::SetRegion{.window = 2, .node = 3, .item = SampleItem()}));
    all.push_back(Make(0, app::NodeRemove{.window = 2, .node = 3}));
    all.push_back(Make(0, app::Commit{}));
    all.push_back(Make(1, app::Hello{.min_version = 9, .max_version = 9}));
    all.push_back(Make(1, app::Session{0xFFFFFFF3U}));
    all.push_back(Make(1, app::Region{.window = 2,
                                      .region = 0x7FFFFF03U,
                                      .kind = app::RegionKind::kClicked,
                                      .count = 2}));
    all.push_back(Make(
        1,
        app::Key{
            .window = 2, .keysym = 0x1000061, .text = "a", .pressed = true}));
    all.push_back(Make(1, app::Focus{.window = 2, .focused = false}));
    all.push_back(
        Make(1, app::Environment{.scale = 256,
                                 .width = 1920,
                                 .height = 1080,
                                 .desktop = true,
                                 .bundle = "/bundles/org.solibre.files"}));
    all.push_back(Make(1, app::Environment{.scale = 4096,
                                           .width = 8192,
                                           .height = 8192,
                                           .desktop = false,
                                           .bundle = ""}));
    all.push_back(
        Make(1, app::Environment{.scale = 256,
                                 .width = 1920,
                                 .height = 1080,
                                 .desktop = false,
                                 .bundle = "/bundles/org.solibre.text-editor",
                                 .opening = true}));
    all.push_back(Make(0, SampleTextArea()));
    all.push_back(Make(
        0, app::SetAreaTextOut{
               .window = 2,
               .node = 8,
               .text = {.fd = fds->Next(), .bytes = 9223372036854775807LL}}));
    all.push_back(
        Make(0, app::SetAreaTextOut{
                    .window = 2, .node = 8, .text = {.fd = -1, .bytes = 0}}));
    all.push_back(Make(1, app::AreaSet{.window = 2, .node = 8}));
    all.push_back(Make(
        1, app::AreaRefused{
               .window = 2, .node = 8, .reason = app::AreaRefusal::kMemory}));
    all.push_back(
        Make(0, app::OpenDocument{"/users/user/downloads/notes.txt"}));
    all.push_back(Make(1, app::Open{"/users/user/downloads/notes.txt"}));
    all.push_back(Make(
        1, app::Environment{.scale = 256,
                            .width = 1920,
                            .height = 1080,
                            .desktop = false,
                            .bundle = "/bundles/org.solibre.system-settings",
                            .opening = false,
                            .theme = true}));
    all.push_back(Make(0, app::NodeAdd{.window = 2,
                                       .node = 9,
                                       .parent = 0,
                                       .kind = app::NodeKind::kSwitch,
                                       .row = 0,
                                       .before = 0}));
    all.push_back(Make(0, app::SetSwitch{.window = 2,
                                         .node = 9,
                                         .item = SampleItem(),
                                         .on = true,
                                         .seen = 4}));
    all.push_back(Make(0, app::SetSwitch{.window = 2,
                                         .node = 9,
                                         .item = SampleItem(),
                                         .on = false,
                                         .seen = 0}));
    all.push_back(
        Make(1, app::Flipped{.window = 2, .node = 9, .serial = 5, .on = true}));
    all.push_back(Make(0, app::SetVariant{app::ThemeVariant::kDark}));
    all.push_back(Make(1, app::Variant{app::ThemeVariant::kLight}));
    all.push_back(Make(0, app::NodeAdd{.window = 2,
                                       .node = 10,
                                       .parent = 0,
                                       .kind = app::NodeKind::kGrid,
                                       .row = 0,
                                       .before = 0}));
    all.push_back(Make(0, app::SetGrid{.window = 2,
                                       .node = 10,
                                       .item = SampleItem(),
                                       .container = SampleContainer(),
                                       .rows = 1000,
                                       .columns = 26,
                                       .linked_field = 11}));
    all.push_back(Make(0, app::SetGrid{.window = 2,
                                       .node = 10,
                                       .item = SampleItem(),
                                       .container = SampleContainer(),
                                       .rows = 1,
                                       .columns = 1,
                                       .linked_field = -1}));
    // A `number` cell whose text is not a number is a seed: the decoder takes
    // it, and the worker refuses the group (spreadsheet R33).
    all.push_back(Make(
        0, app::SetCells{.window = 2,
                         .node = 10,
                         .cells = {app::GridCell{.row = 0,
                                                 .column = 0,
                                                 .kind = app::CellKind::kNumber,
                                                 .bytes = 3},
                                   app::GridCell{.row = 999999,
                                                 .column = 1023,
                                                 .kind = app::CellKind::kNumber,
                                                 .bytes = 256}},
                         .texts = "abcdef"}));
    all.push_back(Make(
        0, app::SelectCell{.window = 2, .node = 10, .row = 5, .column = 3}));
    all.push_back(Make(0, app::OpenEdit{.window = 2,
                                        .node = 10,
                                        .row = 5,
                                        .column = 3,
                                        .field = 11,
                                        .text = "=A1"}));
    all.push_back(Make(0, app::EndEdit{.window = 2, .node = 10}));
    all.push_back(Make(1, app::CellsSet{.window = 2, .node = 10}));
    all.push_back(Make(1, app::CellsRefused{.window = 2, .node = 10}));
    all.push_back(Make(1, app::Close{2}));
    all.push_back(Make(0, app::SetButton{.window = 2,
                                         .node = 4,
                                         .item = SampleItem(),
                                         .container = SampleContainer(),
                                         .direction = app::Direction::kColumn,
                                         .justify = app::Justify::kEnd,
                                         .align = app::Align::kCentre,
                                         .gap = "gap",
                                         .hover_events = true}));
    all.push_back(Make(0, app::SetScroll{.window = 2,
                                         .node = 5,
                                         .item = SampleItem(),
                                         .container = SampleContainer()}));
    all.push_back(Make(0, app::SetList{.window = 2,
                                       .node = 6,
                                       .item = SampleItem(),
                                       .container = SampleContainer(),
                                       .rows = 1000000,
                                       .row_height = 1024}));
    all.push_back(Make(0, SampleField(true)));
    all.push_back(Make(0, app::SetField{.window = 2,
                                        .node = 7,
                                        .item = SampleItem(),
                                        .container = SampleContainer(),
                                        .text = "",
                                        .placeholder = "",
                                        .font = "",
                                        .colour = "",
                                        .max_length = 1,
                                        .first_focus = false}));
    all.push_back(Make(
        0,
        app::FocusField{.window = 2, .node = 7, .within = 4, .reveal = false}));
    all.push_back(Make(0, app::ClearFocus{2}));
    all.push_back(
        Make(0, app::ScrollToRow{.window = 2, .node = 6, .row = 999999}));
    all.push_back(
        Make(1, app::FieldFocus{.window = 2, .node = 7, .focused = true}));
    all.push_back(
        Make(1, app::FieldFocus{.window = 2, .node = 7, .focused = false}));
    all.push_back(
        Make(0, app::SetTransition{.window = 2,
                                   .node = 1,
                                   .property = app::Property::kOffset,
                                   .duration = "motion.state",
                                   .easing = app::Easing::kEaseInOut}));
    all.push_back(Make(0, app::Animate{.window = 2,
                                       .node = 1,
                                       .property = app::Property::kOpacity,
                                       .from = "0",
                                       .to = "255",
                                       .duration = "300",
                                       .easing = app::Easing::kEaseOut,
                                       .repeat = 1000,
                                       .alternate = true}));
    all.push_back(
        Make(0, app::StopAnimation{
                    .window = 2, .node = 1, .property = app::Property::kFill}));
    all.push_back(Make(0, app::Pong{0xFFFFFFF3U}));
    all.push_back(Make(
        1,
        app::RowsWanted{.window = 2, .node = 6, .first = 0, .last = 999999}));
    all.push_back(
        Make(1, app::Resized{.window = 2, .width = 320, .height = 200}));
    all.push_back(Make(1, app::Ping{0xFFFFFFF3U}));
    all.push_back(
        Make(0, app::SetMenu{.menu = 7, .title = "File", .count = 2}));
    all.push_back(Make(0, app::RemoveMenu{7}));
    // Batched lists (file-tracking R42).
    all.push_back(
        Make(0, app::MenuItems{.kind = 2,
                               .target = 2147483647,
                               .list = 2147483647,
                               .count = 10000,
                               .items = {SampleMenuItem<app::MenuItem>()}}));
    all.push_back(
        Make(0, app::MenuItemsEnd{
                    .kind = 2, .target = 2147483647, .list = 2147483647}));
    all.push_back(Make(0, app::SetApp{true}));
    all.push_back(Make(0, app::Activate{15}));
    all.push_back(Make(0, app::QuitApp{0}));
    all.push_back(Make(0, app::OpenSettings{7}));
    all.push_back(Make(0, app::Pick{.app = 15, .item = 2147483647}));
    all.push_back(Make(0, app::RaiseWindow{2147483647}));
    all.push_back(
        Make(0, app::SetTitle{.window = 2147483647, .title = "Documents"}));
    all.push_back(
        Make(1, app::Hovered{
                    .window = 2147483647, .node = 2147483647, .inside = true}));
    all.push_back(Make(1, app::Picked{2147483647}));
    all.push_back(Make(1, app::Settings{}));
    all.push_back(Make(1, app::Quit{}));
    all.push_back(Make(1, app::Reopen{}));
    all.push_back(Make(1, app::FoundApp{.app = 15,
                                        .count = 16,
                                        .id = "org.solibre.files",
                                        .name = "Files",
                                        .bundle = "/bundles/org.solibre.files",
                                        .icon = "icons/files"}));
    all.push_back(Make(
        1, app::AppState{
               .app = 15, .state = app::RunState::kRunning, .windows = 8}));
    all.push_back(Make(1, app::FocusedApp{.app = -1, .settings = true}));
    all.push_back(
        Make(1, app::FocusedMenu{.menu = 7, .title = "File", .count = 2}));
    all.push_back(Make(1, app::FocusedMenusEnd{}));
    all.push_back(Make(
        1, app::FocusedMenuItems{.target = 7,
                                 .list = 2147483647,
                                 .count = 10000,
                                 .items = {SampleMenuItem<app::MenuItem>()}}));
    all.push_back(
        Make(1, app::FocusedMenuItemsEnd{.target = 7, .list = 2147483647}));
    all.push_back(Make(1, app::Dismiss{}));
    // Version 8 (toolkit-parts R14).
    all.push_back(Make(1, app::Key{.window = 2,
                                   .keysym = 0x1000061,
                                   .text = "a",
                                   .pressed = true,
                                   .repeat = false,
                                   .modifiers = 15}));
    all.push_back(Make(1, app::Region{.window = 2,
                                      .region = 0x7FFFFF03U,
                                      .kind = app::RegionKind::kClicked,
                                      .count = 2,
                                      .modifiers = 9}));
    all.push_back(Make(0, app::CreateWindow{.window = 5,
                                            .title = "Inspector",
                                            .width = 240,
                                            .height = 200,
                                            .min_width = 64,
                                            .min_height = 64,
                                            .resizable = false,
                                            .kind = app::WindowKind::kPanel,
                                            .x = 0,
                                            .y = 0,
                                            .anchor = -1,
                                            .buttons = 3,
                                            .owner = 2}));
    all.push_back(
        Make(0, With(MenuWindow(6, "Menu"), [](app::CreateWindow &window) {
               window.buttons = 1;
               window.owner = -1;
               window.count = 2;
             })));
    all.push_back(Make(
        0, With(SampleBox(), [](app::SetBox &box) { box.hidden = true; })));
    all.push_back(Make(0, SampleField(false)));
    all.push_back(Make(0, SampleTextArea()));
    all.push_back(
        Make(1, app::Environment{.scale = 256,
                                 .width = 1920,
                                 .height = 1080,
                                 .desktop = false,
                                 .bundle = "/bundles/org.solibre.files",
                                 .opening = false,
                                 .theme = false,
                                 .about = SampleAbout()}));
    all.push_back(Make(0, app::OpenPopUp{.pop_up = 7,
                                         .owner = 2,
                                         .anchor = -1,
                                         .x = 8192,
                                         .y = 8192,
                                         .beside = -1,
                                         .count = 2}));
    all.push_back(Make(0, app::OpenPopUp{.pop_up = 2147483647,
                                         .owner = 2147483647,
                                         .anchor = 2147483647,
                                         .x = 0,
                                         .y = 0,
                                         .beside = -1,
                                         .count = 2}));
    all.push_back(Make(1, app::PopUpAnswer{.pop_up = 7, .item = 2147483647}));
    all.push_back(Make(1, app::PopUpAnswer{.pop_up = 2147483647, .item = 0}));
    all.push_back(Make(1, app::About{}));
    all.push_back(Make(0, app::OpenAbout{15}));
    // Version 9: the choice, divider, tooltip, scroll-to and box-size
    // messages, and the fields the earlier ones gained.
    all.push_back(Make(0, app::SetChoice{.window = 2,
                                         .node = 11,
                                         .item = SampleItem(),
                                         .container = SampleContainer(),
                                         .direction = app::Direction::kRow,
                                         .justify = app::Justify::kStart,
                                         .align = app::Align::kCentre,
                                         .gap = "gap",
                                         .shape = app::ChoiceShape::kRadio,
                                         .state = app::ChoiceState::kMixed,
                                         .seen = 4}));
    all.push_back(Make(1, app::Chosen{.window = 2,
                                      .node = 11,
                                      .serial = 5,
                                      .state = app::ChoiceState::kOn}));
    all.push_back(Make(0, app::SetDivider{.window = 2,
                                          .node = 12,
                                          .item = SampleItem(),
                                          .pane = 7,
                                          .width = 200,
                                          .min = 160,
                                          .max = 320,
                                          .seen = 3}));
    all.push_back(Make(
        1, app::Divided{.window = 2, .node = 12, .serial = 6, .width = 4096}));
    all.push_back(
        Make(0, app::SetTooltip{
                    .window = 2, .node = 4, .text = "Hover me", .beside = -1}));
    all.push_back(
        Make(0, app::SetTooltip{
                    .window = 2, .node = 4, .text = "", .beside = 2147483647}));
    all.push_back(Make(0, app::ScrollTo{.window = 2, .node = 5, .target = 9}));
    all.push_back(Make(
        1, app::BoxSized{.window = 2, .node = 5, .width = 65536, .height = 0}));
    // Version 11: the theme and fonts the toolkit lays text out with.
    all.push_back(
        Make(1, app::TextThemeOut{.text = {.fd = fds->Next(), .bytes = 40000},
                                  .variant = app::ThemeVariant::kDark,
                                  .fonts = 2}));
    all.push_back(Make(1, app::TextFontOut{fds->Next()}));
    // The Text protocol beside the old messages (file-tracking R39, R45): a
    // key's time, the pointer, focus and viewport of a field or area, and
    // the app's whole field text, area changes and caret.
    all.push_back(Make(1, app::Key{.window = 2,
                                   .keysym = 0x1000061,
                                   .text = "a",
                                   .pressed = true,
                                   .repeat = false,
                                   .modifiers = 15,
                                   .focus = 9,
                                   .time = 123456}));
    all.push_back(Make(1, app::TextPointer{.window = 2,
                                           .node = 8,
                                           .kind = app::TextPointerKind::kDrag,
                                           .paragraph = 4096,
                                           .x = -12,
                                           .y = 34,
                                           .serial = 7,
                                           .count = 2,
                                           .modifiers = 4,
                                           .time = 99}));
    all.push_back(
        Make(1, app::TextFocus{.window = 2, .node = 8, .focused = true}));
    all.push_back(Make(1, app::TextViewport{.window = 2,
                                            .node = 8,
                                            .width = 640,
                                            .height = 480,
                                            .top_paragraph = 4096,
                                            .top_y = 20,
                                            .serial = 7}));
    all.push_back(Make(
        0,
        app::SetFieldText{
            .window = 2, .node = 8, .text = "text", .caret = 2, .anchor = 4}));
    all.push_back(
        Make(0, app::ChangeAreaTextOut{.window = 2,
                                       .node = 8,
                                       .serial = 5,
                                       .after = 4,
                                       .start = 10,
                                       .end = 20,
                                       .text = "ab",
                                       .text_memfd = {.fd = -1, .bytes = 0},
                                       .caret = 12,
                                       .anchor = 12}));
    all.push_back(
        Make(0, app::ChangeAreaTextOut{
                    .window = 2,
                    .node = 8,
                    .serial = 6,
                    .after = 5,
                    .start = 0,
                    .end = 0,
                    .text = "",
                    .text_memfd = {.fd = fds->Next(), .bytes = 100000000},
                    .caret = 0,
                    .anchor = 0}));
    all.push_back(Make(
        0, app::SetCaret{.window = 2, .node = 8, .caret = 3, .anchor = 1}));
    all.push_back(Make(1, app::GridPointer{.window = 2,
                                           .node = 10,
                                           .row = 5,
                                           .column = 3,
                                           .header = true,
                                           .count = 2,
                                           .modifiers = 4,
                                           .time = 99}));
    all.push_back(Make(0, app::GridDrawPending{.window = 2,
                                               .node = 10,
                                               .present = true,
                                               .by_typing = true,
                                               .in_linked_field = false,
                                               .text = "=A"}));
    all.push_back(Make(0, app::GridDrawCommit{.window = 2,
                                              .node = 10,
                                              .row = 5,
                                              .column = 3,
                                              .after_input = true,
                                              .text = "x"}));
    all.push_back(Make(0, app::SetAreaTextOut{.window = 2,
                                              .node = 8,
                                              .text = {.fd = -1, .bytes = 0},
                                              .serial = 6}));
    all.push_back(Make(1, app::AreaSet{.window = 2, .node = 8, .serial = 6}));
    all.push_back(Make(1, app::AreaRefused{.window = 2,
                                           .node = 8,
                                           .reason = app::AreaRefusal::kMemory,
                                           .serial = 6}));
    all.push_back(Make(0, With(SampleBox(), [](app::SetBox &box) {
                         box.hidden = true;
                         box.focus_stop = 7;
                         box.report_size = true;
                         box.pointer_buttons = 7;
                         box.keep_drags = app::KeepDrags::kEvery;
                         box.focusable = true;
                         box.takes_ring = true;
                       })));
    all.push_back(Make(1, app::Key{.window = 2,
                                   .keysym = 0x1000061,
                                   .text = "a",
                                   .pressed = true,
                                   .repeat = false,
                                   .modifiers = 15,
                                   .focus = 9}));
    all.push_back(Make(0, app::OpenPopUp{.pop_up = 7,
                                         .owner = 2,
                                         .anchor = -1,
                                         .x = 8192,
                                         .y = 8192,
                                         .beside = 2147483647,
                                         .count = 2}));
    all.push_back(Make(1, app::BoxPointer{.window = 2,
                                          .node = 7,
                                          .kind = app::BoxPointerKind::kDrag,
                                          .button = app::BoxButton::kRight,
                                          .x = -256,
                                          .y = 512,
                                          .width = 5120,
                                          .height = 2560,
                                          .modifiers = 2,
                                          .time = 99}));
    return all;
  }
};

app::SetBox ValidBox() {
  app::SetBox box;
  box.window = 1;
  return box;
}

// The app's `environment`: the scale, the screen's size and the bundle's path
// (scene-workers R42).
void TestAppEnvironmentLimits() {
  app::Environment environment{.scale = 1,
                               .width = 1,
                               .height = 1,
                               .desktop = false,
                               .bundle = Text(255)};
  EXPECT(Allowed<App>(environment));
  environment.bundle = Text(256);
  EXPECT(!Allowed<App>(environment));
  EXPECT(!Allowed<App>(app::Environment{0, 1, 1, false, ""}));
  EXPECT(!Allowed<App>(app::Environment{4097, 1, 1, false, ""}));
  EXPECT(!Allowed<App>(app::Environment{1, 0, 1, false, ""}));
  EXPECT(!Allowed<App>(app::Environment{1, 1, 0, false, ""}));
  EXPECT(!Allowed<App>(app::Environment{1, 8193, 1, false, ""}));
  EXPECT(!Allowed<App>(app::Environment{1, 1, 8193, false, ""}));
}

// Covers: system-settings R4, R12, R13: a switch's and the variant's messages
// take every node, window and serial the interfaces allow, and none outside.
void TestSwitchAndVariantLimits() {
  EXPECT(Allowed<App>(app::SetSwitch{1, 0, SampleItem(), true, 0}));
  EXPECT(Allowed<App>(app::SetSwitch{2147483647, 2147483647, SampleItem(),
                                     false, 0xFFFFFFFFU}));
  EXPECT(!Allowed<App>(app::SetSwitch{0, 0, SampleItem(), true, 0}));
  EXPECT(!Allowed<App>(app::SetSwitch{1, 2147483648U, SampleItem(), true, 0}));
  EXPECT(Allowed<App>(app::Flipped{1, 0, 0xFFFFFFFFU, true}));
  EXPECT(!Allowed<App>(app::Flipped{0, 0, 1, true}));
  EXPECT(Allowed<App>(app::SetVariant{app::ThemeVariant::kDark}));
  EXPECT(Allowed<App>(app::Variant{app::ThemeVariant::kLight}));
  EXPECT(Allowed<Worker>(worker::SetVariant{worker::ThemeVariant::kDark}));
  EXPECT(Allowed<Worker>(worker::Variant{worker::ThemeVariant::kLight, true}));
}

// Covers: files-app R39; controls-state-in-app-part-1 R12: the focus and
// scroll messages take every window, node and row the interface allows, and
// none outside.
void TestFocusAndScrollLimits() {
  EXPECT(Allowed<App>(app::FocusField{1, 0}));
  EXPECT(Allowed<App>(app::FocusField{2147483647, 2147483647}));
  EXPECT(!Allowed<App>(app::FocusField{0, 0}));
  EXPECT(!Allowed<App>(app::FocusField{1, 2147483648U}));
  EXPECT(Allowed<App>(app::FocusField{1, 0, 2147483647, false}));
  EXPECT(!Allowed<App>(app::FocusField{1, 0, -2, true}));
  EXPECT(Allowed<App>(app::ClearFocus{2147483647}));
  EXPECT(!Allowed<App>(app::ClearFocus{0}));
  EXPECT(Allowed<App>(app::ScrollToRow{1, 0, 0}));
  EXPECT(Allowed<App>(app::ScrollToRow{2147483647, 2147483647, 999999}));
  EXPECT(!Allowed<App>(app::ScrollToRow{0, 0, 0}));
  EXPECT(!Allowed<App>(app::ScrollToRow{1, 2147483648U, 0}));
  EXPECT(!Allowed<App>(app::ScrollToRow{1, 0, 1000000}));
  EXPECT(Allowed<App>(app::FieldFocus{1, 0, true}));
  EXPECT(!Allowed<App>(app::FieldFocus{0, 0, true}));
  EXPECT(!Allowed<App>(app::FieldFocus{1, 2147483648U, false}));
}

// Covers: spreadsheet R33, R34: a grid's messages take the sizes, cells and
// texts the interface allows, and none outside.
void TestGridLimits() {
  const auto set = [](std::uint32_t rows, std::uint32_t columns,
                      std::int32_t linked_field) {
    return app::SetGrid{.window = 1,
                        .node = 0,
                        .item = SampleItem(),
                        .container = SampleContainer(),
                        .rows = rows,
                        .columns = columns,
                        .linked_field = linked_field};
  };
  EXPECT(Allowed<App>(set(1, 1, -1)));
  EXPECT(Allowed<App>(set(1000000, 1024, 2147483647)));
  EXPECT(!Allowed<App>(set(0, 1, -1)));
  EXPECT(!Allowed<App>(set(1000001, 1, -1)));
  EXPECT(!Allowed<App>(set(1, 0, -1)));
  EXPECT(!Allowed<App>(set(1, 1025, -1)));
  EXPECT(!Allowed<App>(set(1, 1, -2)));
  EXPECT(!Allowed<App>(
      app::SetGrid{0, 0, SampleItem(), SampleContainer(), 1, 1, -1}));
  const app::GridCell last{
      .row = 999999, .column = 1023, .kind = app::CellKind::kEnd, .bytes = 256};
  EXPECT(Allowed<App>(app::SetCells{1, 0, {last}, Text(8192)}));
  EXPECT(!Allowed<App>(app::SetCells{1, 0, {last}, Text(8193)}));
  EXPECT(!Allowed<App>(app::SetCells{0, 0, {last}, ""}));
  EXPECT(!Allowed<App>(
      app::SetCells{1, 0, {app::GridCell{1000000, 0, last.kind, 0}}, ""}));
  EXPECT(!Allowed<App>(
      app::SetCells{1, 0, {app::GridCell{0, 1024, last.kind, 0}}, ""}));
  EXPECT(!Allowed<App>(
      app::SetCells{1, 0, {app::GridCell{0, 0, last.kind, 257}}, ""}));
  EXPECT(Allowed<App>(app::SetCells{
      1, 0, std::vector<app::GridCell>(256, app::GridCell{}), ""}));
  EXPECT(!Allowed<App>(app::SetCells{
      1, 0, std::vector<app::GridCell>(257, app::GridCell{}), ""}));
  EXPECT(Allowed<App>(app::SelectCell{1, 0, 999999, 1023}));
  EXPECT(!Allowed<App>(app::SelectCell{1, 0, 1000000, 0}));
  EXPECT(!Allowed<App>(app::SelectCell{1, 0, 0, 1024}));
  EXPECT(
      Allowed<App>(app::OpenEdit{1, 0, 999999, 1023, 2147483647, Text(1024)}));
  EXPECT(!Allowed<App>(app::OpenEdit{1, 0, 0, 0, 0, Text(1025)}));
  EXPECT(!Allowed<App>(app::OpenEdit{1, 0, 0, 0, 2147483648U, ""}));
  EXPECT(!Allowed<App>(app::OpenEdit{1, 0, 1000000, 0, 0, ""}));
  EXPECT(!Allowed<App>(app::OpenEdit{1, 0, 0, 1024, 0, ""}));
  EXPECT(Allowed<App>(app::EndEdit{1, 0}));
  EXPECT(!Allowed<App>(app::EndEdit{0, 0}));
  EXPECT(Allowed<App>(app::CellsSet{1, 0}));
  EXPECT(!Allowed<App>(app::CellsSet{0, 0}));
  EXPECT(Allowed<App>(app::CellsRefused{1, 0}));
  EXPECT(!Allowed<App>(app::CellsRefused{1, 2147483648U}));
}

// Covers: text-editor R9, R10, R14: a text area's messages, whose memfds may
// hold up to 2^63 - 1 bytes, and an optional one holds none.
// Covers: file-tracking R44: the theme's text and its fonts reach the app as
// `worker.kdl`'s `theme` and `font` reach the worker.
void TestTextThemeLimits() {
  Descriptors fds;
  app::TextThemeOut theme{.text = {.fd = fds.Next(), .bytes = 65536},
                          .variant = app::ThemeVariant::kLight,
                          .fonts = 8};
  EXPECT(Allowed<App>(theme));
  theme.text.bytes = 65537;
  EXPECT(!Allowed<App>(theme));
  theme.text.bytes = 0;
  EXPECT(!Allowed<App>(theme));
  theme = {.text = {.fd = fds.Next(), .bytes = 1},
           .variant = app::ThemeVariant::kDark,
           .fonts = 0};
  EXPECT(!Allowed<App>(theme));
  theme.fonts = 9;
  EXPECT(!Allowed<App>(theme));
  theme = {.text = {.fd = -1, .bytes = 1},
           .variant = app::ThemeVariant::kDark,
           .fonts = 1};
  EXPECT(!Allowed<App>(theme));
  EXPECT(Allowed<App>(app::TextFontOut{fds.Next()}));
  EXPECT(!Allowed<App>(app::TextFontOut{-1}));
}

void TestTextProtocolLimits() {
  Descriptors fds;
  const std::int64_t most = 9223372036854775807LL;
  EXPECT(Allowed<App>(app::TextPointer{1, 0, app::TextPointerKind::kPress, 0,
                                       -1000000000, 1000000000, 0, 255, 15,
                                       most}));
  EXPECT(!Allowed<App>(app::TextPointer{0, 0, app::TextPointerKind::kPress, 0,
                                        0, 0, 0, 1, 0, 0}));
  EXPECT(!Allowed<App>(app::TextPointer{1, 0, app::TextPointerKind::kPress, 0,
                                        1000000001, 0, 0, 1, 0, 0}));
  EXPECT(Allowed<App>(app::TextFocus{1, 0, false}));
  EXPECT(!Allowed<App>(app::TextFocus{0, 0, false}));
  EXPECT(Allowed<App>(app::TextViewport{1, 0, 0, 65536, 0, 0, 0}));
  EXPECT(!Allowed<App>(app::TextViewport{1, 0, 65537, 0, 0, 0, 0}));
  EXPECT(!Allowed<App>(app::TextViewport{1, 0, 0, 0, 0, -1, 0}));
  EXPECT(Allowed<App>(app::SetFieldText{1, 0, Text(1024), most, most}));
  EXPECT(!Allowed<App>(app::SetFieldText{1, 0, Text(1025), 0, 0}));
  EXPECT(!Allowed<App>(app::SetFieldText{0, 0, "", 0, 0}));
  EXPECT(Allowed<App>(
      app::ChangeAreaTextOut{1, 0, 0, 0, 0, most, Text(8192), {-1, 0}, 0, 0}));
  EXPECT(!Allowed<App>(
      app::ChangeAreaTextOut{1, 0, 0, 0, 0, 0, Text(8193), {-1, 0}, 0, 0}));
  EXPECT(!Allowed<App>(
      app::ChangeAreaTextOut{1, 0, 0, 0, 0, 0, "", {fds.Next(), 0}, 0, 0}));
  EXPECT(Allowed<App>(app::SetCaret{1, 0, most, most}));
  EXPECT(!Allowed<App>(app::SetCaret{0, 0, 0, 0}));
  EXPECT(
      Allowed<App>(app::GridPointer{1, 0, 999999, 1023, false, 255, 15, most}));
  EXPECT(!Allowed<App>(app::GridPointer{0, 0, 0, 0, false, 1, 0, 0}));
  EXPECT(!Allowed<App>(app::GridPointer{1, 0, 1000000, 0, false, 1, 0, 0}));
  EXPECT(!Allowed<App>(app::GridPointer{1, 0, 0, 1024, false, 1, 0, 0}));
  EXPECT(
      Allowed<App>(app::GridDrawPending{1, 0, true, true, true, Text(1024)}));
  EXPECT(!Allowed<App>(
      app::GridDrawPending{1, 0, true, false, false, Text(1025)}));
  EXPECT(!Allowed<App>(app::GridDrawPending{0, 0, false, false, false, ""}));
  EXPECT(
      Allowed<App>(app::GridDrawCommit{1, 0, 999999, 1023, true, Text(1024)}));
  EXPECT(!Allowed<App>(app::GridDrawCommit{1, 0, 1000000, 0, false, ""}));
  EXPECT(!Allowed<App>(app::GridDrawCommit{1, 0, 0, 1024, false, ""}));
  EXPECT(!Allowed<App>(app::GridDrawCommit{1, 0, 0, 0, false, Text(1025)}));
}

void TestTextAreaLimits() {
  Descriptors fds;
  const std::int64_t most = 9223372036854775807LL;
  EXPECT(Allowed<App>(app::SetAreaTextOut{1, 0, {fds.Next(), most}}));
  EXPECT(Allowed<App>(app::SetAreaTextOut{1, 0, {-1, 0}}));
  EXPECT(!Allowed<App>(app::SetAreaTextOut{0, 0, {-1, 0}}));
  EXPECT(!Allowed<App>(app::SetAreaTextOut{1, 0, {fds.Next(), 0}}));
  EXPECT(!Allowed<App>(app::SetAreaTextOut{1, 0, {-1, 5}}));
  EXPECT(Allowed<App>(app::OpenDocument{"/a"}));
  EXPECT(Allowed<App>(app::OpenDocument{Text(4095)}));
  EXPECT(!Allowed<App>(app::OpenDocument{Text(4096)}));
  EXPECT(!Allowed<App>(app::OpenDocument{""}));
  EXPECT(Allowed<App>(app::Open{Text(4095)}));
  EXPECT(!Allowed<App>(app::Open{Text(4096)}));
  EXPECT(!Allowed<App>(app::Open{""}));
  EXPECT(Allowed<Worker>(worker::Open{Text(4095)}));
  EXPECT(!Allowed<Worker>(worker::Open{Text(4096)}));
  EXPECT(!Allowed<Worker>(worker::Open{""}));
  EXPECT(Allowed<Worker>(worker::OpenDocument{Text(4095)}));
  EXPECT(!Allowed<Worker>(worker::OpenDocument{Text(4096)}));
  EXPECT(!Allowed<Worker>(worker::OpenDocument{""}));
}

// Desktop R22, Limits: a menu is 0 to 7 with a title of 1 to 64 bytes.
template <typename Menu>
void CheckMenuLimits(Menu menu) {
  using Side =
      std::conditional_t<std::is_same_v<Menu, app::SetMenu>, App, Worker>;
  EXPECT(Allowed<Side>(menu));
  menu.menu = 8;
  EXPECT(!Allowed<Side>(menu));
  menu.menu = 7;
  menu.title.clear();
  EXPECT(!Allowed<Side>(menu));
  menu.title = Text(65);
  EXPECT(!Allowed<Side>(menu));
  menu.title = Text(64);
  EXPECT(Allowed<Side>(menu));
}

void TestMenuLimits() {
  CheckMenuLimits(app::SetMenu{.menu = 0, .title = "File", .count = 0});
  CheckMenuLimits(worker::Menu{.menu = 0, .title = "File", .count = 0});
  EXPECT(Allowed<App>(app::RemoveMenu{7}));
  EXPECT(!Allowed<App>(app::RemoveMenu{8}));
  EXPECT(Allowed<Worker>(worker::MenusEnd{false, 8}));
  EXPECT(!Allowed<Worker>(worker::MenusEnd{false, 9}));
}

// File-tracking R42: a list of any count crosses in batches of at most 32
// items, whose ids, titles and shortcuts have limits; a pop-up may hold none.
void TestBatchedMenuLimits() {
  const app::MenuItem item{
      .item = 1, .title = "Open", .enabled = true, .shortcut = ""};
  EXPECT(!Allowed<App>(
      app::MenuItems{0, 0, 0, 1, {app::MenuItem{2147483648U, "", true, ""}}}));
  EXPECT(!Allowed<App>(
      app::MenuItems{0, 0, 0, 1, {app::MenuItem{1, Text(65), true, ""}}}));
  EXPECT(Allowed<App>(
      app::MenuItems{0, 0, 0, 1, {app::MenuItem{1, Text(64), true, ""}}}));
  EXPECT(!Allowed<App>(
      app::MenuItems{0, 0, 0, 1, {app::MenuItem{1, "x", true, Text(17)}}}));
  EXPECT(Allowed<App>(
      app::MenuItems{0, 0, 0, 1, {app::MenuItem{1, "x", true, Text(16)}}}));
  app::MenuItems batch{.kind = 2,
                       .target = 5,
                       .list = 0,
                       .count = 10000,
                       .items = std::vector<app::MenuItem>(32, item)};
  EXPECT(Allowed<App>(batch));
  batch.items.push_back(item);
  EXPECT(!Allowed<App>(batch));
  EXPECT(!Allowed<App>(app::MenuItems{3, 5, 0, 1, {}}));
  EXPECT(Allowed<App>(app::MenuItemsEnd{2, 2147483647, 2147483647}));
  EXPECT(!Allowed<App>(app::MenuItemsEnd{3, 0, 0}));
  EXPECT(!Allowed<App>(app::MenuItemsEnd{0, 2147483648U, 0}));
  EXPECT(Allowed<Worker>(worker::MenuItems{7, 0, 10000, {}}));
  EXPECT(!Allowed<Worker>(worker::MenuItems{8, 0, 1, {}}));
  EXPECT(!Allowed<Worker>(worker::FocusedMenuItemsEnd{8, 0}));
  EXPECT(Allowed<App>(app::OpenPopUp{7, 2, -1, 0, 0, -1, 0}));
}

// Desktop R27, R28, R33, R34, R39, Limits: the desktop's messages name an app
// of the 16 found, a window of 1 up, an item of 1 up, and at most 256 windows.
template <typename Side, typename Found, typename State, typename Focused>
void CheckDesktopFeedLimits(Found found, State state, Focused focused) {
  EXPECT(Allowed<Side>(found));
  found.app = 16;
  EXPECT(!Allowed<Side>(found));
  found.app = 15;
  found.count = 0;
  EXPECT(!Allowed<Side>(found));
  found.count = 17;
  EXPECT(!Allowed<Side>(found));
  found.count = 16;
  found.id = Text(129);
  EXPECT(!Allowed<Side>(found));
  found.id = Text(128);
  found.name = Text(65);
  EXPECT(!Allowed<Side>(found));
  found.name = Text(64);
  found.bundle = Text(256);
  EXPECT(!Allowed<Side>(found));
  found.bundle = Text(255);
  found.icon = Text(256);
  EXPECT(!Allowed<Side>(found));
  EXPECT(Allowed<Side>(state));
  state.app = 16;
  EXPECT(!Allowed<Side>(state));
  state.app = 0;
  state.windows = 257;
  EXPECT(!Allowed<Side>(state));
  EXPECT(Allowed<Side>(focused));
  focused.app = 16;
  EXPECT(!Allowed<Side>(focused));
  focused.app = -2;
  EXPECT(!Allowed<Side>(focused));
}

template <typename Side, typename Activate, typename Pick, typename Raise,
          typename Picked>
void CheckDesktopRequestLimits(Activate activate, Pick pick, Raise raise,
                               Picked picked) {
  EXPECT(Allowed<Side>(activate));
  activate.app = 16;
  EXPECT(!Allowed<Side>(activate));
  EXPECT(Allowed<Side>(pick));
  pick.item = 0;
  EXPECT(!Allowed<Side>(pick));
  pick.item = 1;
  pick.app = 16;
  EXPECT(!Allowed<Side>(pick));
  EXPECT(Allowed<Side>(raise));
  raise.window = 0;
  EXPECT(!Allowed<Side>(raise));
  EXPECT(Allowed<Side>(picked));
  picked.item = 0;
  EXPECT(!Allowed<Side>(picked));
}

void TestDesktopMessageLimits() {
  CheckDesktopFeedLimits<Worker>(
      worker::FoundApp{.app = 15,
                       .count = 16,
                       .id = "id",
                       .name = "name",
                       .bundle = "bundle",
                       .icon = "icon"},
      worker::AppState{
          .app = 15, .state = worker::RunState::kStopped, .windows = 8},
      worker::FocusedApp{.app = 15, .settings = false});
  CheckDesktopFeedLimits<App>(
      app::FoundApp{.app = 15,
                    .count = 16,
                    .id = "id",
                    .name = "name",
                    .bundle = "bundle",
                    .icon = "icon"},
      app::AppState{.app = 15, .state = app::RunState::kStopped, .windows = 8},
      app::FocusedApp{.app = 15, .settings = false});
  CheckDesktopRequestLimits<Worker>(worker::Activate{15},
                                    worker::Pick{.app = 15, .item = 1},
                                    worker::RaiseWindow{1}, worker::Picked{1});
  CheckDesktopRequestLimits<App>(app::Activate{15},
                                 app::Pick{.app = 15, .item = 1},
                                 app::RaiseWindow{1}, app::Picked{1});
  EXPECT(Allowed<Worker>(worker::FocusedApp{-1, false}));
  EXPECT(Allowed<App>(app::QuitApp{15}));
  EXPECT(!Allowed<App>(app::QuitApp{16}));
  EXPECT(!Allowed<App>(app::OpenSettings{16}));
  EXPECT(!Allowed<Worker>(worker::QuitApp{16}));
  EXPECT(!Allowed<Worker>(worker::OpenSettings{16}));
}

// Covers: desktop R54: a `window-title` names a window and a title of 1 to
// 128 bytes, as `create-window`'s is.
void TestWorkerWindowTitleLimits() {
  worker::WindowTitle titled{.window = kIdMax, .title = Text(128)};
  EXPECT(Allowed<Worker>(titled));
  titled.title = Text(129);
  EXPECT(!Allowed<Worker>(titled));
  titled.title.clear();
  EXPECT(!Allowed<Worker>(titled));
  titled = {.window = 1, .title = "x"};
  EXPECT(Allowed<Worker>(titled));
  titled.window = 0;
  EXPECT(!Allowed<Worker>(titled));
  titled.window = kIdMax + 1;
  EXPECT(!Allowed<Worker>(titled));
}

// Covers: desktop R54, R26: a `set-title` names a window and a title of 1 to
// 128 bytes, and a `hovered` a window and a node.
void TestAppTitleAndHoveredLimits() {
  app::SetTitle titled{.window = kIdMax, .title = Text(128)};
  EXPECT(Allowed<App>(titled));
  titled.title = Text(129);
  EXPECT(!Allowed<App>(titled));
  titled.title.clear();
  EXPECT(!Allowed<App>(titled));
  titled = {.window = 1, .title = "x"};
  EXPECT(Allowed<App>(titled));
  titled.window = 0;
  EXPECT(!Allowed<App>(titled));
  titled.window = kIdMax + 1;
  EXPECT(!Allowed<App>(titled));
  app::Hovered hovered{.window = kIdMax, .node = kIdMax, .inside = false};
  EXPECT(Allowed<App>(hovered));
  hovered.window = 0;
  EXPECT(!Allowed<App>(hovered));
  hovered = {.window = 1, .node = 0, .inside = true};
  EXPECT(Allowed<App>(hovered));
  hovered.node = kIdMax + 1;
  EXPECT(!Allowed<App>(hovered));
}

// Window 1, titled `x`, of 64 by 64 and at its least: each case of the window
// limits changes it.
app::CreateWindow SmallestWindow() {
  return {.window = 1,
          .title = "x",
          .width = 64,
          .height = 64,
          .min_width = 64,
          .min_height = 64,
          .resizable = false};
}

void TestAppWindowLimits() {
  app::CreateWindow window = SmallestWindow();
  EXPECT(Allowed<App>(window));
  window.title = Text(128);
  EXPECT(Allowed<App>(window));
  window.title = Text(129);
  EXPECT(!Allowed<App>(window));
  window.title.clear();
  EXPECT(!Allowed<App>(window));
  window = SmallestWindow();
  window.window = kIdMax;
  window.width = 4096;
  window.height = 4096;
  EXPECT(Allowed<App>(window));
  window.window = 0;
  EXPECT(!Allowed<App>(window));
  window.window = kIdMax + 1;
  EXPECT(!Allowed<App>(window));
  window = SmallestWindow();
  window.width = 0;
  window.height = 0;
  EXPECT(Allowed<App>(window));
  window = SmallestWindow();
  window.width = -1;
  EXPECT(!Allowed<App>(window));
  window = SmallestWindow();
  window.width = 4097;
  EXPECT(!Allowed<App>(window));
  window = SmallestWindow();
  window.height = 4097;
  EXPECT(!Allowed<App>(window));
  window = SmallestWindow();
  window.min_width = 63;
  EXPECT(!Allowed<App>(window));
  window = SmallestWindow();
  window.min_height = 4097;
  EXPECT(!Allowed<App>(window));
  window = {.window = 1,
            .title = "x",
            .width = 4096,
            .height = 4096,
            .min_width = 4096,
            .min_height = 4096,
            .resizable = true};
  EXPECT(Allowed<App>(window));
  window = MenuWindow(1, "x");
  EXPECT(Allowed<App>(window));
  window.x = 8193;
  EXPECT(!Allowed<App>(window));
  window.x = -1;
  EXPECT(!Allowed<App>(window));
  window.x = 0;
  window.y = 8193;
  EXPECT(!Allowed<App>(window));
  window.y = 0;
  window.anchor = -2;
  EXPECT(!Allowed<App>(window));
  window.anchor = -1;
  EXPECT(Allowed<App>(window));
  EXPECT(!Allowed<App>(app::DestroyWindow{0}));
  EXPECT(!Allowed<App>(app::Region{0, 0, app::RegionKind::kPressed, 0}));
}

void TestAppNodeIdLimits() {
  const auto add = [](std::uint32_t window, std::uint32_t node,
                      std::uint32_t parent) {
    return app::NodeAdd{.window = window,
                        .node = node,
                        .parent = parent,
                        .kind = app::NodeKind::kBox,
                        .row = 0,
                        .before = 0};
  };
  EXPECT(Allowed<App>(add(1, 1, 0)));
  EXPECT(Allowed<App>(add(1, kIdMax, kIdMax)));
  EXPECT(!Allowed<App>(add(1, kIdMax + 1, 0)));
  EXPECT(!Allowed<App>(add(1, 1, kIdMax + 1)));
  EXPECT(!Allowed<App>(add(0, 1, 0)));
  EXPECT(!Allowed<App>(app::NodeRemove{1, kIdMax + 1}));
  EXPECT(Allowed<App>(app::NodeRemove{1, 0}));
  EXPECT(!Allowed<App>(app::SetRegion{1, kIdMax + 1, app::Item{}}));
  EXPECT(Allowed<App>(app::Session{0}));
  EXPECT(Allowed<App>(app::Join{0xFFFFFFFFU}));
}

// `node-add`'s `row` and `before`: a row from 0 to 999,999, and a `before`
// node id of any node.
void TestAppNodeAddLimits() {
  app::NodeAdd add{.window = 1,
                   .node = 1,
                   .parent = 0,
                   .kind = app::NodeKind::kButton,
                   .row = 0,
                   .before = 0};
  EXPECT(Allowed<App>(add));
  for (const app::NodeKind kind :
       {app::NodeKind::kField, app::NodeKind::kScroll, app::NodeKind::kList}) {
    add.kind = kind;
    EXPECT(Allowed<App>(add));
  }
  add.row = 999999;
  add.before = kIdMax;
  EXPECT(Allowed<App>(add));
  add.row = 1000000;
  EXPECT(!Allowed<App>(add));
  add.row = 0;
  add.before = kIdMax + 1;
  EXPECT(!Allowed<App>(add));
}

// The common and item properties of every `set-` message: lengths from -1
// where `auto` or `none` is one, and the strings' lengths.
void TestAppItemLimits() {
  const auto item_allowed = [](const app::Item &item) {
    const app::SetRegion region{.window = 1, .node = 1, .item = item};
    return Allowed<App>(region);
  };
  EXPECT(item_allowed(app::Item{}));
  app::Item item;
  item.x = 8192;
  item.y = 8192;
  item.width = 8192;
  item.height = 8192;
  item.min_width = 8192;
  item.min_height = 8192;
  item.max_width = 8192;
  item.max_height = 8192;
  item.grow = 1000;
  item.shrink = 1000;
  EXPECT(item_allowed(item));
  // Covers: canvas-slider R24: a place and a size go to 32,768, and a grow
  // factor to the whole of its field, for a slider's knob (R15).
  item.x = 32768;
  item.y = 32768;
  item.width = 32768;
  item.height = 32768;
  item.min_width = 32768;
  item.min_height = 32768;
  item.max_width = 32768;
  item.max_height = 32768;
  item.grow = 65535;
  item.role = Text(32);
  item.label = Text(256);
  item.offset_x = Text(16);
  item.offset_y = Text(16);
  EXPECT(item_allowed(item));
  EXPECT(app::Item{}.width == -1 && app::Item{}.height == -1);
  EXPECT(app::Item{}.max_width == -1 && app::Item{}.max_height == -1);
  EXPECT(app::Item{}.shrink == 1 && app::Item{}.opacity == 255);
  // The own enabled setting and the ring setting are on until said otherwise,
  // and no node starts as a selection-focus or an overlay (R1, R24, R27, R55).
  EXPECT(app::Item{}.enabled && app::Item{}.focus_ring);
  EXPECT(!app::Item{}.selection_focus);
  EXPECT(app::Item{}.overlay == app::Overlay::kNone);
  const auto without = [&](auto change) {
    app::Item broken;
    change(broken);
    return item_allowed(broken);
  };
  EXPECT(!without([](app::Item &i) { i.x = -1; }));
  EXPECT(!without([](app::Item &i) { i.x = 32769; }));
  EXPECT(!without([](app::Item &i) { i.y = 32769; }));
  EXPECT(!without([](app::Item &i) { i.width = -2; }));
  EXPECT(!without([](app::Item &i) { i.width = 32769; }));
  EXPECT(!without([](app::Item &i) { i.height = 32769; }));
  EXPECT(!without([](app::Item &i) { i.min_width = -1; }));
  EXPECT(!without([](app::Item &i) { i.min_width = 32769; }));
  EXPECT(!without([](app::Item &i) { i.min_height = 32769; }));
  EXPECT(!without([](app::Item &i) { i.max_width = -2; }));
  EXPECT(!without([](app::Item &i) { i.max_width = 32769; }));
  EXPECT(!without([](app::Item &i) { i.max_height = 32769; }));
  EXPECT(!without([](app::Item &i) { i.shrink = 1001; }));
  EXPECT(!without([](app::Item &i) { i.role = Text(33); }));
  EXPECT(!without([](app::Item &i) { i.label = Text(257); }));
  EXPECT(!without([](app::Item &i) { i.offset_x = Text(17); }));
  EXPECT(!without([](app::Item &i) { i.offset_y = Text(17); }));
}

void TestAppBoxLimits() {
  app::SetBox box = ValidBox();
  EXPECT(Allowed<App>(box));
  box.container.fill = Text(64);
  box.container.border = Text(64);
  box.container.radius = Text(64);
  box.container.border_width = 64;
  box.container.padding_top = Text(64);
  box.container.padding_right = Text(64);
  box.container.padding_bottom = Text(64);
  box.container.padding_left = Text(64);
  box.gap = Text(64);
  EXPECT(Allowed<App>(box));
  box.container.fill = Text(65);
  EXPECT(!Allowed<App>(box));
  box.container.fill.clear();
  box.container.border_width = 65;
  EXPECT(!Allowed<App>(box));
  box.container.border_width = 0;
  box.container.padding_left = Text(65);
  EXPECT(!Allowed<App>(box));
  box.container.padding_left.clear();
  box.gap = Text(65);
  EXPECT(!Allowed<App>(box));
  box = ValidBox();
  box.item.role = Text(33);
  EXPECT(!Allowed<App>(box));
  // A bit for each edge and each corner, all four until set (R53).
  EXPECT(app::Container{}.border_edges == 15);
  EXPECT(app::Container{}.radius_corners == 15);
  box = ValidBox();
  box.container.border_edges = 0;
  box.container.radius_corners = 15;
  EXPECT(Allowed<App>(box));
  box.container.border_edges = 16;
  EXPECT(!Allowed<App>(box));
  box.container.border_edges = 15;
  box.container.radius_corners = 16;
  EXPECT(!Allowed<App>(box));
}

// Covers: canvas-slider R4, R17, R20, R23: a box takes no button and is no
// control until it says, and a view scrolls down alone and keeps no center.
void TestAppPointerAndAxesFields() {
  app::SetBox box = ValidBox();
  EXPECT(box.pointer_buttons == 0 && !box.focusable && !box.takes_ring);
  EXPECT(box.keep_drags == app::KeepDrags::kNewest);
  box.pointer_buttons = 7;
  box.keep_drags = app::KeepDrags::kEvery;
  box.focusable = true;
  box.takes_ring = true;
  EXPECT(Allowed<App>(box));
  box.pointer_buttons = 8;
  EXPECT(!Allowed<App>(box));

  app::SetScroll scroll;
  scroll.window = 1;
  EXPECT(scroll.axes == app::ScrollAxes::kVertical && !scroll.keep_center);
  scroll.axes = app::ScrollAxes::kBoth;
  scroll.keep_center = true;
  EXPECT(Allowed<App>(scroll));
}

// Covers: toolkit-polish R15: a text names no control, or one.
void TestAppLabelForLimits() {
  const auto text = [](std::int32_t label_for) {
    const app::SetText set{.window = 1,
                           .node = 1,
                           .item = app::Item{},
                           .text = "",
                           .font = "",
                           .colour = "",
                           .align = {},
                           .wrap = {},
                           .max_lines = 0,
                           .overflow = {},
                           .label_for = label_for};
    return Allowed<App>(set);
  };
  EXPECT(app::SetText{}.label_for == -1);
  EXPECT(text(-1));
  EXPECT(text(0));
  EXPECT(text(2147483647));
  EXPECT(!text(-2));
}

void TestAppKindLimits() {
  app::SetText text{.window = 1,
                    .node = 1,
                    .item = app::Item{},
                    .text = Text(4096),
                    .font = Text(64),
                    .colour = Text(64),
                    .align = app::TextAlign::kStart,
                    .wrap = app::TextWrap::kNone,
                    .max_lines = 1000,
                    .overflow = app::Overflow::kClip};
  EXPECT(Allowed<App>(text));
  text.text = Text(4097);
  EXPECT(!Allowed<App>(text));
  text.text.clear();
  text.font = Text(65);
  EXPECT(!Allowed<App>(text));
  text.font.clear();
  text.colour = Text(65);
  EXPECT(!Allowed<App>(text));
  text.colour.clear();
  text.max_lines = 1001;
  EXPECT(!Allowed<App>(text));

  app::SetList list{.window = 1,
                    .node = 1,
                    .item = app::Item{},
                    .container = app::Container{},
                    .rows = 1000000,
                    .row_height = 1};
  EXPECT(Allowed<App>(list));
  list.row_height = 1024;
  EXPECT(Allowed<App>(list));
  list.row_height = 0;
  EXPECT(!Allowed<App>(list));
  list.row_height = 1025;
  EXPECT(!Allowed<App>(list));
  list.row_height = 1;
  list.rows = 1000001;
  EXPECT(!Allowed<App>(list));

  app::SetField field{.window = 1,
                      .node = 1,
                      .item = app::Item{},
                      .container = app::Container{},
                      .text = "",
                      .placeholder = "",
                      .font = "",
                      .colour = "",
                      .max_length = 1,
                      .first_focus = true};
  EXPECT(Allowed<App>(field));
  field.max_length = 1024;
  field.text = Text(1024);
  field.placeholder = Text(256);
  field.font = Text(64);
  field.colour = Text(64);
  EXPECT(Allowed<App>(field));
  field.max_length = 0;
  EXPECT(!Allowed<App>(field));
  field.max_length = 1025;
  EXPECT(!Allowed<App>(field));
  field.max_length = 1;
  field.text = Text(1025);
  EXPECT(!Allowed<App>(field));
  field.text.clear();
  field.placeholder = Text(257);
  EXPECT(!Allowed<App>(field));

  EXPECT(!Allowed<App>(app::SetRegion{1, 1, [] {
                                        app::Item item;
                                        item.role = Text(33);
                                        return item;
                                      }()}));
}

// The motion messages: a property, an easing and the lengths of the values.
void TestAppMotionLimits() {
  EXPECT(Allowed<App>(app::SetTransition{1, 0, app::Property::kFill, Text(64),
                                         app::Easing::kLinear}));
  EXPECT(!Allowed<App>(app::SetTransition{1, 0, app::Property::kFill, Text(65),
                                          app::Easing::kLinear}));
  EXPECT(!Allowed<App>(app::SetTransition{0, 0, app::Property::kFill, "0",
                                          app::Easing::kLinear}));
  app::Animate animate{.window = 1,
                       .node = 0,
                       .property = app::Property::kColour,
                       .from = Text(64),
                       .to = Text(64),
                       .duration = "0",
                       .easing = app::Easing::kLinear,
                       .repeat = 1000,
                       .alternate = false};
  EXPECT(Allowed<App>(animate));
  animate.repeat = 1001;
  EXPECT(!Allowed<App>(animate));
  animate.repeat = 0;
  animate.from = Text(65);
  EXPECT(!Allowed<App>(animate));
  animate.from.clear();
  animate.to = Text(65);
  EXPECT(!Allowed<App>(animate));
  animate.to.clear();
  animate.duration = Text(65);
  EXPECT(!Allowed<App>(animate));
  EXPECT(
      !Allowed<App>(app::StopAnimation{kIdMax + 1, 0, app::Property::kFill}));
  EXPECT(Allowed<App>(app::Pong{0xFFFFFFFFU}));
}

// What the worker sends: an edit's text, a rows range and a resize.
void TestAppWorkerMessageLimits() {
  EXPECT(Allowed<App>(app::RowsWanted{1, 1, 0, 999999}));
  EXPECT(!Allowed<App>(app::RowsWanted{1, 1, 0, 1000000}));
  EXPECT(!Allowed<App>(app::RowsWanted{1, 1, 1000000, 0}));
  EXPECT(Allowed<App>(app::Resized{1, 64, 4096}));
  EXPECT(!Allowed<App>(app::Resized{1, 63, 64}));
  EXPECT(!Allowed<App>(app::Resized{1, 64, 4097}));
  EXPECT(Allowed<App>(app::Ping{0}));
}

app::SetSurfaceOut ValidSurface(Descriptors *fds) {
  return {.window = 1,
          .node = 1,
          .item = app::Item{},
          .pixels = {.fd = fds->Next(), .bytes = 4},
          .pixel_width = 1,
          .pixel_height = 1,
          .stride = 4,
          .alpha = false};
}

void TestAppSurfaceLimits() {
  Descriptors fds;
  app::SetSurfaceOut surface = ValidSurface(&fds);
  EXPECT(Allowed<App>(surface));
  surface.pixel_width = 2048;
  surface.pixel_height = 2048;
  surface.stride = 8448;
  surface.pixels.bytes = 17301504;
  EXPECT(Allowed<App>(surface));
  surface.pixel_width = 2049;
  EXPECT(!Allowed<App>(surface));
  surface.pixel_width = 0;
  EXPECT(!Allowed<App>(surface));
  surface.pixel_width = 2048;
  surface.pixel_height = 2049;
  EXPECT(!Allowed<App>(surface));
  surface.pixel_height = 0;
  EXPECT(!Allowed<App>(surface));
  surface.pixel_height = 2048;
  surface.stride = 8449;
  EXPECT(!Allowed<App>(surface));
  surface.stride = 3;
  EXPECT(!Allowed<App>(surface));
  surface.stride = 8448;
  surface.pixels.bytes = 17301505;
  EXPECT(!Allowed<App>(surface));
  surface.pixels.bytes = 0;
  EXPECT(!Allowed<App>(surface));
  surface = ValidSurface(&fds);
  surface.pixels.fd = -1;
  EXPECT(!Allowed<App>(surface));
  // Covers: canvas-slider R26: no pixels at all, which keeps those held.
  surface.pixels.bytes = 0;
  EXPECT(Allowed<App>(surface));
}

// Covers: canvas-slider R6, R7: a box's pointer message at its limits and one
// past each, the place held within 1,048,576 units in 1/256ths.
void TestBoxPointerLimits() {
  constexpr std::int32_t kFar = 268435456;
  const std::uint64_t most = 9223372036854775807ULL;
  const app::BoxPointer at_most{.window = 2147483647,
                                .node = 2147483647,
                                .kind = app::BoxPointerKind::kCancel,
                                .button = app::BoxButton::kMiddle,
                                .x = kFar,
                                .y = -kFar,
                                .width = kFar,
                                .height = 0,
                                .modifiers = 15,
                                .time = most};
  EXPECT(Allowed<App>(at_most));
  const auto without = [&](const auto &change) {
    return Allowed<App>(With(at_most, change));
  };
  EXPECT(!without([](app::BoxPointer &p) { p.window = 0; }));
  EXPECT(!without([](app::BoxPointer &p) { p.window = 2147483648U; }));
  EXPECT(!without([](app::BoxPointer &p) { p.node = 2147483648U; }));
  EXPECT(!without([](app::BoxPointer &p) { p.x = kFar + 1; }));
  EXPECT(!without([](app::BoxPointer &p) { p.x = -kFar - 1; }));
  EXPECT(!without([](app::BoxPointer &p) { p.y = kFar + 1; }));
  EXPECT(!without([](app::BoxPointer &p) { p.y = -kFar - 1; }));
  EXPECT(!without([](app::BoxPointer &p) { p.width = -1; }));
  EXPECT(!without([](app::BoxPointer &p) { p.width = kFar + 1; }));
  EXPECT(!without([](app::BoxPointer &p) { p.height = -1; }));
  EXPECT(!without([](app::BoxPointer &p) { p.height = kFar + 1; }));
  EXPECT(!without([](app::BoxPointer &p) { p.modifiers = 16; }));
  EXPECT(!without([&](app::BoxPointer &p) { p.time = most + 1; }));
}

// Text is UTF-8 of no more than U+10FFFF, with no NUL, no overlong form and no
// surrogate (R4): each class of lead byte at the edges of its range, and each
// way to fall outside them.
template <typename T, typename Make>
void CheckText(const Make &make) {
  const std::vector<std::string_view> accepted = {
      "a",
      "\xC2\x80",
      "\xDF\xBF",
      "\xE0\xA0\x80",
      "\xED\x9F\xBF",
      "\xEE\x80\x80",
      "\xEF\xBF\xBF",
      "\xF0\x90\x80\x80",
      "\xF4\x8F\xBF\xBF",
      "a\xC3\xA9z",
  };
  const std::vector<std::string_view> rejected = {
      std::string_view("a\0b", 3),
      "\x80",
      "\xBF",
      "\xF8\x88\x80\x80\x80",
      "\xFF",
      "\xC2",
      "\xE0\xA0",
      "\xF0\x90\x80",
      "\xC2\x41",
      "\xE2\x82\x28",
      "\xF0\x90\x80\x28",
      "\xC1\xBF",
      "\xE0\x9F\xBF",
      "\xF0\x8F\xBF\xBF",
      "\xED\xA0\x80",
      "\xED\xBF\xBF",
      "\xF4\x90\x80\x80",
      "\xF7\xBF\xBF\xBF",
  };
  for (const std::string_view text : accepted) {
    EXPECT(Decodes<T>(WithText(make, text)));
  }
  for (const std::string_view text : rejected) {
    EXPECT(!Decodes<T>(WithText(make, text)));
  }
}

// ------------------------------------------------- every interface

// Each message over a real socket pair arrives as it was sent, decodes, and
// encodes again, through its `Out` struct, to the same bytes and descriptors.
template <typename T>
void CheckRoundTrips() {
  Descriptors fds;
  for (const Sample &sample : T::Samples(&fds)) {
    const PacketEnds pair = MakePacketEnds();
    EXPECT(Send(pair.left.Get(), sample.wire).has_value());
    Incoming incoming = TakePacket(pair.right.Get(), T::kMaxSize);
    EXPECT(incoming.bytes == sample.wire.bytes);
    EXPECT(incoming.fds.size() == sample.wire.fds.size());
    EXPECT(!incoming.truncated && !incoming.other_control);

    std::optional<Outgoing> again;
    if (sample.side == 0) {
      again = Reencode(T::DecodeFirst(std::move(incoming)));
    } else {
      again = Reencode(T::DecodeSecond(std::move(incoming)));
    }

    EXPECT(again.has_value());
    if (again.has_value()) {
      EXPECT(again->bytes == sample.wire.bytes);
      EXPECT(again->fds.size() == sample.wire.fds.size());
    }
  }
}

// A message is accepted from the side that sends it and rejected from the
// other, but for `hello`, which either may send.
template <typename T>
void CheckSenders() {
  Descriptors fds;
  for (const Sample &sample : T::Samples(&fds)) {
    const bool from_first = T::DecodeFirst(Copy(sample.wire, &fds)).has_value();
    const bool from_second =
        T::DecodeSecond(Copy(sample.wire, &fds)).has_value();
    EXPECT(from_first == (sample.side == 0 || sample.id == 0));
    EXPECT(from_second == (sample.side == 1 || sample.id == 0));
  }
}

// One descriptor too many or too few, and one byte too many or too few, is
// rejected.
template <typename T>
void CheckCountsAndLengths() {
  Descriptors fds;
  for (const Sample &sample : T::Samples(&fds)) {
    const auto decode = [&](Incoming &&incoming) {
      return sample.side == 0
                 ? T::DecodeFirst(std::move(incoming)).has_value()
                 : T::DecodeSecond(std::move(incoming)).has_value();
    };
    Incoming extra_fd = Copy(sample.wire, &fds);
    extra_fd.fds.emplace_back(::dup(fds.Next()));
    EXPECT(!decode(std::move(extra_fd)));
    Incoming too_few = Copy(sample.wire, &fds);
    if (!too_few.fds.empty()) {
      too_few.fds.pop_back();
      EXPECT(!decode(std::move(too_few)));
    }
    Incoming longer = Copy(sample.wire, &fds);
    longer.bytes.push_back(std::byte{0});
    EXPECT(!decode(std::move(longer)));
    Incoming shorter = Copy(sample.wire, &fds);
    shorter.bytes.pop_back();
    EXPECT(!decode(std::move(shorter)));
  }
}

// A packet over the limit arrives truncated, and one that came with control
// data besides descriptors is reported: both are rejected.
template <typename T>
void CheckTruncatedAndStrayPackets() {
  Descriptors fds;
  const Sample sample = T::Samples(&fds).front();
  Outgoing padded = sample.wire;
  padded.bytes.resize(T::kMaxSize + 1);
  const PacketEnds truncated_pair = MakePacketEnds();
  EXPECT(Send(truncated_pair.left.Get(), padded).has_value());
  Incoming truncated = TakePacket(truncated_pair.right.Get(), T::kMaxSize);
  EXPECT(truncated.truncated);
  EXPECT(!T::DecodeFirst(std::move(truncated)).has_value());

  const PacketEnds stray_pair = MakePacketEnds();
  const int on = 1;
  EXPECT(::setsockopt(stray_pair.right.Get(), SOL_SOCKET, SO_PASSCRED, &on,
                      sizeof(on)) == 0);
  EXPECT(Send(stray_pair.left.Get(), sample.wire).has_value());
  Incoming stray = TakePacket(stray_pair.right.Get(), T::kMaxSize);
  EXPECT(stray.other_control);
  EXPECT(!T::DecodeFirst(std::move(stray)).has_value());
}

// The interface speaks one version: a peer whose range holds it agrees, any
// other gives no common version.
template <typename T>
void CheckAgreement() {
  const auto version = static_cast<std::uint16_t>(T::kVersion);
  const auto next = static_cast<std::uint16_t>(version + 1);
  const auto after = static_cast<std::uint16_t>(version + 2);
  const auto before = static_cast<std::uint16_t>(version - 1);
  EXPECT(T::Agree(typename T::Hello{version, version}) == version);
  EXPECT(T::Agree(typename T::Hello{0, version}) == version);
  EXPECT(!T::Agree(typename T::Hello{next, after}).has_value());
  EXPECT(!T::Agree(typename T::Hello{0, before}).has_value());
}

template <typename T>
void CheckInterface() {
  CheckRoundTrips<T>();
  CheckSenders<T>();
  CheckCountsAndLengths<T>();
  CheckTruncatedAndStrayPackets<T>();
  CheckAgreement<T>();
}

// With WRITE_SEEDS=<folder>, one real message per id for each decoder: a
// byte for the descriptor count, then the packet, as the fuzzers read them.
template <typename T>
void WriteSeeds(const std::filesystem::path &folder) {
  Descriptors fds;
  for (const Sample &sample : T::Samples(&fds)) {
    const std::filesystem::path directory =
        folder /
        (std::string("fuzz_") + T::kName + "_from_" + T::Side(sample.side));
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    EXPECT(!error);
    std::ofstream out(directory / ("id_" + std::to_string(sample.id)),
                      std::ios::binary);
    std::string seed(1, static_cast<char>(sample.wire.fds.size()));
    for (const std::byte byte : sample.wire.bytes) {
      seed.push_back(static_cast<char>(byte));
    }
    out << seed;
    EXPECT(out.good());
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  CheckInterface<Devices>();
  CheckInterface<Processes>();
  CheckInterface<Worker>();
  CheckInterface<App>();
  TestInterfaceVersionsAndSizes();
  TestDevicesLimits();
  TestDevicesDescriptorIsRequired();
  TestProcessesLimits();
  TestProcessesDescriptorsAreRequired();
  TestWorkerThemeLimits();
  TestWorkerIdLimits();
  TestWorkerCursorLimits();
  TestWorkerResizeLimits();
  TestWorkerKeyAndWindowLimits();
  TestWorkerDesktopLimits();
  TestWorkerBufferAndFrameLimits();
  TestWorkerDamageLimits();
  TestWorkerWindowTitleLimits();
  TestAppTitleAndHoveredLimits();
  TestAppWindowLimits();
  TestAppEnvironmentLimits();
  TestTextThemeLimits();
  TestTextProtocolLimits();
  TestTextAreaLimits();
  TestSwitchAndVariantLimits();
  TestGridLimits();
  TestMenuLimits();
  TestBatchedMenuLimits();
  TestFocusAndScrollLimits();
  TestDesktopMessageLimits();
  TestAppNodeIdLimits();
  TestAppNodeAddLimits();
  TestAppItemLimits();
  TestAppBoxLimits();
  TestAppPointerAndAxesFields();
  TestAppLabelForLimits();
  TestAppKindLimits();
  TestAppMotionLimits();
  TestAppWorkerMessageLimits();
  TestAppSurfaceLimits();
  TestBoxPointerLimits();
  CheckText<Devices>([](const std::string &text) {
    return Encode(devices::Open{.flags = 0, .path = text});
  });
  CheckText<Processes>([](const std::string &text) {
    return Encode(processes::StartTestClient{text});
  });
  CheckText<Worker>([](const std::string &text) {
    return Encode(worker::Window{.window = 1,
                                 .title = text,
                                 .width = kSmallestWindow,
                                 .height = kSmallestWindow});
  });
  CheckText<App>([](const std::string &text) {
    return Encode(app::CreateWindow{.window = 1,
                                    .title = text,
                                    .width = kSmallestWindow,
                                    .height = kSmallestWindow,
                                    .min_width = kSmallestWindow,
                                    .min_height = kSmallestWindow,
                                    .resizable = false});
  });
  // The tests run one after another, and the folder only says where a
  // developer's run writes.
  // NOLINTNEXTLINE(concurrency-mt-unsafe)
  const char *folder = std::getenv("WRITE_SEEDS");  // flawfinder: ignore
  if (folder != nullptr) {
    WriteSeeds<Devices>(folder);
    WriteSeeds<Processes>(folder);
    WriteSeeds<Worker>(folder);
    WriteSeeds<App>(folder);
  }
  return check_status();
}
