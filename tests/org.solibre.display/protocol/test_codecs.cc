// Covers: scene-workers R1, R4, R5, R6, R7, R64; seat-helper-split R26, R27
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
#include <utility>
#include <variant>
#include <vector>

#include "../../support/check.h"
#include "packet_ends.h"
#include "protocol/app.h"
#include "protocol/devices.h"
#include "protocol/processes.h"
#include "protocol/seat.h"
#include "protocol/worker.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"

// The values below are test data: the limits of the schemas, byte counts and
// the socket constants.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

namespace seat = solibre::display::protocol::seat;
namespace devices = solibre::display::protocol::devices;
namespace processes = solibre::display::protocol::processes;
namespace worker = solibre::display::protocol::worker;
namespace app = solibre::display::protocol::app;
using solibre::display::Incoming;
using solibre::display::Outgoing;
using solibre::display::Send;
using solibre::display::UniqueFd;
using solibre::display::testing::MakePacketEnds;
using solibre::display::testing::PacketEnds;
using solibre::display::testing::TakePacket;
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

// ---------------------------------------------------------------- seat

struct Seat {
  static constexpr const char *kName = "seat";
  using Hello = seat::Hello;
  static constexpr std::size_t kMaxSize = seat::kMaxSize;
  static auto DecodeFirst(Incoming &&incoming) {
    return seat::DecodeFromCore(std::move(incoming));
  }
  static auto DecodeSecond(Incoming &&incoming) {
    return seat::DecodeFromHelper(std::move(incoming));
  }
  static std::optional<std::uint16_t> Agree(const Hello &hello) {
    return seat::Agree(hello);
  }
  static const char *Side(int side) { return side == 0 ? "core" : "helper"; }

  static std::vector<Sample> Samples(Descriptors *fds) {
    std::vector<Sample> all;
    all.push_back(Make(0, seat::Hello{1, 1}));
    all.push_back(Make(0, seat::Open{0x80002U, "/a/b"}));
    all.push_back(Make(0, seat::Close{0x7000007U}));
    all.push_back(Make(0, seat::StartWorkerOut{fds->Next(), fds->Next()}));
    all.push_back(Make(0, seat::StartApp{"Solibre"}));
    all.push_back(Make(0, seat::Signal{4321, 15}));
    all.push_back(Make(1, seat::Hello{1, 1}));
    all.push_back(Make(1, seat::Reply{seat::ReplyStatus::kError, 0x10000D}));
    all.push_back(Make(1, seat::OpenedOut{0x7000007U, fds->Next()}));
    all.push_back(Make(1, seat::Ended{4321, seat::EndedHow::kKilled, 9}));
    return all;
  }
};

// The schemas' limits, as messages the encoder allows or refuses: each holds
// at its edge and fails one past it.
void TestSeatLimits() {
  seat::Open open{0, "x"};
  EXPECT(Allowed<Seat>(open));
  open.path = Text(255);
  EXPECT(Allowed<Seat>(open));
  open.path = Text(256);
  EXPECT(!Allowed<Seat>(open));
  open.path.clear();
  EXPECT(!Allowed<Seat>(open));
  seat::StartApp start{Text(64)};
  EXPECT(Allowed<Seat>(start));
  start.title = Text(65);
  EXPECT(!Allowed<Seat>(start));
  start.title.clear();
  EXPECT(!Allowed<Seat>(start));
  EXPECT(Allowed<Seat>(seat::Signal{1, 1}));
  EXPECT(Allowed<Seat>(seat::Signal{2147483647, 64}));
  EXPECT(!Allowed<Seat>(seat::Signal{0, 15}));
  EXPECT(!Allowed<Seat>(seat::Signal{-1, 15}));
  EXPECT(!Allowed<Seat>(seat::Signal{5, 0}));
  EXPECT(!Allowed<Seat>(seat::Signal{5, 65}));
  EXPECT(Allowed<Seat>(seat::Ended{1, seat::EndedHow::kExited, 0}));
  EXPECT(!Allowed<Seat>(seat::Ended{0, seat::EndedHow::kExited, 0}));
}

void TestSeatDescriptorsAreRequired() {
  Descriptors fds;

  EXPECT(Allowed<Seat>(seat::StartWorkerOut{fds.Next(), fds.Next()}));
  EXPECT(!Allowed<Seat>(seat::StartWorkerOut{-1, fds.Next()}));
  EXPECT(!Allowed<Seat>(seat::StartWorkerOut{fds.Next(), -1}));
  EXPECT(!Allowed<Seat>(seat::OpenedOut{1, -1}));
}

// ------------------------------------------------------------ devices

struct Devices {
  static constexpr const char *kName = "devices";
  using Hello = devices::Hello;
  static constexpr std::size_t kMaxSize = devices::kMaxSize;
  static auto DecodeFirst(Incoming &&incoming) {
    return devices::DecodeFromCore(std::move(incoming));
  }
  static auto DecodeSecond(Incoming &&incoming) {
    return devices::DecodeFromHelper(std::move(incoming));
  }
  static std::optional<std::uint16_t> Agree(const Hello &hello) {
    return devices::Agree(hello);
  }
  static const char *Side(int side) { return side == 0 ? "core" : "helper"; }

  static std::vector<Sample> Samples(Descriptors *fds) {
    std::vector<Sample> all;
    all.push_back(Make(0, devices::Hello{1, 1}));
    all.push_back(Make(0, devices::Open{0x80002U, "/a/b"}));
    all.push_back(Make(0, devices::Close{0x7000007U}));
    all.push_back(Make(1, devices::Hello{1, 1}));
    all.push_back(
        Make(1, devices::Reply{devices::ReplyStatus::kError, 0x10000D}));
    all.push_back(Make(1, devices::OpenedOut{0x7000007U, fds->Next()}));
    all.push_back(Make(1, devices::Stopping{}));
    return all;
  }
};

// Each interface is at version 1 with a limit of 512 bytes to a packet.
void TestInterfacesAreVersionOneOf512Bytes() {
  EXPECT(devices::kMinVersion == 1 && devices::kMaxVersion == 1);
  EXPECT(devices::kMaxSize == 512);
  EXPECT(processes::kMinVersion == 1 && processes::kMaxVersion == 1);
  EXPECT(processes::kMaxSize == 512);
}

void TestDevicesLimits() {
  devices::Open open{0, "x"};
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

struct Processes {
  static constexpr const char *kName = "processes";
  using Hello = processes::Hello;
  static constexpr std::size_t kMaxSize = processes::kMaxSize;
  static auto DecodeFirst(Incoming &&incoming) {
    return processes::DecodeFromCore(std::move(incoming));
  }
  static auto DecodeSecond(Incoming &&incoming) {
    return processes::DecodeFromHelper(std::move(incoming));
  }
  static std::optional<std::uint16_t> Agree(const Hello &hello) {
    return processes::Agree(hello);
  }
  static const char *Side(int side) { return side == 0 ? "core" : "helper"; }

  static std::vector<Sample> Samples(Descriptors *fds) {
    std::vector<Sample> all;
    all.push_back(Make(0, processes::Hello{1, 1}));
    all.push_back(
        Make(0, processes::Claim{{{4321}, {55}}, {{77}, {2147483647}}}));
    all.push_back(Make(0, processes::StartWorkerOut{fds->Next(), fds->Next()}));
    all.push_back(Make(0, processes::StartApp{"Solibre"}));
    all.push_back(Make(0, processes::Signal{4321, 15}));
    all.push_back(Make(1, processes::Hello{1, 1}));
    all.push_back(
        Make(1, processes::Reply{processes::ReplyStatus::kError, 0x10000D}));
    all.push_back(
        Make(1, processes::Ended{4321, processes::EndedHow::kGone, 0}));
    all.push_back(Make(1, processes::Stopping{}));
    return all;
  }
};

// A claim of two lists of `count` processes each, every pid `pid`.
processes::Claim ClaimOf(std::size_t count, std::int32_t pid) {
  const std::vector<processes::Process> list(count, processes::Process{pid});
  return processes::Claim{list, list};
}

void TestProcessesLimits() {
  EXPECT(Allowed<Processes>(processes::Claim{}));
  EXPECT(Allowed<Processes>(ClaimOf(1, 1)));
  EXPECT(Allowed<Processes>(ClaimOf(16, 2147483647)));
  EXPECT(!Allowed<Processes>(ClaimOf(17, 5)));
  EXPECT(!Allowed<Processes>(ClaimOf(1, 0)));
  EXPECT(!Allowed<Processes>(ClaimOf(1, -1)));
  // One list over the limit, the other within it.
  processes::Claim long_workers = ClaimOf(16, 5);
  long_workers.workers.push_back(processes::Process{6});
  EXPECT(!Allowed<Processes>(long_workers));
  processes::Claim long_apps = ClaimOf(16, 5);
  long_apps.apps.push_back(processes::Process{6});
  EXPECT(!Allowed<Processes>(long_apps));
  processes::Claim zero_app = ClaimOf(2, 5);
  zero_app.apps.back().pid = 0;
  EXPECT(!Allowed<Processes>(zero_app));
  processes::StartApp start{Text(64)};
  EXPECT(Allowed<Processes>(start));
  start.title = Text(65);
  EXPECT(!Allowed<Processes>(start));
  start.title.clear();
  EXPECT(!Allowed<Processes>(start));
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

struct Worker {
  static constexpr const char *kName = "worker";
  using Hello = worker::Hello;
  static constexpr std::size_t kMaxSize = worker::kMaxSize;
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
    all.push_back(Make(0, worker::Hello{1, 1}));
    all.push_back(Make(0, worker::Start{0xFFFFFFF3U}));
    all.push_back(Make(
        0,
        worker::ThemeOut{{fds->Next(), 40000}, ThemeVariant::kDark, 512, 2}));
    all.push_back(Make(0, worker::FontOut{fds->Next()}));
    all.push_back(Make(0, worker::Variant{ThemeVariant::kLight}));
    all.push_back(Make(
        0, worker::Pointer{1, PointerKind::kPress, Button::kLeft, -256, 512}));
    all.push_back(Make(0, worker::Key{2, 0x1000041, "\xC3\xA9", true}));
    all.push_back(Make(0, worker::Focus{2, true}));
    all.push_back(Make(0, worker::Close{2}));
    all.push_back(Make(0, worker::Sync{0xDEADBEEFU}));
    all.push_back(Make(0, worker::Release{0x7FFFFF04U}));
    all.push_back(Make(1, worker::Hello{1, 1}));
    all.push_back(Make(1, worker::Synced{0xDEADBEEFU}));
    all.push_back(Make(1, worker::Window{0x7FFFFF02U, "Title", 320, 200}));
    all.push_back(Make(1, worker::WindowGone{2}));
    all.push_back(Make(
        1,
        worker::BufferOut{2, 0x7FFFFF04U, {fds->Next(), 4096}, 32, 32, 128}));
    all.push_back(
        Make(1, worker::Frame{2, 0x7FFFFF04U, {worker::Rect{0, 0, 32, 32}}}));
    all.push_back(Make(1, worker::AppGone{}));
    return all;
  }
};

worker::ThemeOut ValidTheme(Descriptors *fds) {
  return {{fds->Next(), 1}, worker::ThemeVariant::kLight, 256, 1};
}

worker::BufferOut ValidBuffer(Descriptors *fds) {
  return {1, 1, {fds->Next(), 4}, 1, 1, 4};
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
  const worker::Pointer pointer{1, worker::PointerKind::kMotion,
                                worker::Button::kNone, 0, 0};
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

void TestWorkerKeyAndWindowLimits() {
  worker::Key key{1, 0, Text(32), false};
  EXPECT(Allowed<Worker>(key));
  key.text = Text(33);
  EXPECT(!Allowed<Worker>(key));
  key.text = std::string("a\0", 2);
  EXPECT(!Allowed<Worker>(key));
  worker::Window window{1, Text(128), 64, 64};
  EXPECT(Allowed<Worker>(window));
  window.title = Text(129);
  EXPECT(!Allowed<Worker>(window));
  window = {1, "", 4096, 4096};
  EXPECT(Allowed<Worker>(window));
  window.width = 63;
  EXPECT(!Allowed<Worker>(window));
  window.width = 4097;
  EXPECT(!Allowed<Worker>(window));
  window.width = 64;
  window.height = 63;
  EXPECT(!Allowed<Worker>(window));
  window.height = 4097;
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
  const worker::Rect rect{0, 0, 1, 1};
  worker::Frame frame{1, 1, std::vector<worker::Rect>(16, rect)};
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
}

// ---------------------------------------------------------------- app

struct App {
  static constexpr const char *kName = "app";
  using Hello = app::Hello;
  static constexpr std::size_t kMaxSize = app::kMaxSize;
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
    all.push_back(Make(0, app::Hello{1, 1}));
    all.push_back(Make(0, app::Join{0xFFFFFFF3U}));
    all.push_back(Make(0, app::CreateWindow{2, "Title", 320, 200}));
    all.push_back(Make(0, app::DestroyWindow{2}));
    all.push_back(Make(
        0, app::NodeAdd{2, 0x7FFFFF01U, 0x7FFFFF00U, app::NodeKind::kText}));
    all.push_back(Make(0, app::SetBox{2, 0, 0, 0, 10, 10, "r", "l", "fill",
                                      "border", 2, "radius", true}));
    all.push_back(
        Make(0, app::SetText{2, 1, 1, 2, 30, 8, "r", "l", "Hello", "font.body",
                             "colour", app::TextAlign::kCentre}));
    all.push_back(
        Make(0, app::SetSurfaceOut{
                    2, 2, 0, 0, 8, 8, "r", "l", {fds->Next(), 256}, 8, 8, 32}));
    all.push_back(Make(0, app::SetRegion{2, 3, 0, 0, 8, 8, "r", "l"}));
    all.push_back(Make(0, app::NodeRemove{2, 3}));
    all.push_back(Make(0, app::Commit{}));
    all.push_back(Make(1, app::Hello{1, 1}));
    all.push_back(Make(1, app::Session{0xFFFFFFF3U}));
    all.push_back(
        Make(1, app::Region{2, 0x7FFFFF03U, app::RegionKind::kClicked}));
    all.push_back(Make(1, app::Key{2, 0x1000061, "a", true}));
    all.push_back(Make(1, app::Focus{2, false}));
    all.push_back(Make(1, app::Close{2}));
    return all;
  }
};

app::SetBox ValidBox() {
  return {1, 0, 0, 0, 0, 0, "", "", "", "", 0, "", false};
}

void TestAppWindowLimits() {
  app::CreateWindow window{1, "x", 64, 64};
  EXPECT(Allowed<App>(window));
  window.title = Text(128);
  EXPECT(Allowed<App>(window));
  window.title = Text(129);
  EXPECT(!Allowed<App>(window));
  window.title.clear();
  EXPECT(!Allowed<App>(window));
  window = {kIdMax, "x", 4096, 4096};
  EXPECT(Allowed<App>(window));
  window.window = 0;
  EXPECT(!Allowed<App>(window));
  window.window = kIdMax + 1;
  EXPECT(!Allowed<App>(window));
  window = {1, "x", 63, 64};
  EXPECT(!Allowed<App>(window));
  window = {1, "x", 64, 4097};
  EXPECT(!Allowed<App>(window));
  EXPECT(!Allowed<App>(app::DestroyWindow{0}));
  EXPECT(!Allowed<App>(app::Region{0, 0, app::RegionKind::kPressed}));
}

void TestAppNodeIdLimits() {
  EXPECT(Allowed<App>(app::NodeAdd{1, 1, 0, app::NodeKind::kBox}));
  EXPECT(Allowed<App>(app::NodeAdd{1, kIdMax, kIdMax, app::NodeKind::kBox}));
  EXPECT(!Allowed<App>(app::NodeAdd{1, kIdMax + 1, 0, app::NodeKind::kBox}));
  EXPECT(!Allowed<App>(app::NodeAdd{1, 1, kIdMax + 1, app::NodeKind::kBox}));
  EXPECT(!Allowed<App>(app::NodeAdd{0, 1, 0, app::NodeKind::kBox}));
  EXPECT(!Allowed<App>(app::NodeRemove{1, kIdMax + 1}));
  EXPECT(Allowed<App>(app::NodeRemove{1, 0}));
  EXPECT(!Allowed<App>(app::SetRegion{1, kIdMax + 1, 0, 0, 0, 0, "", ""}));
  EXPECT(Allowed<App>(app::Session{0}));
  EXPECT(Allowed<App>(app::Join{0xFFFFFFFFU}));
}

void TestAppBoxLimits() {
  app::SetBox box = ValidBox();
  EXPECT(Allowed<App>(box));
  box.x = 8192;
  box.y = 8192;
  box.width = 8192;
  box.height = 8192;
  EXPECT(Allowed<App>(box));
  box.x = -1;
  EXPECT(!Allowed<App>(box));
  box = ValidBox();
  box.height = 8193;
  EXPECT(!Allowed<App>(box));
  box = ValidBox();
  box.role = Text(32);
  box.label = Text(256);
  box.fill = Text(64);
  box.border = Text(64);
  box.radius = Text(64);
  box.border_width = 64;
  EXPECT(Allowed<App>(box));
  box.role = Text(33);
  EXPECT(!Allowed<App>(box));
  box.role.clear();
  box.label = Text(257);
  EXPECT(!Allowed<App>(box));
  box.label.clear();
  box.fill = Text(65);
  EXPECT(!Allowed<App>(box));
  box.fill.clear();
  box.border_width = 65;
  EXPECT(!Allowed<App>(box));
}

void TestAppTextAndRegionLimits() {
  app::SetText text{1,          1,        0,        0,
                    0,          0,        "",       "",
                    Text(1024), Text(64), Text(64), app::TextAlign::kStart};
  EXPECT(Allowed<App>(text));
  text.text = Text(1025);
  EXPECT(!Allowed<App>(text));
  text.text.clear();
  text.font = Text(65);
  EXPECT(!Allowed<App>(text));
  text.font.clear();
  text.colour = Text(65);
  EXPECT(!Allowed<App>(text));
  EXPECT(!Allowed<App>(app::SetRegion{1, 1, 0, 0, 0, 0, Text(33), ""}));
  EXPECT(!Allowed<App>(app::SetRegion{1, 1, 0, 0, 0, 0, "", Text(257)}));
  EXPECT(!Allowed<App>(app::SetRegion{1, 1, 0, 8193, 0, 0, "", ""}));
}

app::SetSurfaceOut ValidSurface(Descriptors *fds) {
  return {1, 1, 0, 0, 0, 0, "", "", {fds->Next(), 4}, 1, 1, 4};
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

// The interface speaks version 1: a peer whose range holds it agrees, any
// other gives no common version.
template <typename T>
void CheckAgreement() {
  EXPECT(T::Agree(typename T::Hello{1, 1}) == 1);
  EXPECT(T::Agree(typename T::Hello{0, 9}) == 1);
  EXPECT(!T::Agree(typename T::Hello{2, 3}).has_value());
  EXPECT(!T::Agree(typename T::Hello{0, 0}).has_value());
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
  CheckInterface<Seat>();
  CheckInterface<Devices>();
  CheckInterface<Processes>();
  CheckInterface<Worker>();
  CheckInterface<App>();
  TestSeatLimits();
  TestSeatDescriptorsAreRequired();
  TestInterfacesAreVersionOneOf512Bytes();
  TestDevicesLimits();
  TestDevicesDescriptorIsRequired();
  TestProcessesLimits();
  TestProcessesDescriptorsAreRequired();
  TestWorkerThemeLimits();
  TestWorkerIdLimits();
  TestWorkerKeyAndWindowLimits();
  TestWorkerBufferAndFrameLimits();
  TestWorkerDamageLimits();
  TestAppWindowLimits();
  TestAppNodeIdLimits();
  TestAppBoxLimits();
  TestAppTextAndRegionLimits();
  TestAppSurfaceLimits();
  CheckText<Seat>(
      [](const std::string &text) { return Encode(seat::Open{0, text}); });
  CheckText<Devices>(
      [](const std::string &text) { return Encode(devices::Open{0, text}); });
  CheckText<Processes>([](const std::string &text) {
    return Encode(processes::StartApp{text});
  });
  CheckText<Worker>([](const std::string &text) {
    return Encode(worker::Window{1, text, kSmallestWindow, kSmallestWindow});
  });
  CheckText<App>([](const std::string &text) {
    return Encode(app::CreateWindow{1, text, kSmallestWindow, kSmallestWindow});
  });
  // The tests run one after another, and the folder only says where a
  // developer's run writes.
  // NOLINTNEXTLINE(concurrency-mt-unsafe)
  const char *folder = std::getenv("WRITE_SEEDS");  // flawfinder: ignore
  if (folder != nullptr) {
    WriteSeeds<Seat>(folder);
    WriteSeeds<Devices>(folder);
    WriteSeeds<Processes>(folder);
    WriteSeeds<Worker>(folder);
    WriteSeeds<App>(folder);
  }
  return check_status();
}
