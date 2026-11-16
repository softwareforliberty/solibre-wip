// Covers: scene-workers R17, R18, R19, R34, R35, R37, R41
//
// The model over a fake output, mapper and shaper: the 16-app limit, the
// worker started for each app, each message a worker sends, the buffers and
// frames, and a window closed, gone or left without a worker.
#include "core/display_model.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../../drawing/fixtures.h"
#include "core/pixels.h"
#include "core/scene.h"
#include "core/seat_queue.h"
#include "core/session.h"
#include "core/windows.h"
#include "drawing/draw_list.h"
#include "protocol/seat.h"
#include "protocol/worker.h"

// The ids, sizes and times are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AppId;
using solibre::display::CoreMessage;
using solibre::display::CoreOutput;
using solibre::display::DisplayModel;
using solibre::display::DrawImage;
using solibre::display::PixelLease;
using solibre::display::PixelMapper;
using solibre::display::PixelSize;
using solibre::display::PixelView;
using solibre::display::ScreenGeometry;
using solibre::display::SeatPurpose;
using solibre::display::SignalsWorker;
using solibre::display::StartsWorker;
using solibre::display::WindowKey;
using solibre::display::WorkerId;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::SampleTheme;
namespace seat = solibre::display::protocol::seat;
namespace worker = solibre::display::protocol::worker;

// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// Plain records of what the fakes were told.
struct Sent {
  WorkerId worker = 0;
  CoreMessage message;
};

struct Requested {
  SeatPurpose purpose;
  seat::Signal signal;
};

class FakeOutput final : public CoreOutput {
 public:
  void Send(WorkerId id, const CoreMessage &message) override {
    sent.push_back({id, message});
  }
  void SendTheme(WorkerId id) override { themes.push_back(id); }
  std::expected<void, int> StartWorker(AppId app, WorkerId id) override {
    if (fail_start) {
      return std::unexpected(12);
    }
    starts.emplace_back(app, id);
    return {};
  }
  void Request(SeatPurpose purpose, const seat::Signal &signal) override {
    requests.push_back({purpose, signal});
  }
  void CloseApp(AppId app) override { closed.push_back(app); }
  void Print(const std::string &line) override { printed.push_back(line); }
  bool WriteRecord(const std::string &text) override {
    records.push_back(text);
    return true;
  }
  [[nodiscard]] std::string Reason(int error) const override {
    return "error " + std::to_string(error);
  }

  // The messages of type T sent so far.
  template <typename T>
  [[nodiscard]] std::vector<T> Of() const {
    std::vector<T> found;
    for (const Sent &item : sent) {
      if (const auto *message = std::get_if<T>(&item.message)) {
        found.push_back(*message);
      }
    }
    return found;
  }

  std::vector<Sent> sent;
  std::vector<WorkerId> themes;
  std::vector<std::pair<AppId, WorkerId>> starts;
  std::vector<Requested> requests;
  std::vector<AppId> closed;
  std::vector<std::string> printed;
  std::vector<std::string> records;
  bool fail_start = false;
};

// A mapping that says when it is let go.
class FakeLease final : public PixelLease {
 public:
  FakeLease(int *alive, const PixelSize &size)
      : alive_(alive),
        pixels_(static_cast<std::size_t>(size.stride) *
                static_cast<std::size_t>(size.height)),
        size_(size) {
    ++*alive_;
  }
  ~FakeLease() override { --*alive_; }
  FakeLease(const FakeLease &) = delete;
  FakeLease &operator=(const FakeLease &) = delete;
  FakeLease(FakeLease &&) = delete;
  FakeLease &operator=(FakeLease &&) = delete;
  [[nodiscard]] PixelView View() const override {
    return {pixels_, size_.width, size_.height, size_.stride / 4};
  }

 private:
  int *alive_;
  std::vector<std::uint32_t> pixels_;
  PixelSize size_;
};

class FakeMapper final : public PixelMapper {
 public:
  std::expected<std::unique_ptr<PixelLease>, std::string> Map(
      worker::Memfd &&
          pixels,  // NOLINT(cppcoreguidelines-rvalue-reference-param-not-moved)
      const PixelSize &size) override {
    static_cast<void>(pixels);
    if (fail) {
      return std::unexpected("cannot map");
    }
    return std::make_unique<FakeLease>(&alive, size);
  }

  int alive = 0;
  bool fail = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// A model over the fakes, with each worker at pid 100 plus its id.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
class Rig {
 public:
  Rig()
      : model(ScreenGeometry{1280, 800, 1}, SampleTheme(), shaper, mapper,
              output) {}

  // An app that connects and is adopted, and its worker, started with the
  // helper's reply and sent its `hello`.
  WorkerId Connect(std::int32_t peer) {
    const auto app = model.OnAppConnection(peer);
    CHECK(app.has_value());
    model.OnAppAdopted(app.value_or(0), 0);
    const WorkerId id = output.starts.back().second;
    model.OnSeatReply(StartsWorker{id},
                      seat::Reply{seat::ReplyStatus::kOk,
                                  static_cast<std::uint32_t>(100 + id)},
                      0);
    model.OnWorker(id, worker::Hello{1, 1}, 0);
    return id;
  }

  void Open(WorkerId id, std::uint32_t window, std::int64_t now = 0) {
    model.OnWorker(id, worker::Window{window, "w", 200, 100}, now);
  }

  void Buffer(WorkerId id, std::uint32_t window, std::uint32_t buffer) {
    worker::Buffer message;
    message.window = window;
    message.buffer = buffer;
    message.width = 200;
    message.height = 100;
    message.stride = 800;
    model.OnWorker(id, std::move(message), 0);
  }

  void Frame(WorkerId id, std::uint32_t window, std::uint32_t buffer,
             const worker::Rect &damage = {0, 0, 10, 10}) {
    model.OnWorker(id, worker::Frame{window, buffer, {damage}}, 0);
  }

  FakeShaper shaper{1};
  FakeMapper mapper;
  FakeOutput output;
  DisplayModel model;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

bool HasImage(const solibre::display::Frame &frame) {
  return std::ranges::any_of(frame.list, [](const auto &command) {
    return std::holds_alternative<DrawImage>(command);
  });
}

// Draws a frame the way the loop does, and tells the model it was shown.
solibre::display::Frame Draw(Rig &rig, std::size_t buffer) {
  auto frame = rig.model.BuildFrame(buffer);
  rig.model.FrameShown(buffer);
  return frame;
}

void TestTheSeventeenthConnectionIsRefused() {
  Rig rig;
  for (std::int32_t peer = 1; peer <= 16; ++peer) {
    CHECK(rig.model.OnAppConnection(peer).has_value());
  }
  CHECK(!rig.model.OnAppConnection(17).has_value());
  CHECK(rig.model.AppCount() == 16);
}

void TestAnAdoptedAppStartsItsWorker() {
  Rig rig;
  const auto app = rig.model.OnAppConnection(5);
  rig.model.OnAppAdopted(app.value_or(0), 0);
  CHECK(rig.output.starts.size() == 1);
  CHECK(rig.output.starts.at(0).first == app);
  CHECK(rig.model.WorkerCount() == 1);
  CHECK(rig.output.closed.empty());
}

void TestAWorkerThatCannotBeStartedIsAnErrorReply() {
  Rig rig;
  rig.output.fail_start = true;
  const auto app = rig.model.OnAppConnection(5);
  rig.model.OnAppAdopted(app.value_or(0), 0);
  CHECK(rig.output.printed ==
        std::vector<std::string>{
            "display-core: cannot start a worker: error 12"});
  CHECK(rig.output.closed == std::vector<AppId>{app.value_or(0)});
  CHECK(rig.model.AppCount() == 0);
  CHECK(rig.model.WorkerCount() == 0);
}

void TestTheHelpersErrorReplyClosesTheAppToo() {
  Rig rig;
  const auto app = rig.model.OnAppConnection(5);
  rig.model.OnAppAdopted(app.value_or(0), 0);
  rig.model.OnSeatReply(StartsWorker{rig.output.starts.at(0).second},
                        seat::Reply{seat::ReplyStatus::kError, 12}, 0);
  CHECK(rig.output.printed ==
        std::vector<std::string>{
            "display-core: cannot start a worker: error 12"});
  CHECK(rig.output.closed == std::vector<AppId>{app.value_or(0)});
  CHECK(rig.model.AppCount() == 0);
  CHECK(rig.model.WorkerCount() == 0);
}

void TestTheOpeningMessagesAreOneSendWithOneSync() {
  Rig rig;
  const auto app = rig.model.OnAppConnection(5);
  rig.model.OnAppAdopted(app.value_or(0), 0);
  const WorkerId id = rig.output.starts.at(0).second;
  CHECK(rig.output.sent.empty());
  rig.model.OnSeatReply(StartsWorker{id},
                        seat::Reply{seat::ReplyStatus::kOk, 321}, 50);
  CHECK(rig.output.Of<worker::Hello>().size() == 1);
  CHECK(rig.output.Of<worker::Start>().at(0).session == 0);
  CHECK(rig.output.themes == std::vector<WorkerId>{id});
  CHECK(rig.output.Of<worker::Sync>().size() == 1);
  CHECK(rig.output.Of<worker::Sync>().at(0).serial == 1);
}

void TestAMessageBeforeHelloIsAProtocolError() {
  Rig rig;
  const auto app = rig.model.OnAppConnection(5);
  rig.model.OnAppAdopted(app.value_or(0), 0);
  const WorkerId id = rig.output.starts.at(0).second;
  rig.model.OnSeatReply(StartsWorker{id},
                        seat::Reply{seat::ReplyStatus::kOk, 321}, 0);
  rig.model.OnWorker(id, worker::Synced{1}, 0);
  CHECK(rig.output.printed ==
        std::vector<std::string>{
            "display-core: worker 321: first message is not hello"});
  CHECK(rig.output.requests.size() == 1);
  CHECK(rig.output.requests.at(0).signal.pid == 321);
  CHECK(rig.output.requests.at(0).signal.signal == 9);
  CHECK(
      std::holds_alternative<SignalsWorker>(rig.output.requests.at(0).purpose));
}

void TestHelloWithNoCommonVersionIsAProtocolError() {
  Rig rig;
  const auto app = rig.model.OnAppConnection(5);
  rig.model.OnAppAdopted(app.value_or(0), 0);
  const WorkerId id = rig.output.starts.at(0).second;
  rig.model.OnSeatReply(StartsWorker{id},
                        seat::Reply{seat::ReplyStatus::kOk, 321}, 0);
  rig.model.OnWorker(id, worker::Hello{2, 3}, 0);
  CHECK(
      rig.output.printed ==
      std::vector<std::string>{"display-core: worker 321: no common version"});
  CHECK(rig.output.requests.size() == 1);
}

void TestAProtocolErrorKillsTheWorkerOnce() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.model.OnWorker(id, worker::WindowGone{9}, 0);
  rig.model.OnWorker(id, worker::WindowGone{9}, 0);
  CHECK(rig.output.printed.size() == 2);
  CHECK(rig.output.requests.size() == 1);
}

void TestAWindowIsPlacedRaisedFocusedAndDamaged() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  static_cast<void>(Draw(rig, 1));
  static_cast<void>(Draw(rig, 0));
  CHECK(!rig.model.WantsFrame());
  rig.Open(id, 1);
  const auto *window = rig.model.Windows().Find(WindowKey{1, 1});
  CHECK(window != nullptr);
  if (window == nullptr) {
    return;
  }
  CHECK(window->worker == id);
  CHECK(rig.model.Windows().Focused() == (WindowKey{1, 1}));
  CHECK(rig.output.Of<worker::Focus>().size() == 1);
  CHECK(rig.output.Of<worker::Focus>().at(0).focused);
  const auto frame = rig.model.BuildFrame(1);
  CHECK(frame.clip.Covers(solibre::display::FrameOf(window->content)));
}

void TestANewWindowTakesTheFocusFromTheOneThatHadIt() {
  Rig rig;
  const WorkerId first = rig.Connect(5);
  const WorkerId second = rig.Connect(6);
  rig.Open(first, 1);
  rig.Open(second, 1);
  const auto focus = rig.output.Of<worker::Focus>();
  CHECK(focus.size() == 3);
  CHECK(!focus.at(1).focused);
  CHECK(focus.at(2).focused);
  CHECK(rig.model.Windows().Focused() == (WindowKey{2, 1}));
}

void TestABufferIsMappedAndKeptByItsWorker() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.Buffer(id, 1, 1);
  CHECK(rig.mapper.alive == 1);
  rig.mapper.fail = true;
  rig.Buffer(id, 1, 2);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.printed.at(0) == "display-core: worker 101: cannot map");
}

void TestABufferThatBreaksALimitIsAProtocolError() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  worker::Buffer wrong;
  wrong.window = 1;
  wrong.buffer = 1;
  wrong.width = 100;
  wrong.height = 100;
  wrong.stride = 400;
  rig.model.OnWorker(id, std::move(wrong), 0);
  CHECK(rig.mapper.alive == 0);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.requests.size() == 1);
}

void TestAFrameIsShownFromTheNextFrameTheCoreDraws() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.Buffer(id, 1, 1);
  rig.Frame(id, 1, 1);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->shown == nullptr);
  CHECK(HasImage(rig.model.BuildFrame(1)));
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->shown != nullptr);
}

void TestAFrameWithNoDamageOnScreenIsShownAtOnce() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.Buffer(id, 1, 1);
  // The content box is 200 by 100; this damage is outside it.
  rig.Frame(id, 1, 1, worker::Rect{300, 300, 10, 10});
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->shown != nullptr);
}

void TestAFrameUnderAnotherWindowIsShownAtOnce() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.Buffer(id, 1, 1);
  rig.Open(id, 2);
  // Window 2 is 32 units down and right of window 1 and covers this part of
  // window 1's content box.
  rig.Frame(id, 1, 1, worker::Rect{40, 40, 10, 10});
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->shown != nullptr);
}

void TestALaterFrameReleasesAnEarlierOneNotYetShown() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.Buffer(id, 1, 1);
  rig.Buffer(id, 1, 2);
  rig.Frame(id, 1, 1);
  CHECK(rig.output.Of<worker::Release>().empty());
  rig.Frame(id, 1, 2);
  CHECK(rig.output.Of<worker::Release>().size() == 1);
  CHECK(rig.output.Of<worker::Release>().at(0).buffer == 1);
}

void TestAShownBufferIsReleasedWhenALaterFrameIsShown() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.Buffer(id, 1, 1);
  rig.Buffer(id, 1, 2);
  rig.Frame(id, 1, 1);
  static_cast<void>(Draw(rig, 1));
  CHECK(rig.output.Of<worker::Release>().empty());
  rig.Frame(id, 1, 2);
  static_cast<void>(Draw(rig, 0));
  CHECK(rig.output.Of<worker::Release>().size() == 1);
  CHECK(rig.output.Of<worker::Release>().at(0).buffer == 1);
  // The released buffer may be named in a `frame` again.
  rig.Frame(id, 1, 1);
  CHECK(rig.output.printed.empty());
}

void TestAWindowGoneRemovesItAndClosesItsBuffers() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.Buffer(id, 1, 1);
  rig.Frame(id, 1, 1);
  static_cast<void>(Draw(rig, 1));
  rig.model.OnWorker(id, worker::WindowGone{1}, 0);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1}) == nullptr);
  CHECK(rig.mapper.alive == 0);
  CHECK(!rig.model.Windows().Focused().has_value());
  CHECK(rig.model.WantsFrame());
}

void TestAWindowStillThereThreeSecondsAfterCloseIsRemoved() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.Open(id, 2);
  rig.model.OnTime(50);
  rig.model.CloseWindow(WindowKey{1, 1}, 100);
  CHECK(rig.output.Of<worker::Close>().size() == 1);
  CHECK(rig.output.Of<worker::Close>().at(0).window == 1);
  CHECK(rig.model.NextDeadline() == 3100);
  rig.model.OnTime(3099);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1}) != nullptr);
  rig.model.OnTime(3100);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1}) == nullptr);
  CHECK(rig.model.Windows().Find(WindowKey{1, 2}) != nullptr);
  CHECK(rig.output.requests.empty());
}

void TestARemovedWindowsBuffersAndFramesAreIgnored() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.Open(id, 2);
  rig.Buffer(id, 1, 1);
  rig.model.CloseWindow(WindowKey{1, 1}, 0);
  rig.model.OnTime(3000);
  CHECK(rig.mapper.alive == 0);
  rig.Buffer(id, 1, 2);
  rig.Frame(id, 1, 1);
  CHECK(rig.mapper.alive == 0);
  CHECK(rig.output.printed.empty());
  // Its `window-gone` is still accepted.
  rig.model.OnWorker(id, worker::WindowGone{1}, 0);
  CHECK(rig.output.printed.empty());
}

void TestTheLastWindowRemovedKillsTheWorkerQuietlyAndClosesTheCopy() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.model.CloseWindow(WindowKey{1, 1}, 0);
  rig.model.OnTime(3000);
  CHECK(rig.output.requests.size() == 1);
  CHECK(rig.output.requests.at(0).signal.pid == 101);
  CHECK(rig.output.requests.at(0).signal.signal == 9);
  CHECK(rig.output.closed == std::vector<AppId>{1});
  CHECK(rig.output.printed.empty());
}

void TestANoWindowLeftOfAWorkerThatSentAppGoneKillsIt() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.model.OnWorker(id, worker::AppGone{}, 0);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
  CHECK(rig.output.requests.empty());
  rig.model.OnWorker(id, worker::WindowGone{1}, 0);
  CHECK(rig.output.requests.size() == 1);
  CHECK(rig.output.closed == std::vector<AppId>{1});
}

void TestAppGoneWithNoWindowAtAllKillsAtOnce() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.model.OnWorker(id, worker::AppGone{}, 0);
  CHECK(rig.output.requests.size() == 1);
  CHECK(rig.output.closed == std::vector<AppId>{1});
}

void TestAQuietEndErasesTheAppAndMakesRoom() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.model.OnWorker(id, worker::AppGone{}, 0);
  CHECK(rig.model.AppCount() == 1);
  rig.model.OnEnded(seat::Ended{101, seat::EndedHow::kKilled, 9}, 10);
  CHECK(rig.model.AppCount() == 0);
  CHECK(rig.model.WorkerCount() == 0);
  CHECK(rig.output.printed.empty());
}

void TestTheRecordIsWrittenOnceAfterAChangeWithTheWorkersPid() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.model.OnTime(10);
  CHECK(rig.output.records.empty());
  rig.Open(id, 1);
  CHECK(rig.model.NextDeadline().has_value());
  rig.model.OnTime(20);
  CHECK(rig.output.records ==
        std::vector<std::string>{"101 1 40 72 200 100 1 ok w\n"});
  rig.model.OnTime(5000);
  CHECK(rig.output.records.size() == 1);
}

void TestACloseSentTwiceIsOneCloseAndKeepsTheFirstDeadline() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.Open(id, 2);
  rig.model.CloseWindow(WindowKey{1, 1}, 100);
  rig.model.CloseWindow(WindowKey{1, 1}, 2000);
  CHECK(rig.output.Of<worker::Close>().size() == 1);
  rig.model.OnTime(3100);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1}) == nullptr);
}

void TestAWindowGoneAfterACloseLeavesNothingWaiting() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.Open(id, 2);
  rig.model.OnTime(50);
  rig.model.CloseWindow(WindowKey{1, 1}, 100);
  rig.model.OnWorker(id, worker::WindowGone{1}, 150);
  // Only the record of the removal is left to write.
  rig.model.OnTime(2000);
  CHECK(!rig.model.NextDeadline().has_value());
}

void TestTheLastWindowGoneOfAWorkerWhoseAppIsThereKillsNothing() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.model.OnWorker(id, worker::WindowGone{1}, 0);
  CHECK(rig.output.requests.empty());
  CHECK(rig.output.closed.empty());
}

void TestAWorkerEndedByTheCoreIsNotKilledAndClosedTwice() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.model.OnWorker(id, worker::AppGone{}, 0);
  rig.model.OnWorker(id, worker::AppGone{}, 1);
  CHECK(rig.output.requests.size() == 1);
  CHECK(rig.output.closed.size() == 1);
}

void TestAnEndOfAWorkerTheCoreDidNotKillChangesNothingYet() {
  Rig rig;
  static_cast<void>(rig.Connect(5));
  rig.model.OnEnded(seat::Ended{101, seat::EndedHow::kExited, 0}, 10);
  CHECK(rig.model.AppCount() == 1);
  CHECK(rig.model.WorkerCount() == 1);
}

void TestAFramesDamageIsOffsetToTheWindowAndWanted() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.Buffer(id, 1, 1);
  static_cast<void>(Draw(rig, 1));
  static_cast<void>(Draw(rig, 0));
  CHECK(!rig.model.WantsFrame());
  rig.Frame(id, 1, 1, worker::Rect{10, 20, 30, 40});
  CHECK(rig.model.WantsFrame());
  const auto frame = rig.model.BuildFrame(1);
  CHECK(frame.clip.Covers({50, 92, 30, 40}));
  CHECK(frame.clip.Area() == 1200);
}

void TestAFocusChangeDamagesTheTitleBarOfTheWindowThatLostIt() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  static_cast<void>(Draw(rig, 1));
  static_cast<void>(Draw(rig, 0));
  rig.Open(id, 2);
  const auto frame = rig.model.BuildFrame(1);
  CHECK(frame.clip.Covers({40, 44, 200, 28}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheSeventeenthConnectionIsRefused();
  TestAnAdoptedAppStartsItsWorker();
  TestAWorkerThatCannotBeStartedIsAnErrorReply();
  TestTheHelpersErrorReplyClosesTheAppToo();
  TestTheOpeningMessagesAreOneSendWithOneSync();
  TestAMessageBeforeHelloIsAProtocolError();
  TestHelloWithNoCommonVersionIsAProtocolError();
  TestAProtocolErrorKillsTheWorkerOnce();
  TestAWindowIsPlacedRaisedFocusedAndDamaged();
  TestANewWindowTakesTheFocusFromTheOneThatHadIt();
  TestABufferIsMappedAndKeptByItsWorker();
  TestABufferThatBreaksALimitIsAProtocolError();
  TestAFrameIsShownFromTheNextFrameTheCoreDraws();
  TestAFrameWithNoDamageOnScreenIsShownAtOnce();
  TestAFrameUnderAnotherWindowIsShownAtOnce();
  TestALaterFrameReleasesAnEarlierOneNotYetShown();
  TestAShownBufferIsReleasedWhenALaterFrameIsShown();
  TestAWindowGoneRemovesItAndClosesItsBuffers();
  TestAWindowStillThereThreeSecondsAfterCloseIsRemoved();
  TestARemovedWindowsBuffersAndFramesAreIgnored();
  TestTheLastWindowRemovedKillsTheWorkerQuietlyAndClosesTheCopy();
  TestANoWindowLeftOfAWorkerThatSentAppGoneKillsIt();
  TestAppGoneWithNoWindowAtAllKillsAtOnce();
  TestAQuietEndErasesTheAppAndMakesRoom();
  TestTheRecordIsWrittenOnceAfterAChangeWithTheWorkersPid();
  TestACloseSentTwiceIsOneCloseAndKeepsTheFirstDeadline();
  TestAWindowGoneAfterACloseLeavesNothingWaiting();
  TestTheLastWindowGoneOfAWorkerWhoseAppIsThereKillsNothing();
  TestAWorkerEndedByTheCoreIsNotKilledAndClosedTwice();
  TestAnEndOfAWorkerTheCoreDidNotKillChangesNothingYet();
  TestAFramesDamageIsOffsetToTheWindowAndWanted();
  TestAFocusChangeDamagesTheTitleBarOfTheWindowThatLostIt();
  return check_status();
}
