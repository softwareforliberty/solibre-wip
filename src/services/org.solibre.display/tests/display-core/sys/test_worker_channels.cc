// Covers: scene-workers R6, R18, R19, R28, R35, R46
//
// The core's edge to its workers over socket pairs: the app connections it
// keeps, the channel and the helper request made for each worker and what
// they leave behind when one fails, the messages sent without waiting, the
// theme and fonts, at most 64 packets taken for a worker at a time, a channel
// that ends or sends what the decoder refuses, and the buffers it maps.
#include "sys/worker_channels.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../../../../../tests/support/cxx/failed_with.h"
#include "../../../../../../tests/support/cxx/open_path.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "../../socket_io.h"
#include "core/display_model.h"
#include "core/found_apps.h"
#include "core/pixels.h"
#include "core/process_queue.h"
#include "core/windows.h"
#include "kit/event_loop.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"
#include "protocol/worker.h"
#include "shared/sealed.h"
#include "shared/transport.h"
#include "sys/process_requests.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace {

using solibre::display::AppId;
using solibre::display::BundleRoot;
using solibre::display::CoreMessage;
using solibre::display::FoundApp;
using solibre::display::MakeSealed;
using solibre::display::MakeThemeParcel;
using solibre::display::PixelSize;
using solibre::display::ProcessPurpose;
using solibre::display::ProcessRequests;
using solibre::display::SignalsWorker;
using solibre::display::StartsApp;
using solibre::display::StartsBundle;
using solibre::display::StartsDesktop;
using solibre::display::StartsWorker;
using solibre::display::WorkerChannels;
using solibre::display::WorkerEvents;
using solibre::display::WorkerId;
using solibre::kit::EventLoop;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::testing::FailedWith;
using solibre::testing::ScratchTree;
namespace processes = solibre::display::protocol::processes;
namespace worker = solibre::display::protocol::worker;

// The helper, which keeps what it is asked, and refuses the title of an app
// when told to.
class FakeHelper final : public ProcessRequests {
 public:
  void StartWorker(const ProcessPurpose &purpose, UniqueFd app,
                   UniqueFd channel) override {
    purposes.push_back(purpose);
    apps.push_back(std::move(app));
    channels.push_back(std::move(channel));
  }
  void Signal(const ProcessPurpose &purpose,
              const processes::Signal &signal) override {
    signalled.emplace_back(purpose, signal);
  }

  std::expected<void, int> StartTestClient(const ProcessPurpose &purpose,
                                           const std::string &title) override {
    if (refuse != 0) {
      return std::unexpected(refuse);
    }
    started_apps.emplace_back(purpose, title);
    return {};
  }

  std::expected<void, int> StartBundle(const ProcessPurpose &purpose,
                                       processes::BundleRoot root,
                                       const std::string &folder,
                                       const std::string &entry,
                                       UniqueFd app) override {
    if (refuse != 0) {
      return std::unexpected(refuse);
    }
    bundles.push_back(
        {.purpose = purpose, .root = root, .path = folder + "/" + entry});
    bundle_ends.push_back(std::move(app));
    return {};
  }

  void StartDesktop(const ProcessPurpose &purpose, UniqueFd app) override {
    desktops.push_back(purpose);
    bundle_ends.push_back(std::move(app));
  }

  struct Bundle {
    ProcessPurpose purpose;
    processes::BundleRoot root;
    std::string path;
  };

  int refuse = 0;
  std::vector<std::pair<ProcessPurpose, std::string>> started_apps;
  std::vector<Bundle> bundles;
  std::vector<ProcessPurpose> desktops;
  /// The helper's ends of the connections made for bundles and the desktop.
  std::vector<UniqueFd> bundle_ends;
  std::vector<ProcessPurpose> purposes;
  std::vector<UniqueFd> apps;
  std::vector<UniqueFd> channels;
  std::vector<std::pair<ProcessPurpose, processes::Signal>> signalled;
};

// The model, which keeps what it is told.
class FakeEvents final : public WorkerEvents {
 public:
  void OnWorker(WorkerId id, worker::FromWorker message,
                std::int64_t now) override {
    messages.emplace_back(id, std::move(message));
    last_time = now;
    if (after_worker) {
      after_worker();
    }
  }
  void OnProtocolError(WorkerId id, const std::string &problem) override {
    errors.emplace_back(id, problem);
  }
  void OnChannelClosed(WorkerId id) override { closed.push_back(id); }
  void OnBatchEnd(WorkerId id) override { batch_ends.push_back(id); }

  // Whether the message at `index` is a `Message`.
  template <typename Message>
  [[nodiscard]] bool Is(std::size_t index) const {
    return Get<Message>(index) != nullptr;
  }
  // The message at `index` if it is a `Message`.
  template <typename Message>
  [[nodiscard]] const Message *Get(std::size_t index) const {
    return index < messages.size()
               ? std::get_if<Message>(&messages.at(index).second)
               : nullptr;
  }

  std::vector<std::pair<WorkerId, worker::FromWorker>> messages;
  std::vector<std::pair<WorkerId, std::string>> errors;
  std::vector<WorkerId> closed;
  std::vector<WorkerId> batch_ends;
  std::int64_t last_time = 0;
  // What the model does while it is given a message, such as closing the
  // channel the message came on.
  std::function<void()> after_worker;
};

constexpr std::string_view kThemeText = "theme { }";
constexpr std::uint32_t kScale = 384;

std::vector<UniqueFd> Fonts(int count) {
  std::vector<UniqueFd> fonts;
  for (int index = 0; index < count; ++index) {
    auto buffer = MakeSealed(16);
    Expect(buffer.has_value());
    std::memset(buffer->mapping.Data(), 'a' + index, 16);
    fonts.push_back(std::move(buffer->fd));
  }
  return fonts;
}

solibre::display::ThemeParcel Parcel(int fonts = 2) {
  auto parcel = MakeThemeParcel(kThemeText, kScale, Fonts(fonts));
  Expect(parcel.has_value());
  return *std::move(parcel);
}

// A pair of connected sockets.
std::pair<UniqueFd, UniqueFd> Pair() {
  std::array<int, 2> ends{-1, -1};
  Expect(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, ends.data()) ==
         0);
  return {UniqueFd(ends[0]), UniqueFd(ends[1])};
}

// The lowest descriptor number not in use.
int LowestFree() {
  const int fd = ::dup(STDIN_FILENO);
  ::close(fd);
  return fd;
}

struct Rig {
  explicit Rig(const ScratchTree &place, int fonts = 2)
      : loop(MakeLoop()),
        channels(helper, *loop, Parcel(fonts),
                 {.workers_folder = place.Root() + "/workers",
                  .record_folder = place.Root() + "/core",
                  .record_file = "windows",
                  .apps_file = "apps"}) {
    place.Dir("workers");
    place.Dir("core");
    channels.SetEvents(events);
  }

  static std::unique_ptr<EventLoop> MakeLoop() {
    auto made = EventLoop::Create();
    Expect(made.has_value());
    return made.has_value() ? std::move(*made) : nullptr;
  }

  // An app connection adopted, and its worker started; the worker's end of
  // the channel, as the helper holds it.
  int Start(AppId app, WorkerId id) {
    auto [ours, theirs] = Pair();
    channels.Adopt(app, std::move(ours));
    app_peers.push_back(std::move(theirs));
    Expect(channels.StartWorker(app, id).has_value());
    // The worker's end never waits in the tests, so a read finds nothing.
    const int fd = helper.channels.back().Get();
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    Expect(::fcntl(fd, F_SETFL, O_NONBLOCK) == 0);
    return fd;
  }

  std::unique_ptr<EventLoop> loop;
  FakeHelper helper;
  FakeEvents events;
  WorkerChannels channels;
  std::vector<UniqueFd> app_peers;
};

// Sends a worker message from the worker's end.
template <typename Message>
bool WorkerSends(int fd, const Message &message) {
  const auto packet = worker::Encode(message);
  Expect(packet.has_value());
  return packet.has_value() && solibre::display::Send(fd, *packet).has_value();
}

// A worker started for app 1 as worker 7, and its `hello`, sent from the
// worker's end; that end.
int StartAndGreet(Rig &rig) {
  const int fd = rig.Start(1, 7);
  Expect(WorkerSends(fd, worker::Hello{.min_version = 12, .max_version = 12}));
  return fd;
}

// The core's next message to a worker, from the worker's end, if it is a
// `Message`; nothing when none waits or it is another.
template <typename Message>
std::optional<Message> WorkerReceives(int fd) {
  auto packet = solibre::display::ReceivePacket(fd, worker::kMaxSize);
  if (!packet) {
    return std::nullopt;
  }
  auto message = worker::DecodeFromCore(std::move(*packet));
  if (!message.has_value() || !std::holds_alternative<Message>(*message)) {
    return std::nullopt;
  }
  return std::get<Message>(std::move(*message));
}

// Whether nothing waits to be read at the worker's end.
bool Quiet(int fd) {
  char byte = 0;
  return ::recv(fd, &byte, 1, MSG_PEEK | MSG_DONTWAIT) == -1 && errno == EAGAIN;
}

// The text of a sealed buffer the worker received.
std::string TextOf(const worker::Memfd &memfd) {
  const auto mapped = solibre::display::MapSealed(
      memfd.fd.Get(), memfd.bytes, solibre::display::Protection::kRead,
      solibre::display::kSealWrite);
  Expect(mapped.has_value());
  if (!mapped.has_value()) {
    return {};
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return {reinterpret_cast<const char *>(mapped->Data()), mapped->Size()};
}

// Lowers the limit on descriptors so that only `room` more can be made, and
// restores it when it goes out of scope.
class DescriptorLimit {
 public:
  explicit DescriptorLimit(int room) {
    Expect(::getrlimit(RLIMIT_NOFILE, &saved_) == 0);
    rlimit lowered = saved_;
    lowered.rlim_cur =
        static_cast<rlim_t>(LowestFree()) + static_cast<rlim_t>(room);
    Expect(::setrlimit(RLIMIT_NOFILE, &lowered) == 0);
  }
  ~DescriptorLimit() { ::setrlimit(RLIMIT_NOFILE, &saved_); }
  DescriptorLimit(const DescriptorLimit &) = delete;
  DescriptorLimit &operator=(const DescriptorLimit &) = delete;
  DescriptorLimit(DescriptorLimit &&) = delete;
  DescriptorLimit &operator=(DescriptorLimit &&) = delete;

 private:
  rlimit saved_{};
};

void TestAStartedWorkerHasAChannelAndAHelperRequestWithItsPurpose(
    const ScratchTree &place) {
  Rig rig(place);
  auto [ours, theirs] = Pair();
  rig.channels.Adopt(1, std::move(ours));
  Expect(rig.channels.AppCount() == 1);
  Expect(rig.channels.StartWorker(1, 7).has_value());
  Expect(rig.channels.ChannelCount() == 1);
  Expect(rig.helper.purposes.size() == 1);
  Expect(std::get<StartsWorker>(rig.helper.purposes.at(0)).worker == 7);
  Expect((solibre::testing::DescriptorFlags(rig.helper.channels.at(0).Get()) &
          FD_CLOEXEC) != 0);
}

void TestTheHelperGetsACopyOfTheAppAndTheCoreKeepsItsOwn(
    const ScratchTree &place) {
  Rig rig(place);
  auto [ours, theirs] = Pair();
  struct stat app_info {};
  Expect(::fstat(ours.Get(), &app_info) == 0);
  rig.channels.Adopt(1, std::move(ours));
  Expect(rig.channels.StartWorker(1, 7).has_value());
  const int copy = rig.helper.apps.at(0).Get();
  struct stat copy_info {};
  Expect(::fstat(copy, &copy_info) == 0);
  Expect(copy_info.st_ino == app_info.st_ino);
  Expect((solibre::testing::DescriptorFlags(copy) & FD_CLOEXEC) != 0);
  rig.helper.apps.clear();
  Expect(rig.channels.AppCount() == 1);
}

void TestAnAppNotAdoptedGivesNoWorker(const ScratchTree &place) {
  Rig rig(place);
  Expect(FailedWith(rig.channels.StartWorker(1, 7), EBADF));
  Expect(rig.helper.purposes.empty());
  Expect(rig.channels.ChannelCount() == 0);
}

void TestNoDescriptorsForTheChannelIsItsErrnoAndNothingAsked(
    const ScratchTree &place) {
  Rig rig(place);
  auto [ours, theirs] = Pair();
  rig.channels.Adopt(1, std::move(ours));
  const DescriptorLimit limit(0);
  const auto started = rig.channels.StartWorker(1, 7);
  Expect(FailedWith(started, EMFILE));
  Expect(rig.helper.purposes.empty());
  Expect(rig.channels.ChannelCount() == 0);
}

void TestNoDescriptorForTheAppCopyIsItsErrnoAndTheChannelIsClosed(
    const ScratchTree &place) {
  Rig rig(place);
  auto [ours, theirs] = Pair();
  rig.channels.Adopt(1, std::move(ours));
  const int free_before = LowestFree();
  {
    // Room for the two ends of the channel but not for the copy.
    const DescriptorLimit limit(2);
    Expect(FailedWith(rig.channels.StartWorker(1, 7), EMFILE));
  }
  Expect(rig.helper.purposes.empty());
  Expect(rig.channels.ChannelCount() == 0);
  Expect(LowestFree() == free_before);
}

void TestAMessageReachesTheWorkerAndOneForAnotherWorkerDoesNot(
    const ScratchTree &place) {
  Rig rig(place);
  const int first = rig.Start(1, 7);
  const int second = rig.Start(2, 8);
  rig.channels.Send(7, CoreMessage{worker::Start{
                           .session = 3, .desktop = false, .bundle = ""}});
  const auto got = WorkerReceives<worker::Start>(first);
  Expect(got.has_value() && got->session == 3);
  Expect(Quiet(second));
  // To a worker with no channel: nothing happens.
  rig.channels.Send(99, CoreMessage{worker::Start{
                            .session = 3, .desktop = false, .bundle = ""}});
}

void TestAMessageToAFullChannelIsDroppedAndNeverWaits(
    const ScratchTree &place) {
  Rig rig(place);
  const int fd = rig.Start(1, 7);
  constexpr int kSent = 100000;
  for (std::uint32_t serial = 0; serial < kSent; ++serial) {
    rig.channels.Send(7, CoreMessage{worker::Sync{serial}});
  }
  int received = 0;
  while (WorkerReceives<worker::Sync>(fd).has_value()) {
    ++received;
  }
  Expect(received > 0);
  Expect(received < kSent);
  // Once it is read, it takes messages again.
  rig.channels.Send(7, CoreMessage{worker::Start{
                           .session = 5, .desktop = false, .bundle = ""}});
  Expect(WorkerReceives<worker::Start>(fd).has_value());
}

// Covers: toolkit-demo R47: a send says whether the connection took the
// message, and it did not only when the channel was full.
void TestASendSaysWhetherTheChannelTookTheMessage(const ScratchTree &place) {
  Rig rig(place);
  const int fd = rig.Start(1, 7);
  Expect(rig.channels.Send(7, CoreMessage{worker::Resize{
                                  .window = 1, .width = 100, .height = 100}}));
  // A worker with no channel takes nothing, so what is for it is kept
  // (desktop R28).
  Expect(!rig.channels.Send(
      99, CoreMessage{
              worker::Start{.session = 3, .desktop = false, .bundle = ""}}));
  constexpr int kLimit = 100000;
  int refused_at = -1;
  for (int count = 0; count < kLimit && refused_at < 0; ++count) {
    if (!rig.channels.Send(7, CoreMessage{worker::Sync{0}})) {
      refused_at = count;
    }
  }
  Expect(refused_at > 0);
  // Once it is read, it takes messages again.
  while (WorkerReceives<worker::Sync>(fd).has_value()) {
  }
  Expect(rig.channels.Send(7, CoreMessage{worker::Resize{
                                  .window = 1, .width = 120, .height = 100}}));
}

void TestTheThemeIsSentSealedWithItsVariantAndScale(const ScratchTree &place) {
  Rig rig(place, 3);
  const int fd = rig.Start(1, 7);
  rig.channels.SendTheme(7, worker::ThemeVariant::kDark);
  const auto theme = WorkerReceives<worker::Theme>(fd);
  Expect(theme.has_value());
  if (!theme.has_value()) {
    return;
  }
  Expect(theme->variant == worker::ThemeVariant::kDark);
  Expect(theme->scale == kScale);
  Expect(theme->fonts == 3);
  Expect(TextOf(theme->text) == kThemeText);
}

void TestEachFontFollowsTheThemeInOrder(const ScratchTree &place) {
  Rig rig(place, 3);
  const int fd = rig.Start(1, 7);
  rig.channels.SendTheme(7, worker::ThemeVariant::kLight);
  Expect(WorkerReceives<worker::Theme>(fd).has_value());
  for (int index = 0; index < 3; ++index) {
    const auto font = WorkerReceives<worker::Font>(fd);
    Expect(font.has_value());
    char byte = 0;
    Expect(font.has_value() && ::pread(font->font.Get(), &byte, 1, 0) == 1);
    Expect(byte == 'a' + index);
  }
  Expect(Quiet(fd));
  // To a worker with no channel: nothing happens.
  rig.channels.SendTheme(99, worker::ThemeVariant::kLight);
}

void TestMessagesTheWorkerSendsAreGivenToTheModelInOrder(
    const ScratchTree &place) {
  Rig rig(place);
  const int fd = StartAndGreet(rig);
  Expect(WorkerSends(
      fd,
      worker::Window{.window = 4, .title = "w", .width = 200, .height = 100}));
  rig.channels.OnReadable(7);
  Expect(rig.events.messages.size() == 2);
  Expect(rig.events.errors.empty());
  Expect(rig.events.last_time > 0);
  Expect(rig.events.Is<worker::Hello>(0));
  const auto *window = rig.events.Get<worker::Window>(1);
  Expect(window != nullptr && window->title == "w");
  Expect(rig.events.messages.at(0).first == 7);
}

void TestADescriptorASentMessageCarriesIsGivenToTheModel(
    const ScratchTree &place) {
  Rig rig(place);
  const int fd = rig.Start(1, 7);
  auto pixels = MakeSealed(64);
  Expect(pixels.has_value());
  const auto buffer = worker::Encode(worker::BufferOut{
      .window = 4,
      .buffer = 9,
      .pixels = worker::BorrowedMemfd{.fd = pixels->fd.Get(), .bytes = 64},
      .width = 4,
      .height = 4,
      .stride = 16});
  Expect(buffer.has_value() && solibre::display::Send(fd, *buffer).has_value());
  rig.channels.OnReadable(7);
  const auto *got = rig.events.Get<worker::Buffer>(0);
  Expect(got != nullptr && got->pixels.fd.Valid() && got->buffer == 9);
}

void TestAtMostSixtyFourPacketsAreTakenForAWorkerAtATime(
    const ScratchTree &place) {
  Rig rig(place);
  const int fd = rig.Start(1, 7);
  for (std::uint32_t serial = 0; serial < 100; ++serial) {
    Expect(WorkerSends(fd, worker::Synced{serial}));
  }
  int after = 0;
  rig.channels.SetAfter([&after] { ++after; });
  rig.channels.OnReadable(7);
  Expect(rig.events.messages.size() == 64);
  Expect(after == 1);
  // The model is told once for each wakeup's messages (desktop R26).
  Expect(rig.events.batch_ends == std::vector<WorkerId>{7});
  rig.channels.OnReadable(7);
  Expect(rig.events.messages.size() == 100);
  Expect(after == 2);
  Expect(rig.events.batch_ends == (std::vector<WorkerId>{7, 7}));
  // Nothing more waits.
  rig.channels.OnReadable(7);
  Expect(rig.events.messages.size() == 100);
  Expect(rig.events.closed.empty());
}

void TestAWorkerThatHungUpIsToldOnceAndItsChannelIsClosed(
    const ScratchTree &place) {
  Rig rig(place);
  rig.Start(1, 7);
  rig.helper.channels.clear();
  rig.channels.OnReadable(7);
  Expect(rig.events.closed == std::vector<WorkerId>{7});
  Expect(rig.channels.ChannelCount() == 0);
  rig.channels.OnReadable(7);
  Expect(rig.events.closed.size() == 1);
}

void TestMessagesBeforeTheHangUpAreStillGiven(const ScratchTree &place) {
  Rig rig(place);
  StartAndGreet(rig);
  rig.helper.channels.clear();
  rig.channels.OnReadable(7);
  Expect(rig.events.messages.size() == 1);
  Expect(rig.events.closed == std::vector<WorkerId>{7});
}

void TestAChannelTheModelClosedWhileServedIsNotReadAgain(
    const ScratchTree &place) {
  Rig rig(place);
  const int fd = StartAndGreet(rig);
  Expect(WorkerSends(fd, worker::Synced{1}));
  rig.events.after_worker = [&rig] { rig.channels.CloseChannel(7); };
  rig.channels.OnReadable(7);
  // The second packet waits in a socket nobody reads, and the closed
  // descriptor's number is not read: no hang-up is told either.
  Expect(rig.events.messages.size() == 1);
  Expect(rig.events.closed.empty());
  Expect(rig.events.errors.empty());
  Expect(rig.channels.ChannelCount() == 0);
}

void TestAPacketTheDecoderRefusesIsAProtocolErrorAndEndsTheChannel(
    const ScratchTree &place) {
  Rig rig(place);
  const int fd = StartAndGreet(rig);
  const std::array<std::byte, 2> garbage{std::byte{0xEE}, std::byte{0x01}};
  Expect(::send(fd, garbage.data(), garbage.size(), MSG_NOSIGNAL) == 2);
  Expect(WorkerSends(fd, worker::Synced{1}));
  rig.channels.OnReadable(7);
  Expect(rig.events.messages.size() == 1);
  Expect(rig.events.errors.size() == 1);
  Expect(!rig.events.errors.empty() && rig.events.errors.at(0).first == 7 &&
         !rig.events.errors.at(0).second.empty());
  // The channel is closed, which is not the end the model is told of.
  Expect(rig.channels.ChannelCount() == 0);
  Expect(rig.events.closed.empty());
}

void TestAMessageOnlyTheCoreMaySendIsAProtocolError(const ScratchTree &place) {
  Rig rig(place);
  const int fd = rig.Start(1, 7);
  const auto packet = worker::Encode(
      worker::Start{.session = 1, .desktop = false, .bundle = ""});
  Expect(packet.has_value() && solibre::display::Send(fd, *packet).has_value());
  rig.channels.OnReadable(7);
  Expect(rig.events.messages.empty());
  Expect(rig.events.errors.size() == 1);
}

void TestNothingWaitingGivesNothing(const ScratchTree &place) {
  Rig rig(place);
  rig.Start(1, 7);
  rig.channels.OnReadable(7);
  rig.channels.OnReadable(99);
  Expect(rig.events.messages.empty());
  Expect(rig.events.errors.empty());
  Expect(rig.events.closed.empty());
  Expect(rig.channels.ChannelCount() == 1);
}

void TestTheLoopServesAChannelWhenItIsReadable(const ScratchTree &place) {
  Rig rig(place);
  const int fd = rig.Start(1, 7);
  rig.channels.SetAfter([&rig] { rig.loop->Stop(6); });
  Expect(WorkerSends(fd, worker::Hello{.min_version = 12, .max_version = 12}));
  Expect(rig.loop->Run() == 6);
  Expect(rig.events.messages.size() == 1);
}

void TestAChannelClosedIsNotServedAgainAndTheWorkerSeesTheEnd(
    const ScratchTree &place) {
  Rig rig(place);
  const int fd = rig.Start(1, 7);
  rig.channels.CloseChannel(7);
  Expect(rig.channels.ChannelCount() == 0);
  char byte = 0;
  Expect(::recv(fd, &byte, 1, 0) == 0);
  // One that is closed already, or never was, changes nothing.
  rig.channels.CloseChannel(7);
  rig.channels.CloseChannel(99);
}

void TestAClosedAppCopyEndsTheConnectionOnceTheHelpersCopyIsGone(
    const ScratchTree &place) {
  Rig rig(place);
  rig.Start(1, 7);
  rig.helper.apps.clear();
  Expect(Quiet(rig.app_peers.at(0).Get()));
  rig.channels.CloseApp(1);
  Expect(rig.channels.AppCount() == 0);
  char byte = 0;
  Expect(::recv(rig.app_peers.at(0).Get(), &byte, 1, 0) == 0);
  // The app is gone: a worker can't be started for it.
  Expect(FailedWith(rig.channels.StartWorker(1, 8), EBADF));
}

void TestARequestToSignalIsPassedToTheHelper(const ScratchTree &place) {
  Rig rig(place);
  rig.channels.Request(SignalsWorker{7},
                       processes::Signal{.pid = 101, .signal = 9});
  Expect(rig.helper.signalled.size() == 1);
  Expect(std::get<SignalsWorker>(rig.helper.signalled.at(0).first).worker == 7);
  Expect(rig.helper.signalled.at(0).second.pid == 101);
}

void TestATestClientIsAskedForWithItsEntryAndTitle(const ScratchTree &place) {
  Rig rig(place);
  Expect(rig.channels.StartTestClient(2, "Solibre").has_value());
  Expect(rig.helper.started_apps.size() == 1);
  Expect(std::get<StartsApp>(rig.helper.started_apps.at(0).first).entry == 2);
  Expect(rig.helper.started_apps.at(0).second == "Solibre");
  rig.helper.refuse = EINVAL;
  Expect(FailedWith(rig.channels.StartTestClient(3, "x"), EINVAL));
}

FoundApp TheFoundApp(BundleRoot root) {
  FoundApp found;
  found.id = "org.a.one";
  found.entry = "run";
  found.folder = "one.app";
  found.root = root;
  return found;
}

// Covers: desktop R7, R10
void TestABundleIsStartedOnAConnectionTheCoreMadeAndKeeps(
    const ScratchTree &place) {
  Rig rig(place);
  Expect(rig.channels.StartBundle(7, 4, TheFoundApp(BundleRoot::kMachine))
             .has_value());
  Expect(rig.channels.AppCount() == 1);
  Expect(rig.helper.bundles.size() == 1);
  const auto &bundle = rig.helper.bundles.at(0);
  Expect(std::get<StartsBundle>(bundle.purpose).index == 4);
  Expect(bundle.root == processes::BundleRoot::kMachine);
  Expect(bundle.path == "one.app/run");
  // The helper's end and the core's are two ends of one connection, which
  // closes on exec.
  Expect(rig.helper.bundle_ends.size() == 1);
  const int theirs = rig.helper.bundle_ends.at(0).Get();
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  Expect((::fcntl(theirs, F_GETFD) & FD_CLOEXEC) != 0);
  int type = 0;
  socklen_t size = sizeof type;
  // NOLINTNEXTLINE(misc-include-cleaner)
  Expect(::getsockopt(theirs, SOL_SOCKET, SO_TYPE, &type, &size) == 0 &&
         type == SOCK_SEQPACKET);
  Expect(::send(theirs, "x", 1, 0) == 1);
  // The edition's bundle is told apart.
  Expect(rig.channels.StartBundle(8, 5, TheFoundApp(BundleRoot::kEdition))
             .has_value());
  Expect(rig.helper.bundles.at(1).root == processes::BundleRoot::kEdition);
}

// Covers: desktop R13
void TestABundleTheHelperCannotBeAskedForLeavesNoConnection(
    const ScratchTree &place) {
  Rig rig(place);
  rig.helper.refuse = EINVAL;
  Expect(FailedWith(
      rig.channels.StartBundle(7, 4, TheFoundApp(BundleRoot::kMachine)),
      EINVAL));
  Expect(rig.channels.AppCount() == 0);
}

// Covers: desktop R11
void TestTheDesktopIsStartedOnAConnectionTheCoreMadeAndKeeps(
    const ScratchTree &place) {
  Rig rig(place);
  Expect(rig.channels.StartDesktop(9).has_value());
  Expect(rig.channels.AppCount() == 1);
  Expect(rig.helper.desktops.size() == 1);
  Expect(std::holds_alternative<StartsDesktop>(rig.helper.desktops.at(0)));
  Expect(rig.helper.bundle_ends.size() == 1);
}

// Covers: desktop R21
void TestTheAppsRecordReplacesItsFileAndSaysWhetherItWasWritten(
    const ScratchTree &place) {
  Rig rig(place);
  Expect(rig.channels.WriteAppsRecord("a 1 running 0 1\n"));
  Expect(rig.channels.WriteAppsRecord("b 2 starting 0 0\n"));
  const UniqueFd file(solibre::testing::OpenPath(
      (place.Root() + "/core/apps").c_str(), O_RDONLY));
  std::array<char, 32> text{};
  const ssize_t got = ::read(file.Get(), text.data(), text.size());
  Expect(got == 17);
  Expect(std::string(text.data(), 17) == "b 2 starting 0 0\n");
  Expect(::unlink((place.Root() + "/core/apps").c_str()) == 0);
  Expect(::rmdir((place.Root() + "/core").c_str()) == 0);
  Expect(!rig.channels.WriteAppsRecord("c\n"));
}

void TestTheReconnectSocketOfAnEndedWorkerIsRemoved(const ScratchTree &place) {
  Rig rig(place);
  place.File("workers/101");
  place.File("workers/102");
  rig.channels.RemoveReconnectSocket(101);
  struct stat info {};
  Expect(::stat((place.Root() + "/workers/101").c_str(), &info) != 0);
  Expect(::stat((place.Root() + "/workers/102").c_str(), &info) == 0);
  // One that is not there is no matter.
  rig.channels.RemoveReconnectSocket(101);
}

void TestTheRecordReplacesTheFileAndSaysWhetherItWasWritten(
    const ScratchTree &place) {
  Rig rig(place);
  Expect(rig.channels.WriteRecord("one\n"));
  Expect(rig.channels.WriteRecord("two\n"));
  const UniqueFd file(solibre::testing::OpenPath(
      (place.Root() + "/core/windows").c_str(), O_RDONLY));
  std::array<char, 16> text{};
  Expect(::read(file.Get(), text.data(), text.size()) == 4);
  Expect(std::string(text.data(), 4) == "two\n");
  Expect(::unlink((place.Root() + "/core/windows").c_str()) == 0);
  Expect(::rmdir((place.Root() + "/core").c_str()) == 0);
  Expect(!rig.channels.WriteRecord("three\n"));
}

void TestAReasonIsTheWordsOfTheErrno(const ScratchTree &place) {
  const Rig rig(place);
  Expect(rig.channels.Reason(ENOENT) == "No such file or directory");
}

void TestASealedBufferIsMappedForReadingWithItsSize(const ScratchTree &place) {
  Rig rig(place);
  auto buffer = MakeSealed(48);
  Expect(buffer.has_value());
  std::array<std::uint32_t, 12> source{};
  for (std::uint32_t index = 0; index < source.size(); ++index) {
    source.at(index) = 0x01000000 + index;
  }
  std::memcpy(buffer->mapping.Data(), source.data(), sizeof(source));
  auto lease =
      rig.channels.Map(worker::Memfd{.fd = std::move(buffer->fd), .bytes = 48},
                       PixelSize{.width = 3, .height = 3, .stride = 16});
  Expect(lease.has_value());
  if (!lease.has_value()) {
    return;
  }
  const auto view = (*lease)->View();
  Expect(view.width == 3);
  Expect(view.height == 3);
  Expect(view.stride == 4);
  Expect(view.pixels.size() == 12);
  Expect(view.pixels[5] == 0x01000005);
}

void TestABufferThatIsNotSealedIsRefused(const ScratchTree &place) {
  Rig rig(place);
  UniqueFd plain(::memfd_create("plain", 0));
  Expect(plain.Valid());
  Expect(::ftruncate(plain.Get(), 64) == 0);
  Expect(!rig.channels
              .Map(worker::Memfd{.fd = std::move(plain), .bytes = 64},
                   PixelSize{.width = 4, .height = 4, .stride = 16})
              .has_value());
}

void TestABufferTooSmallForItsSizeIsRefusedWithAProblem(
    const ScratchTree &place) {
  Rig rig(place);
  auto small = MakeSealed(32);
  Expect(small.has_value());
  const auto refused =
      rig.channels.Map(worker::Memfd{.fd = std::move(small->fd), .bytes = 32},
                       PixelSize{.width = 4, .height = 4, .stride = 16});
  Expect(!refused.has_value() && !refused.error().empty());
}

void TestAThemeParcelIsSealedAgainstWrites(const ScratchTree & /*place*/) {
  auto parcel = MakeThemeParcel(kThemeText, kScale, Fonts(1));
  Expect(parcel.has_value());
  if (!parcel.has_value()) {
    return;
  }
  Expect(parcel->bytes == kThemeText.size());
  Expect(parcel->scale == kScale);
  Expect(parcel->fonts.size() == 1);
  // The text can't be written, so no worker can change it for the others.
  Expect(::pwrite(parcel->text.Get(), "x", 1, 0) == -1);
}

void TestAThemeParcelsLimitsAreChecked(const ScratchTree & /*place*/) {
  Expect(FailedWith(MakeThemeParcel(std::string(65537, 'x'), kScale, Fonts(1)),
                    E2BIG));
  Expect(
      MakeThemeParcel(std::string(65536, 'x'), kScale, Fonts(1)).has_value());
  Expect(FailedWith(MakeThemeParcel("", kScale, Fonts(1)), EINVAL));
  Expect(FailedWith(MakeThemeParcel(kThemeText, kScale, Fonts(0)), EINVAL));
  Expect(FailedWith(MakeThemeParcel(kThemeText, kScale, Fonts(9)), EINVAL));
  Expect(MakeThemeParcel(kThemeText, kScale, Fonts(8)).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

int main(int argc, char **argv) {
  solibre::testing::RunTreeCases(
      argc, argv,
      {TestAStartedWorkerHasAChannelAndAHelperRequestWithItsPurpose,
       TestTheHelperGetsACopyOfTheAppAndTheCoreKeepsItsOwn,
       TestAnAppNotAdoptedGivesNoWorker,
       TestNoDescriptorsForTheChannelIsItsErrnoAndNothingAsked,
       TestNoDescriptorForTheAppCopyIsItsErrnoAndTheChannelIsClosed,
       TestAMessageReachesTheWorkerAndOneForAnotherWorkerDoesNot,
       TestAMessageToAFullChannelIsDroppedAndNeverWaits,
       TestASendSaysWhetherTheChannelTookTheMessage,
       TestTheThemeIsSentSealedWithItsVariantAndScale,
       TestEachFontFollowsTheThemeInOrder,
       TestMessagesTheWorkerSendsAreGivenToTheModelInOrder,
       TestADescriptorASentMessageCarriesIsGivenToTheModel,
       TestAtMostSixtyFourPacketsAreTakenForAWorkerAtATime,
       TestAWorkerThatHungUpIsToldOnceAndItsChannelIsClosed,
       TestMessagesBeforeTheHangUpAreStillGiven,
       TestAChannelTheModelClosedWhileServedIsNotReadAgain,
       TestAPacketTheDecoderRefusesIsAProtocolErrorAndEndsTheChannel,
       TestAMessageOnlyTheCoreMaySendIsAProtocolError,
       TestNothingWaitingGivesNothing,
       TestTheLoopServesAChannelWhenItIsReadable,
       TestAChannelClosedIsNotServedAgainAndTheWorkerSeesTheEnd,
       TestAClosedAppCopyEndsTheConnectionOnceTheHelpersCopyIsGone,
       TestARequestToSignalIsPassedToTheHelper,
       TestATestClientIsAskedForWithItsEntryAndTitle,
       TestABundleIsStartedOnAConnectionTheCoreMadeAndKeeps,
       TestABundleTheHelperCannotBeAskedForLeavesNoConnection,
       TestTheDesktopIsStartedOnAConnectionTheCoreMadeAndKeeps,
       TestTheAppsRecordReplacesItsFileAndSaysWhetherItWasWritten,
       TestTheReconnectSocketOfAnEndedWorkerIsRemoved,
       TestTheRecordReplacesTheFileAndSaysWhetherItWasWritten,
       TestAReasonIsTheWordsOfTheErrno,
       TestASealedBufferIsMappedForReadingWithItsSize,
       TestABufferThatIsNotSealedIsRefused,
       TestABufferTooSmallForItsSizeIsRefusedWithAProblem,
       TestAThemeParcelIsSealedAgainstWrites,
       TestAThemeParcelsLimitsAreChecked});
  return check_status();
}
