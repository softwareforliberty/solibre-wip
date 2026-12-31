// Covers: scene-workers R21, R22, R26, R33; toolkit-demo R7, R11, R16, R18,
// R19; canvas-slider R26
//
// The worker's sandboxed session, in a child process under the real
// allow-list and as a user with no privileges: a window drawn into shared
// buffers, a redraw on `variant`, a reconnect that rescales and so makes new
// memfds and sizes new faces after the sandbox, the end of the app, and the
// calls the argument rule kills, 256 surfaces of a large image in one commit,
// and the analyses of the Unicode edge, which run under the filter once the
// port is built. This kind is built without the
// sanitizers, whose runtimes make calls the list does not hold.
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <fstream>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/child_process.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "../../socket_client.h"
#include "../core/placed.h"
#include "../sys/script.h"
#include "core/worker.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/text_check.h"
#include "scene/text_rope.h"
#include "shared/sealed.h"
#include "shared/transport.h"
#include "sys/buffers.h"
#include "sys/core_channel.h"
#include "sys/driver.h"
#include "sys/loop.h"
#include "sys/output.h"
#include "sys/process.h"
#include "sys/reconnect.h"
#include "sys/sandbox.h"
#include "text/unicode.h"

// The ids, sizes and statuses are the cases' own, and `syscall` is variadic in
// its C declaration: the calls are the allow-list's to judge.
// NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg,cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::BaseDirection;
using solibre::display::Buffers;
using solibre::display::ConnectWithLimit;
using solibre::display::CoreChannel;
using solibre::display::Driver;
using solibre::display::EnterSandbox;
using solibre::display::Loop;
using solibre::display::Output;
using solibre::display::PrintLine;
using solibre::display::Unicode;
using solibre::display::Worker;
using solibre::display::testing::Added;
using solibre::display::testing::FixedWindow;
using solibre::display::testing::Is;
using solibre::display::testing::MakeSocketPair;
using solibre::display::testing::NextToCore;
using solibre::display::testing::Placed;
using solibre::display::testing::SendHandshake;
using solibre::display::testing::SendTo;
using solibre::display::testing::SocketPair;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;

// The user a sandboxed child runs as when the test runs as root.
constexpr ::uid_t kNobody = 65534;
// How long a case waits for the worker's next message, in 100 ms waits.
constexpr int kWaits = 30;
constexpr int kWaitMs = 100;

// The unprivileged user and no core file, as the helper starts a worker.
void DropPrivileges() {
  const struct rlimit none {
    .rlim_cur = 0, .rlim_max = 0
  };
  ::setrlimit(RLIMIT_CORE, &none);
  if ((::geteuid() == 0) &&
      (::setgroups(0, nullptr) != 0 || ::setgid(kNobody) != 0 ||
       ::setuid(kNobody) != 0)) {
    ::_exit(14);
  }
}

// The worker's own order (R21), over its real parts, in the child: the first
// handshake, the loop's watches, the sandbox, then the loop. It never returns.
[[noreturn]] void RunWorker(SocketPair app, SocketPair core, int listener,
                            ::uid_t display_uid) {
  app.peer.Reset();
  core.peer.Reset();
  CoreChannel channel;
  channel.Use(std::move(core.mine));
  Buffers buffers(channel);
  Output output(std::move(app.mine), channel, buffers);
  // The text port is built before the sandbox, as main builds it.
  Unicode unicode;
  Worker worker(output, unicode);
  Driver driver(worker, output, channel, PrintLine);
  if (!driver.Start()) {
    ::_exit(10);
  }
  auto epoll = solibre::display::MakeEpoll();
  if (!epoll) {
    ::_exit(11);
  }
  Loop loop(*std::move(epoll), channel, driver);
  driver.Attach(loop, listener, display_uid);
  if (!loop.WatchApp(output.AppFd()) || !loop.WatchCore() ||
      !loop.WatchListener(listener)) {
    ::_exit(12);
  }
  DropPrivileges();
  if (!EnterSandbox()) {
    ::_exit(13);
  }
  ::_exit(loop.Run());
}

// The next message of the type the worker sent on the descriptor, waiting for
// it and passing over the others.
template <typename Type>
bool Await(int fd) {
  for (int waited = 0; waited < kWaits; ++waited) {
    while (const auto message = NextToCore(fd)) {
      if (Is<Type>(message)) {
        return true;
      }
    }
    pollfd poll_fd{.fd = fd, .events = POLLIN, .revents = 0};
    ::poll(&poll_fd, 1, kWaitMs);
  }
  return false;
}

// How a child ended: its exit status, or -signal. A child still running after
// the wait is killed, so that a failure is reported and never hangs.
int Wait(::pid_t child) {
  return solibre::testing::WaitForChild(child, kWaits, kWaitMs);
}

// A worker over fresh socket pairs, forked after its core has done the
// handshake, with the app's Hello and Join sent; `body` talks to it by the
// peers of `app` and `core` and learns its pid.
template <typename Body>
void WithWorker(const ScratchTree &tree, Body body) {
  SocketPair app = MakeSocketPair();
  SocketPair core = MakeSocketPair();
  const auto listener =
      solibre::display::BindReconnect(tree.Root(), ::getpid());
  Expect(listener.has_value());
  if (!listener) {
    return;
  }
  SendHandshake(core.peer.Get(), true);
  const ::pid_t child = ::fork();
  Expect(child >= 0);
  if (child == 0) {
    RunWorker(std::move(app), std::move(core), listener->Get(), ::getuid());
  }
  app.mine.Reset();
  core.mine.Reset();
  SendTo(app.peer.Get(), app::Hello{.min_version = 13, .max_version = 13});
  SendTo(app.peer.Get(), app::Join{3});
  body(app, core, child);
}

// The core's descriptor, once the worker has sent the two buffers of its
// window.
int AwaitBuffers(const SocketPair &core) {
  const int to_core = core.peer.Get();
  Expect(Await<worker::Buffer>(to_core));
  Expect(Await<worker::Buffer>(to_core));
  return to_core;
}

// The app goes and the core closes the last window, and the worker ends well.
void EndTheWorker(SocketPair &app, int to_core, ::pid_t child) {
  app.peer.Reset();
  Expect(Await<worker::AppGone>(to_core));
  SendTo(to_core, worker::Close{1});
  Expect(Await<worker::WindowGone>(to_core));
  const int status = Wait(child);
  Expect(status == 0, "the worker ended with " + std::to_string(status));
}

void TestASandboxedWorkerDrawsRedrawsRescalesAndEnds(const ScratchTree &tree) {
  WithWorker(tree, [&](SocketPair &app, SocketPair &core, ::pid_t child) {
    // A window is drawn into two buffers sent as descriptors, and a frame.
    SendTo(app.peer.Get(), app::CreateWindow{.window = 1,
                                             .title = "t",
                                             .width = 100,
                                             .height = 80,
                                             .min_width = 64,
                                             .min_height = 64,
                                             .resizable = true});
    // Text that needs every fallback face (Arabic, Hebrew, Thai, an emoji) is
    // laid out and drawn under the filter: the faces are sized, shaped and
    // masked after the sandbox is entered.
    SendTo(app.peer.Get(), Added(5, app::NodeKind::kText));
    auto text = Placed<app::SetText>(5, 0, 0, 90, 60);
    text.text =
        "ab \xD8\xA7\xD9\x84\xD8\xB9 \xD7\x90\xD7\x91 \xE0\xB8\x81\xE0\xB8\xB2 "
        "\xF0\x9F\x98\x80 end of the line, wrapped";
    text.colour = "button.text";
    text.wrap = app::TextWrap::kWords;
    SendTo(app.peer.Get(), text);
    SendTo(app.peer.Get(), app::Commit{});
    const int to_core = AwaitBuffers(core);
    Expect(Await<worker::Frame>(to_core));

    // A variant redraws the window in full.
    SendTo(to_core, worker::Variant{.variant = worker::ThemeVariant::kDark});
    Expect(Await<worker::Frame>(to_core));

    // A resize makes new buffers, new memfds, under the filter, and a frame of
    // the new size.
    SendTo(to_core, worker::Resize{.window = 1, .width = 120, .height = 90});
    Expect(Await<worker::Resized>(to_core));
    Expect(Await<worker::Buffer>(to_core));
    Expect(Await<worker::Buffer>(to_core));
    Expect(Await<worker::Frame>(to_core));

    // The core is lost and a new one connects: its theme is at another scale,
    // so the worker makes new buffers, with faces sized after the sandbox.
    core.peer.Reset();
    const UniqueFd client =
        ConnectWithLimit(tree.Root() + '/' + std::to_string(::getpid()));
    Expect(client.Valid());
    // fcntl is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    ::fcntl(client.Get(), F_SETFL, O_NONBLOCK);
    Expect(Await<worker::Hello>(client.Get()));
    SendHandshake(client.Get(), false, 512);
    Expect(Await<worker::Buffer>(client.Get()));
    Expect(Await<worker::Frame>(client.Get()));

    // The app goes, and the core closes the last window: the worker ends.
    app.peer.Reset();
    Expect(Await<worker::AppGone>(client.Get()));
    SendTo(client.Get(), worker::Close{1});
    Expect(Await<worker::WindowGone>(client.Get()));
    Expect(Wait(child) == 0);
  });
}

// The next frame the worker sent on the descriptor, waiting for it.
std::optional<worker::Frame> AwaitFrame(int fd) {
  for (int waited = 0; waited < kWaits; ++waited) {
    while (const auto message = NextToCore(fd)) {
      if (const auto *frame = std::get_if<worker::Frame>(&*message)) {
        return *frame;
      }
    }
    pollfd poll_fd{.fd = fd, .events = POLLIN, .revents = 0};
    ::poll(&poll_fd, 1, kWaitMs);
  }
  return std::nullopt;
}

// Covers: toolkit-demo R46: the worker reads its clock and waits on its loop
// with a timeout under the filter, so a window with an animation gets frames
// on its own, with no message from the app, each into a released buffer.
void TestASandboxedWorkerPacesAnAnimationWithItsClock(const ScratchTree &tree) {
  WithWorker(tree, [&](SocketPair &app, SocketPair &core, ::pid_t child) {
    SendTo(app.peer.Get(), FixedWindow(100, 80));
    SendTo(app.peer.Get(), Added(5, app::NodeKind::kBox));
    auto box = Placed<app::SetBox>(5, 0, 0, 20, 20);
    box.container.fill = "accent";
    SendTo(app.peer.Get(), box);
    SendTo(app.peer.Get(), app::Animate{.window = 1,
                                        .node = 5,
                                        .property = app::Property::kOpacity,
                                        .from = "0",
                                        .to = "255",
                                        .duration = "200",
                                        .easing = app::Easing::kLinear,
                                        .repeat = 0,
                                        .alternate = true});
    SendTo(app.peer.Get(), app::Commit{});
    const int to_core = core.peer.Get();
    // Each frame is shown and its buffer released, and the next comes by
    // itself.
    for (int frames = 0; frames < 3; ++frames) {
      const auto frame = AwaitFrame(to_core);
      Expect(frame.has_value(), "no frame " + std::to_string(frames));
      if (!frame) {
        break;
      }
      SendTo(to_core, worker::Release{frame->buffer});
    }
    EndTheWorker(app, to_core, child);
  });
}

// Covers: toolkit-demo R22, R28, R34, R35: a field is clicked and typed in,
// with Shift held and its repeats, and the caret's blink and the edit's
// glyphs are made under the filter, so the worker still answers a variant
// with a frame after them.
void TestASandboxedWorkerTakesTypingInAField(const ScratchTree &tree) {
  WithWorker(tree, [&](SocketPair &app, SocketPair &core, ::pid_t child) {
    SendTo(app.peer.Get(), FixedWindow(200, 80));
    SendTo(app.peer.Get(), Added(5, app::NodeKind::kField));
    auto field = Placed<app::SetField>(5, 10, 10, 160, 36);
    field.placeholder = "Type something";
    field.font = "font.body";
    field.colour = "text.body";
    field.max_length = 100;
    field.item.enabled = true;
    SendTo(app.peer.Get(), field);
    SendTo(app.peer.Get(), app::Commit{});
    const int to_core = AwaitBuffers(core);
    const auto first = AwaitFrame(to_core);
    Expect(first.has_value());
    if (!first) {
      return;
    }
    SendTo(to_core, worker::Release{first->buffer});

    constexpr std::int32_t kMiddleX = 90 * 256;
    constexpr std::int32_t kMiddleY = 28 * 256;
    constexpr std::uint32_t kShift = 0xffe1;
    SendTo(to_core, worker::Focus{.window = 1, .focused = true});
    SendTo(to_core, worker::Pointer{.window = 1,
                                    .kind = worker::PointerKind::kPress,
                                    .button = worker::Button::kLeft,
                                    .x = kMiddleX,
                                    .y = kMiddleY});
    SendTo(to_core, worker::Pointer{.window = 1,
                                    .kind = worker::PointerKind::kRelease,
                                    .button = worker::Button::kLeft,
                                    .x = kMiddleX,
                                    .y = kMiddleY});
    SendTo(to_core,
           worker::Key{
               .window = 1, .keysym = kShift, .text = "", .pressed = true});
    SendTo(to_core, worker::Key{.window = 1,
                                .keysym = kShift,
                                .text = "",
                                .pressed = true,
                                .repeat = true});
    SendTo(
        to_core,
        worker::Key{.window = 1, .keysym = 0x48, .text = "H", .pressed = true});
    SendTo(to_core,
           worker::Key{
               .window = 1, .keysym = 0x48, .text = "H", .pressed = false});
    SendTo(to_core,
           worker::Key{
               .window = 1, .keysym = kShift, .text = "", .pressed = false});
    SendTo(
        to_core,
        worker::Key{.window = 1, .keysym = 0x65, .text = "e", .pressed = true});
    SendTo(to_core,
           worker::Key{
               .window = 1, .keysym = 0x65, .text = "e", .pressed = false});
    SendTo(to_core,
           worker::Key{
               .window = 1, .keysym = 0xff51, .text = "", .pressed = true});
    SendTo(to_core,
           worker::Key{
               .window = 1, .keysym = 0xff51, .text = "", .pressed = false});
    // The worker answers a variant with a frame, so it did not end on any of
    // it.
    SendTo(to_core, worker::Variant{.variant = worker::ThemeVariant::kDark});
    bool framed = false;
    for (int tries = 0; tries < 10 && !framed; ++tries) {
      const auto frame = AwaitFrame(to_core);
      if (frame) {
        framed = true;
        SendTo(to_core, worker::Release{frame->buffer});
      }
    }
    Expect(framed, "no frame after the typing");
    EndTheWorker(app, to_core, child);
  });
}

// Which of the worker's Unicode analyses gave a wrong answer, as a status, or 0
// when they all gave the right sizes.
int AnalysesStatus(Unicode &unicode, const std::string &text) {
  const auto paragraph = unicode.Bidi(text, BaseDirection::kAuto);
  const std::array sizes{
      unicode.LineBreaks(text).size() == text.size(),
      unicode.Graphemes(text).size() == text.size() + 1,
      !unicode.Words(text).empty(),
      paragraph.levels.size() == text.size(),
      !unicode.Reorder(paragraph, 0, text.size()).empty(),
      unicode.Scripts(text).size() == text.size(),
  };
  int status = 30;
  for (const bool right : sizes) {
    ++status;
    if (!right) {
      return status;
    }
  }
  return 0;
}

// The analyses run in a child under the real allow-list. The child builds its
// port and allocates before it enters, as main does: glibc's first allocation
// asks for random bytes with a call the list does not hold, which musl's
// allocator, on the target, never makes.
int RunAnalyses() {
  const ::pid_t child = ::fork();
  Expect(child >= 0);
  if (child == 0) {
    Unicode unicode;
    // Longer than a string keeps in itself, so that it allocates now.
    const std::string text =
        "ab, \xD8\xA7\xD9\x84 \xD7\x90 e\xCC\x81 \xE4\xB8\xAD, "
        "the first allocation of a child is before the filter\n";
    DropPrivileges();
    if (!EnterSandbox()) {
      ::_exit(13);
    }
    ::_exit(AnalysesStatus(unicode, text));
  }
  return Wait(child);
}

void TestTheUnicodeAnalysesRunUnderTheSandbox() {
  const int status = RunAnalyses();
  Expect(status == 0, "the analyses ended with " + std::to_string(status));
}

// The check that a text area's text is text, run for the first time in a child
// under the real allow-list: it picks its path there, and a function-local
// static would ask the C++ runtime for the thread's id with a call the list
// does not hold (text-editor R2, R10).
int RunTextCheck() {
  const ::pid_t child = ::fork();
  Expect(child >= 0);
  if (child == 0) {
    const std::string text =
        "Hello\nsecond line, \xD8\xA7\xD9\x84 \xE4\xB8\xAD";
    DropPrivileges();
    if (!EnterSandbox()) {
      ::_exit(13);
    }
    const bool valid = solibre::display::scene::IsText(text);
    const bool invalid = solibre::display::scene::IsText("bad \xFF byte");
    // And a text made and edited, whose memory comes from the default
    // allocator the first time it is asked for.
    const auto rope = solibre::display::scene::TextRope::FromBytes(text);
    const auto edited = rope ? rope->Replace(0, 5, "Bye") : rope;
    const bool held = rope && edited && edited->Size() == text.size() - 2;
    ::_exit(valid && !invalid && held ? 0 : 40);
  }
  return Wait(child);
}

void TestTheTextCheckRunsUnderTheSandbox() {
  const int status = RunTextCheck();
  Expect(status == 0, "the text check ended with " + std::to_string(status));
}

// What a child does under the allow-list: the call with its arguments, whose
// result it ends with.
enum class Call { kSeals, kSetOwner, kSetSignal, kSetFlags };

int Run(Call call) {
  const ::pid_t child = ::fork();
  Expect(child >= 0);
  if (child == 0) {
    const int fd = ::memfd_create("probe", MFD_ALLOW_SEALING);
    if (fd < 0) {
      ::_exit(20);
    }
    DropPrivileges();
    if (!EnterSandbox()) {
      ::_exit(13);
    }
    switch (call) {
      case Call::kSeals:
        ::_exit(::syscall(SYS_fcntl, fd, F_GET_SEALS) >= 0 ? 0 : 21);
      case Call::kSetOwner:
        ::syscall(SYS_fcntl, fd, F_SETOWN, 1);
        break;
      case Call::kSetSignal:
        ::syscall(SYS_fcntl, fd, F_SETSIG, 1);
        break;
      case Call::kSetFlags:
        ::syscall(SYS_fcntl, fd, F_SETFL, 0);
        break;
    }
    ::_exit(22);
  }
  return Wait(child);
}

void TestFcntlRunsOnlyToReadAndAddSeals() {
  Expect(Run(Call::kSeals) == 0);
  Expect(Run(Call::kSetOwner) == -SIGSYS);
  Expect(Run(Call::kSetSignal) == -SIGSYS);
  Expect(Run(Call::kSetFlags) == -SIGSYS);
}

// The pieces of a large image: 16 by 16 of them, each 256 pixels square.
constexpr std::uint32_t kPieces = 256;
constexpr std::uint32_t kPieceSide = 256;
constexpr std::uint32_t kPiecesBox = 4;
constexpr std::uint32_t kFirstPiece = 10;

// Sends the message, waiting while the socket is full, as a real app does.
template <typename Message>
void SendWaiting(int fd, const Message &message) {
  const auto packet = Encode(message);
  Expect(packet.has_value());
  if (!packet) {
    return;
  }
  while (true) {
    const auto sent = solibre::display::Send(fd, *packet);
    if (sent) {
      return;
    }
    pollfd poll_fd{.fd = fd, .events = POLLOUT, .revents = 0};
    if (sent.error() != EAGAIN || ::poll(&poll_fd, 1, kWaits * kWaitMs) <= 0) {
      Expect(false, "send failed: errno " + std::to_string(sent.error()));
      return;
    }
  }
}

// A sealed memfd of one piece's pixels, every byte `shade`.
app::Memfd PiecePixels(std::uint8_t shade) {
  constexpr std::size_t kBytes = std::size_t{kPieceSide} * kPieceSide * 4;
  auto sealed = solibre::display::MakeSealed(kBytes);
  Expect(sealed.has_value());
  app::Memfd memfd;
  if (sealed) {
    std::ranges::fill(std::span(sealed->mapping.Data(), kBytes),
                      std::byte{shade});
    memfd.fd = std::move(sealed->fd);
    memfd.bytes = kBytes;
  }
  return memfd;
}

// The surface of a piece, shown `zoom` times its size, with no pixels, which
// keeps those it holds.
app::SetSurfaceOut Piece(std::uint32_t piece, int zoom) {
  const int side = static_cast<int>(kPieceSide) * zoom;
  auto surface = Placed<app::SetSurfaceOut>(
      kFirstPiece + piece, static_cast<int>(piece % 16) * side,
      static_cast<int>(piece / 16) * side, side, side);
  surface.pixel_width = kPieceSide;
  surface.pixel_height = kPieceSide;
  surface.stride = kPieceSide * 4;
  return surface;
}

// Sends the piece with pixels of its own, all `shade`, and closes their
// descriptor once it is sent.
void SendPixels(int app, app::SetSurfaceOut surface, std::uint8_t shade) {
  const app::Memfd pixels = PiecePixels(shade);
  surface.pixels = {.fd = pixels.fd.Get(), .bytes = pixels.bytes};
  SendWaiting(app, surface);
}

// Commits what was sent, sees the frame and releases its buffer, and prints
// how long the frame took from the commit.
void CommitAndShow(int app, int core, const std::string &what) {
  const auto begin = std::chrono::steady_clock::now();
  SendWaiting(app, app::Commit{});
  const auto frame = AwaitFrame(core);
  const std::chrono::duration<double, std::milli> taken =
      std::chrono::steady_clock::now() - begin;
  Expect(frame.has_value(), "no frame after " + what);
  if (frame) {
    std::println("pieces: {}: {:.1f} ms from commit to frame", what,
                 taken.count());
    SendTo(core, worker::Release{frame->buffer});
  }
}

// The most memory the process has held, as the kernel counts it.
std::string PeakMemory(::pid_t process) {
  std::ifstream status("/proc/" + std::to_string(process) + "/status");
  for (std::string line; std::getline(status, line);) {
    if (line.starts_with("VmHWM:")) {
      return line;
    }
  }
  return {};
}

// Covers: canvas-slider R26: 256 surfaces of 64 MiB in all, with a descriptor
// each, in one commit; then each resized with no pixels, and one's pixels
// changed, and no commit refused.
void TestASandboxedWorkerTakes256PiecesInOneCommit(const ScratchTree &tree) {
  WithWorker(tree, [&](SocketPair &app, SocketPair &core, ::pid_t child) {
    const int to_app = app.peer.Get();
    SendTo(to_app, FixedWindow(1280, 800));
    SendTo(to_app, Added(kPiecesBox, app::NodeKind::kBox));
    SendTo(to_app, Placed<app::SetBox>(kPiecesBox, 0, 0, 4096, 4096));
    for (std::uint32_t i = 0; i < kPieces; ++i) {
      SendWaiting(to_app,
                  Added(kFirstPiece + i, app::NodeKind::kSurface, kPiecesBox));
      SendPixels(to_app, Piece(i, 1), static_cast<std::uint8_t>(i));
    }
    const int to_core = core.peer.Get();
    CommitAndShow(to_app, to_core, "256 new pieces");
    for (const int zoom : {2, 4, 8}) {
      SendWaiting(to_app, Placed<app::SetBox>(kPiecesBox, 0, 0, 4096 * zoom,
                                              4096 * zoom));
      for (std::uint32_t i = 0; i < kPieces; ++i) {
        SendWaiting(to_app, Piece(i, zoom));
      }
      CommitAndShow(to_app, to_core, std::to_string(zoom * 100) + "%");
    }
    SendPixels(to_app, Piece(0, 8), 200);
    CommitAndShow(to_app, to_core, "one piece's pixels");
    std::println("pieces: the worker's {}", PeakMemory(child));
    EndTheWorker(app, to_core, child);
  });
}

}  // namespace
// NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg,cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main(int argc, char **argv) {
  TestFcntlRunsOnlyToReadAndAddSeals();
  TestTheUnicodeAnalysesRunUnderTheSandbox();
  TestTheTextCheckRunsUnderTheSandbox();
  RunTreeCases(argc, argv,
               {TestASandboxedWorkerDrawsRedrawsRescalesAndEnds,
                TestASandboxedWorkerPacesAnAnimationWithItsClock,
                TestASandboxedWorkerTakesTypingInAField,
                TestASandboxedWorkerTakes256PiecesInOneCommit});
  return check_status();
}
