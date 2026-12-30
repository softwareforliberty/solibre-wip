// Covers: seat-helper-split R19, R20
// Covers: desktop R7, R8, R10, R11, R13, R17, R21, R22, R32, R33, R34, R35,
// R27, R28, R33, R39, R42, Startup file
// Covers: scene-workers R17, R18, R19, R28, R34, R35, R37, R39, R40, R41,
// R42, R44, R45, R46, R47
//
// The model over a fake output, mapper and shaper: the 16-app limit, the
// worker started for each app, each message a worker sends, the buffers and
// frames, a window closed, gone or left without a worker, input, the variant,
// the syncs and the watchdog.
#include "core/display_model.h"
#include "core/document_format.h"
#include "core/focus_rules.h"
#include "core/found_apps.h"
#include "core/frame_stats.h"

// jscpd:ignore-start (each file names the standard headers it uses)
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>
// jscpd:ignore-end

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "../startup_clients.h"
#include "core/input_events.h"
#include "core/messages.h"
#include "core/pixels.h"
#include "core/process_queue.h"
#include "core/scene.h"
#include "core/session.h"
#include "core/startup.h"
#include "core/variant_store.h"
#include "core/windows.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "protocol/processes.h"
#include "protocol/worker.h"

// The ids, sizes and times are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AppId;
using solibre::display::BundleRoot;
using solibre::display::Button;
using solibre::display::ColourRole;
using solibre::display::Connection;
using solibre::display::CoreMessage;
using solibre::display::CoreOutput;
using solibre::display::DisplayModel;
using solibre::display::DocumentFormat;
using solibre::display::DrawImage;
using solibre::display::FoundApp;
using solibre::display::FoundApps;
using solibre::display::InputEvent;
using solibre::display::KeyPress;
using solibre::display::KeyRelease;
using solibre::display::PixelLease;
using solibre::display::PixelMapper;
using solibre::display::PixelRect;
using solibre::display::PixelSize;
using solibre::display::PixelView;
using solibre::display::PointerAbsolute;
using solibre::display::PointerButton;
using solibre::display::ProcessPurpose;
using solibre::display::ScreenGeometry;
using solibre::display::Scroll;
using solibre::display::ScrollSource;
using solibre::display::SignalsApp;
using solibre::display::SignalsWorker;
using solibre::display::StackEntry;
using solibre::display::StartsApp;
using solibre::display::StartsBundle;
using solibre::display::StartsDesktop;
using solibre::display::StartsWorker;
using solibre::display::StartupEntry;
using solibre::display::Variant;
using solibre::display::VariantStore;
using solibre::display::WindowKey;
using solibre::display::WindowKind;
using solibre::display::WorkerEndedMessage;
using solibre::display::WorkerId;
using solibre::display::testing::Clients;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::SampleColour;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;
namespace processes = solibre::display::protocol::processes;
namespace worker = solibre::display::protocol::worker;

// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// Plain records of what the fakes were told.
struct Sent {
  WorkerId worker = 0;
  CoreMessage message;
};

struct Requested {
  ProcessPurpose purpose;
  processes::Signal signal;
};

class FakeOutput final : public CoreOutput {
 public:
  bool Send(WorkerId id, const CoreMessage &message) override {
    if (!accepting) {
      refused.push_back({.worker = id, .message = message});
      return false;
    }
    sent.push_back({.worker = id, .message = message});
    return true;
  }
  void SendTheme(WorkerId id, worker::ThemeVariant variant) override {
    themes.push_back(id);
    theme_variants.push_back(variant);
  }
  std::expected<void, int> StartWorker(AppId app, WorkerId id) override {
    if (fail_start) {
      return std::unexpected(12);
    }
    starts.emplace_back(app, id);
    return {};
  }
  void Request(ProcessPurpose purpose,
               const processes::Signal &signal) override {
    requests.push_back({.purpose = purpose, .signal = signal});
  }
  std::expected<void, int> StartTestClient(std::size_t entry,
                                           const std::string &title) override {
    if (fail_client != 0) {
      return std::unexpected(fail_client);
    }
    clients.emplace_back(entry, title);
    return {};
  }
  std::expected<void, int> StartBundle(AppId app, std::size_t index,
                                       const FoundApp &found) override {
    if (fail_bundle != 0) {
      return std::unexpected(fail_bundle);
    }
    bundles.push_back({.app = app, .index = index, .id = found.id});
    return {};
  }
  std::expected<void, int> StartDesktop(AppId app) override {
    if (fail_desktop != 0) {
      return std::unexpected(fail_desktop);
    }
    desktops.push_back(app);
    return {};
  }
  bool WriteAppsRecord(const std::string &text) override {
    app_records.push_back(text);
    return true;
  }
  void CloseApp(AppId app) override { closed.push_back(app); }
  void CloseChannel(WorkerId id) override { closed_channels.push_back(id); }
  void RemoveReconnectSocket(std::int32_t pid) override {
    removed_sockets.push_back(pid);
  }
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

  // The messages of type T sent to one worker.
  template <typename T>
  [[nodiscard]] std::vector<T> To(WorkerId id) const {
    std::vector<T> found;
    for (const Sent &item : sent) {
      if (const auto *message = std::get_if<T>(&item.message);
          message != nullptr && item.worker == id) {
        found.push_back(*message);
      }
    }
    return found;
  }

  std::vector<Sent> sent;
  /// The messages a worker's connection could not take, while it is not
  /// `accepting`.
  std::vector<Sent> refused;
  bool accepting = true;
  std::vector<WorkerId> themes;
  std::vector<worker::ThemeVariant> theme_variants;
  std::vector<WorkerId> closed_channels;
  std::vector<std::pair<AppId, WorkerId>> starts;
  std::vector<Requested> requests;
  std::vector<AppId> closed;
  std::vector<std::int32_t> removed_sockets;
  std::vector<std::string> printed;
  std::vector<std::string> records;
  bool fail_start = false;
  int fail_client = 0;
  std::vector<std::pair<std::size_t, std::string>> clients;
  // The connections made for found apps (the connection, the place in dock
  // order and the id) and for the desktop, and `core/apps` as written.
  struct Bundle {
    AppId app = 0;
    std::size_t index = 0;
    std::string id;
  };
  int fail_bundle = 0;
  int fail_desktop = 0;
  std::vector<Bundle> bundles;
  std::vector<AppId> desktops;
  std::vector<std::string> app_records;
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
    return {.pixels = pixels_,
            .width = size_.width,
            .height = size_.height,
            .stride = size_.stride / 4};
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

// A store that keeps what it was given.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
class FakeStore final : public VariantStore {
 public:
  void Store(Variant variant) override { stored.push_back(variant); }

  std::vector<Variant> stored;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// The process helper's reply that a request worked, its value `pid`: the
// process it started.
processes::Reply OkReply(std::uint32_t pid) {
  return {.status = processes::ReplyStatus::kOk, .value = pid};
}

// Window `number`'s `window` message: titled `name` and `wide` by `high`
// units, of the plain kind and not resizable.
worker::Window WindowOf(std::uint32_t number, std::string name = "w",
                        std::int32_t wide = 200, std::int32_t high = 100) {
  return {.window = number,
          .title = std::move(name),
          .width = wide,
          .height = high};
}

// The same window made resizable, with a minimum of 100 by 80 units.
worker::Window ResizableWindowOf(std::uint32_t number, std::string name = "w",
                                 std::int32_t wide = 200,
                                 std::int32_t high = 100) {
  worker::Window made = WindowOf(number, std::move(name), wide, high);
  made.min_width = 100;
  made.min_height = 80;
  made.resizable = true;
  return made;
}

// A model over the fakes, with each worker at pid 100 plus its id.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
class Rig {
 public:
  Rig() : Rig(1) {}
  explicit Rig(double scale, Variant start = Variant::kLight)
      : model(ScreenGeometry{.width = 1280, .height = 800, .scale = scale},
              SampleTheme(), shaper, mapper, output, stats, start, store) {
    model.SetDesktopBundle("/system/current/services/org.solibre.desktop");
  }

  // An app that connects and is adopted, and nothing more; its id.
  AppId Adopt(std::int32_t peer = 5) {
    const auto app = model.OnAppConnection(peer);
    CHECK(app.has_value());
    model.OnAppAdopted(app.value_or(0), 0);
    return app.value_or(0);
  }

  // An app that connects and is adopted, and its worker, started with the
  // helper's reply and sent its `hello`; with `settle`, its syncs answered.
  WorkerId Connect(std::int32_t peer, bool settle = true) {
    Adopt(peer);
    const WorkerId id = output.starts.back().second;
    model.OnProcessReply(StartsWorker{id},
                         OkReply(static_cast<std::uint32_t>(100 + id)), 0);
    model.OnWorker(id, worker::Hello{.min_version = 11, .max_version = 11}, 0);
    if (settle) {
      Settle(id);
    }
    return id;
  }

  // Answers the syncs the worker has been sent, until none is outstanding,
  // so that no deadline is pending for it.
  void Settle(WorkerId id, std::int64_t now = 0) {
    for (int round = 0; round < 4; ++round) {
      const auto syncs = output.To<worker::Sync>(id);
      if (syncs.empty() || syncs.back().serial == answered_[id]) {
        return;
      }
      answered_[id] = syncs.back().serial;
      model.OnWorker(id, worker::Synced{answered_[id]}, now);
    }
  }

  // Opens a window, and settles its worker.
  void Open(WorkerId id, std::uint32_t window, std::int64_t now = 0) {
    model.OnWorker(id, WindowOf(window), now);
    Settle(id, now);
  }

  // Opens a resizable window of 200 by 100 units with a minimum of 100 by 80,
  // and settles its worker.
  void OpenResizable(WorkerId id, std::uint32_t window, std::int64_t now = 0) {
    model.OnWorker(id, ResizableWindowOf(window), now);
    Settle(id, now);
  }

  // A connected worker with its first window open and resizable: its content
  // box is (40, 72) 200 by 100, so its right resize area is at x 241 to 246.
  WorkerId ConnectResizable() {
    const WorkerId id = Connect(5);
    OpenResizable(id, 1);
    return id;
  }

  // A connected worker that never answers a sync, with its first window open,
  // a second on.
  WorkerId ConnectSilent() {
    const WorkerId id = Connect(5, false);
    model.OnWorker(id, WindowOf(1), 0);
    model.OnTime(1000);
    return id;
  }

  // A connected worker with its first window open.
  WorkerId ConnectWithWindow() {
    const WorkerId id = Connect(5);
    Open(id, 1);
    return id;
  }

  // Two connected workers, each with its first window open, the second's on
  // top.
  std::pair<WorkerId, WorkerId> ConnectTwoWithWindows() {
    const WorkerId first = Connect(5);
    const WorkerId second = Connect(6);
    Open(first, 1);
    Open(second, 1);
    return {first, second};
  }

  // A connected worker with its first window open, `a` held down at 1000 and
  // its first repeat sent at 1500.
  WorkerId ConnectAndRepeatA() {
    const WorkerId id = ConnectWithWindow();
    model.OnInput(
        KeyPress{.text = "a", .keysym = 0x61, .keycode = 30, .repeats = true},
        1000);
    model.OnTime(1500);
    return id;
  }

  // The first frame of window 1, in its first buffer.
  void FirstFrame(WorkerId id) {
    Buffer(id, 1, 1);
    Frame(id, 1, 1);
  }

  // A connected worker whose first window has its first frame in its first
  // buffer.
  WorkerId ConnectWithFrame() {
    const WorkerId id = ConnectWithWindow();
    FirstFrame(id);
    return id;
  }

  // `id` crashes at 100, and the worker that takes its place makes window 1
  // again at 200, as `again`.
  WorkerId CrashAndMakeTheWindowAgain(
      WorkerId id, const worker::Window &again = WindowOf(1)) {
    const WorkerId next = Crash(id, 100);
    model.OnWorker(next, again, 200);
    return next;
  }

  // An app adopted, and its worker, started under this pid but not yet sent
  // anything.
  WorkerId Start(std::uint32_t pid) {
    Adopt();
    const WorkerId id = output.starts.at(0).second;
    model.OnProcessReply(StartsWorker{id}, OkReply(pid), 0);
    return id;
  }

  // The helper says the worker was killed by a signal; the new worker, if
  // one was started, is given its pid and its `hello`.
  WorkerId Crash(WorkerId id, std::int64_t now = 0) {
    const std::size_t starts = output.starts.size();
    model.OnEnded(processes::Ended{.pid = static_cast<std::int32_t>(100 + id),
                                   .how = processes::EndedHow::kKilled,
                                   .value = 11},
                  now);
    if (output.starts.size() == starts) {
      return 0;
    }
    const WorkerId next = output.starts.back().second;
    model.OnProcessReply(StartsWorker{next},
                         OkReply(static_cast<std::uint32_t>(100 + next)), now);
    model.OnWorker(next, worker::Hello{.min_version = 11, .max_version = 11},
                   now);
    Settle(next, now);
    return next;
  }

  // Closes a window, and settles its worker.
  void Close(const WindowKey &key, std::int64_t now = 0) {
    model.CloseWindow(key, now);
    Settle(model.Windows().Find(key)->worker, now);
  }

  // A buffer for a 200 by 100 window, in device pixels at `scale`.
  void Buffer(WorkerId id, std::uint32_t window, std::uint32_t buffer,
              std::uint32_t scale = 1) {
    worker::Buffer message;
    message.window = window;
    message.buffer = buffer;
    message.width = 200 * scale;
    message.height = 100 * scale;
    message.stride = 800 * scale;
    model.OnWorker(id, std::move(message), 0);
  }

  void Frame(
      WorkerId id, std::uint32_t window, std::uint32_t buffer,
      const worker::Rect &damage = {.x = 0, .y = 0, .width = 10, .height = 10},
      std::uint32_t draw_time = 0) {
    model.OnWorker(id,
                   worker::Frame{.window = window,
                                 .buffer = buffer,
                                 .damage = {damage},
                                 .draw_time = draw_time},
                   0);
  }

  // The pointer to the point, in logical units, and a left press and release.
  void MoveTo(double x, double y, std::int64_t now = 0) {
    model.OnInput(PointerAbsolute{.x = x / 1280, .y = y / 800}, now);
  }
  void PressLeft(std::int64_t now = 0) {
    model.OnInput(PointerButton{.button = Button::kLeft, .pressed = true}, now);
  }
  void ReleaseLeft(std::int64_t now = 0) {
    model.OnInput(PointerButton{.button = Button::kLeft, .pressed = false},
                  now);
  }
  void Click(double x, double y, std::int64_t now = 0) {
    MoveTo(x, y, now);
    model.OnInput(PointerButton{.button = Button::kLeft, .pressed = true}, now);
    model.OnInput(PointerButton{.button = Button::kLeft, .pressed = false},
                  now);
  }

  FakeShaper shaper{1};
  FakeMapper mapper;
  FakeOutput output;
  FakeStore store;
  solibre::display::FrameStats stats;
  DisplayModel model;

 private:
  std::map<WorkerId, std::uint32_t> answered_;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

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

// Window 1 of worker 1, which the case needs to exist: it is checked here.
const auto *TheWindow(const Rig &rig) {
  const auto *window = rig.model.Windows().Find(WindowKey{.app = 1, .id = 1});
  CHECK(window != nullptr);
  return window;
}

// Covers: desktop R17
void TestTheNinthUnidentifiedConnectionIsRefused() {
  Rig rig;
  for (std::int32_t peer = 1; peer <= 8; ++peer) {
    CHECK(rig.model.OnAppConnection(peer).has_value());
  }
  CHECK(rig.model.AppCount() == 8);
  CHECK(!rig.model.OnAppConnection(9).has_value());
  CHECK(rig.model.AppCount() == 8);
}

void TestAnAdoptedAppStartsItsWorker() {
  Rig rig;
  const AppId app = rig.Adopt();
  CHECK(rig.output.starts.size() == 1);
  CHECK(rig.output.starts.at(0).first == app);
  CHECK(rig.model.WorkerCount() == 1);
  CHECK(rig.output.closed.empty());
}

// The model printed that no worker could be started, closed the app, and holds
// neither it nor a worker.
void ExpectTheAppClosedWithError12(const Rig &rig, AppId app) {
  CHECK(rig.output.printed ==
        std::vector<std::string>{
            "display-core: cannot start a worker: error 12"});
  CHECK(rig.output.closed == std::vector<AppId>{app});
  CHECK(rig.model.AppCount() == 0);
  CHECK(rig.model.WorkerCount() == 0);
}

void TestAWorkerThatCannotBeStartedIsAnErrorReply() {
  Rig rig;
  rig.output.fail_start = true;
  const AppId app = rig.Adopt();
  ExpectTheAppClosedWithError12(rig, app);
}

void TestTheHelpersErrorReplyClosesTheAppToo() {
  Rig rig;
  const AppId app = rig.Adopt();
  rig.model.OnProcessReply(
      StartsWorker{rig.output.starts.at(0).second},
      processes::Reply{.status = processes::ReplyStatus::kError, .value = 12},
      0);
  ExpectTheAppClosedWithError12(rig, app);
}

void TestTheOpeningMessagesAreOneSendWithOneSync() {
  Rig rig;
  rig.Adopt();
  const WorkerId id = rig.output.starts.at(0).second;
  CHECK(rig.output.sent.empty());
  rig.model.OnProcessReply(StartsWorker{id}, OkReply(321), 50);
  CHECK(rig.output.Of<worker::Hello>().size() == 1);
  CHECK(rig.output.Of<worker::Start>().at(0).session == 0);
  CHECK(rig.output.themes == std::vector<WorkerId>{id});
  CHECK(rig.output.Of<worker::Sync>().size() == 1);
  CHECK(rig.output.Of<worker::Sync>().at(0).serial == 1);
}

using Started = std::vector<std::pair<std::size_t, std::string>>;

// The startup's one test client is started and the process helper answers with
// `status` and `pid`.
void StartOneTestClient(Rig &rig, processes::ReplyStatus status,
                        std::uint32_t pid) {
  rig.model.SetStartup(Clients({"One"}), "/startup.kdl");
  rig.model.OnTime(0);
  rig.model.OnProcessReply(StartsApp{0},
                           processes::Reply{.status = status, .value = pid}, 0);
}

// The found apps `org.a.0` to `org.a.<count - 1>`, in that dock order.
FoundApps Found(std::size_t count,
                std::optional<std::size_t> opener = std::nullopt,
                std::optional<std::size_t> holder = std::nullopt) {
  std::vector<FoundApp> apps;
  for (std::size_t index = 0; index < count; ++index) {
    FoundApp app;
    app.id = "org.a." + std::to_string(index);
    app.name = "App " + std::to_string(index);
    app.entry = "run";
    app.folder = "a" + std::to_string(index) + ".app";
    app.path = "/applications/" + app.folder;
    app.root = BundleRoot::kMachine;
    if (opener == index) {
      static_cast<void>(app.opens.Add(DocumentFormat::kText));
    }
    if (holder == index) {
      // The one app of the edition that holds the theme right.
      app.root = BundleRoot::kEdition;
      app.path = "/system/current/applications/" + app.folder;
      app.theme_right = true;
    }
    apps.push_back(std::move(app));
  }
  return FoundApps(std::move(apps));
}

StartupEntry Node(StartupEntry::Kind kind, std::string text = "") {
  return StartupEntry{.kind = kind, .text = std::move(text)};
}

// The startup file's one `app` node of this id, started at 0.
void StartTheApp(Rig &rig, std::size_t found, std::string id) {
  rig.model.SetApps(Found(found));
  rig.model.SetStartup({Node(StartupEntry::Kind::kApp, std::move(id))},
                       "/startup.kdl");
  rig.model.OnTime(0);
}

// The process helper answers that the first worker started.
void AnswerTheFirstWorkerStart(Rig &rig) {
  const WorkerId id = rig.output.starts.at(0).second;
  rig.model.OnProcessReply(StartsWorker{id}, OkReply(321), 0);
}

// Covers: desktop R7, R10, R42
void TestAFoundAppsWorkerIsToldTheBundleFolderItWasStartedFrom() {
  Rig rig;
  StartTheApp(rig, 2, "org.a.1");
  AnswerTheFirstWorkerStart(rig);
  const auto starts = rig.output.Of<worker::Start>();
  CHECK(starts.size() == 1);
  CHECK(!starts.at(0).desktop);
  CHECK(starts.at(0).bundle == "/applications/a1.app");
}

// Covers: desktop R10, R42: an edition app's folder is in the edition's root
void TestAnEditionAppsWorkerIsToldItsFolderInTheEditionsRoot() {
  Rig rig;
  std::vector<FoundApp> apps;
  FoundApp app;
  app.id = "org.e.0";
  app.name = "E";
  app.entry = "run";
  app.folder = "e0.app";
  app.path = "/system/current/applications/e0.app";
  app.root = BundleRoot::kEdition;
  apps.push_back(app);
  rig.model.SetApps(FoundApps(std::move(apps)));
  rig.model.SetStartup({Node(StartupEntry::Kind::kApp, "org.e.0")},
                       "/startup.kdl");
  rig.model.OnTime(0);
  AnswerTheFirstWorkerStart(rig);
  CHECK(rig.output.Of<worker::Start>().at(0).bundle ==
        "/system/current/applications/e0.app");
}

// The start of the one edition app, with or without the theme right.
// The `start` the first worker of the one edition app `app` is sent.
worker::Start StartOfAnEditionApp(FoundApp app) {
  Rig rig;
  app.id = "org.e.0";
  app.name = "E";
  app.entry = "run";
  app.folder = "e0.app";
  app.path = "/system/current/applications/e0.app";
  app.root = BundleRoot::kEdition;
  rig.model.SetApps(FoundApps({app}));
  rig.model.SetStartup({Node(StartupEntry::Kind::kApp, "org.e.0")},
                       "/startup.kdl");
  rig.model.OnTime(0);
  AnswerTheFirstWorkerStart(rig);
  return rig.output.Of<worker::Start>().at(0);
}

worker::Start StartOfAnEditionApp(bool theme_right) {
  FoundApp app;
  app.theme_right = theme_right;
  return StartOfAnEditionApp(app);
}

// Covers: system-settings R7: only a found app with the right is told so
void TestAFoundAppWithTheThemeRightIsToldSoInItsStart() {
  CHECK(StartOfAnEditionApp(true).theme);
  CHECK(!StartOfAnEditionApp(false).theme);
}

// Covers: desktop R31, R34, R42
void TestTheDesktopsWorkerIsToldItIsTheDesktopAndItsServiceBundle() {
  Rig rig;
  rig.model.SetStartup({Node(StartupEntry::Kind::kDesktop)}, "/startup.kdl");
  rig.model.OnTime(0);
  AnswerTheFirstWorkerStart(rig);
  const auto starts = rig.output.Of<worker::Start>();
  CHECK(starts.size() == 1);
  CHECK(starts.at(0).desktop);
  CHECK(starts.at(0).bundle == "/system/current/services/org.solibre.desktop");
}

// Covers: desktop R8, R42: an unidentified connection has no bundle
void TestAnUnidentifiedConnectionsWorkerIsToldNoBundleAndNoDesktop() {
  Rig rig;
  static_cast<void>(rig.Connect(5));
  const auto starts = rig.output.Of<worker::Start>();
  CHECK(!starts.at(0).desktop);
  CHECK(starts.at(0).bundle.empty());
}

// Covers: desktop R42: the screen's size, in units, follows `start`
void TestEachWorkerIsSentTheScreensSizeInUnitsRightAfterStart() {
  Rig rig(2);
  const WorkerId id = rig.Connect(5, false);
  const auto screens = rig.output.To<worker::Screen>(id);
  CHECK(screens.size() == 1);
  CHECK(screens.at(0).width == 640);
  CHECK(screens.at(0).height == 400);
  const auto &sent = rig.output.sent;
  CHECK(std::holds_alternative<worker::Start>(sent.at(1).message));
  CHECK(std::holds_alternative<worker::Screen>(sent.at(2).message));
}

// Covers: desktop R7, R10, Startup file
void TestAStartupAppIsStartedThroughItsBundleAndItsWorkerOnItsOwnConnection() {
  Rig rig;
  StartTheApp(rig, 2, "org.a.1");
  CHECK(rig.output.bundles.size() == 1);
  const auto bundle = rig.output.bundles.at(0);
  CHECK(bundle.index == 1);
  CHECK(bundle.id == "org.a.1");
  CHECK(rig.output.starts.size() == 1);
  CHECK(rig.output.starts.at(0).first == bundle.app);
  CHECK(rig.model.AppCount() == 1);
  CHECK(!rig.model.Apps().Running(1));
}

// Covers: desktop R10, R11
void TestTheHelpersReplysPidIsTheAppsRunAndIsClaimedUnderApps() {
  Rig rig;
  StartTheApp(rig, 2, "org.a.1");
  rig.model.OnProcessReply(StartsBundle{1}, OkReply(700), 0);
  CHECK(rig.model.Apps().Running(1));
  CHECK(rig.model.Apps().Pid(1) == 700);
  const auto held = rig.model.HeldProcesses();
  CHECK(held.apps.size() == 1);
  CHECK(held.apps.at(0).pid == 700);
  CHECK(held.desktop.empty());
  CHECK(rig.output.printed.empty());
}

// Covers: desktop Startup file
void TestAStartupAppThatNamesNoFoundAppPrintsItsLineAndTheNextOneStarts() {
  Rig rig;
  rig.model.SetApps(Found(1));
  rig.model.SetStartup({Node(StartupEntry::Kind::kApp, "org.a.nope"),
                        Node(StartupEntry::Kind::kApp, "org.a.0")},
                       "/startup.kdl");
  rig.model.OnTime(0);
  CHECK(rig.output.printed ==
        std::vector<std::string>{
            "display-core: /startup.kdl: unknown app org.a.nope"});
  CHECK(rig.output.bundles.empty());
  rig.model.OnTime(5000);
  CHECK(rig.output.bundles.size() == 1);
}

// Covers: desktop R13
void TestAConnectionThatCannotBeMadePrintsTheStartsLineAndEndsTheStart() {
  Rig rig;
  rig.output.fail_bundle = 24;
  StartTheApp(rig, 1, "org.a.0");
  CHECK(
      rig.output.printed ==
      std::vector<std::string>{"display-core: cannot start org.a.0: error 24"});
  CHECK(rig.model.AppCount() == 0);
  CHECK(rig.output.starts.empty());
  CHECK(!rig.model.Apps().Running(0));
  CHECK(rig.model.HeldProcesses().apps.empty());
}

// Covers: desktop R13
void TestAnErrorReplyPrintsTheStartsLineAndClosesTheAppsConnection() {
  Rig rig;
  StartTheApp(rig, 1, "org.a.0");
  const AppId app = rig.output.bundles.at(0).app;
  rig.model.OnProcessReply(
      StartsBundle{0},
      processes::Reply{.status = processes::ReplyStatus::kError, .value = 2},
      0);
  CHECK(
      rig.output.printed ==
      std::vector<std::string>{"display-core: cannot start org.a.0: error 2"});
  CHECK(rig.output.closed == std::vector<AppId>{app});
  CHECK(rig.model.AppCount() == 0);
  CHECK(!rig.model.Apps().Running(0));
}

// Covers: desktop R13, R17
void TestAnAppStartedAtTheLimitOfSixteenConnectionsStartsNothingAndSaysWhy() {
  Rig rig;
  for (std::int32_t peer = 1; peer <= 8; ++peer) {
    CHECK(rig.model.OnAppConnection(peer).has_value());
  }
  rig.model.SetApps(Found(9));
  std::vector<StartupEntry> nodes;
  nodes.reserve(9);
  for (std::size_t index = 0; index < 9; ++index) {
    nodes.push_back(
        Node(StartupEntry::Kind::kApp, "org.a." + std::to_string(index)));
  }
  rig.model.SetStartup(std::move(nodes), "/startup.kdl");
  for (std::int64_t at = 0; at < 9; ++at) {
    rig.model.OnTime(at * 5000);
  }
  CHECK(rig.output.bundles.size() == 8);
  CHECK(rig.model.AppCount() == 16);
  CHECK(
      rig.output.printed ==
      std::vector<std::string>{"display-core: cannot start org.a.8: error 24"});
  // The desktop's connection is outside the sixteen.
  rig.model.SetStartup({Node(StartupEntry::Kind::kDesktop)}, "/startup.kdl");
  rig.model.OnTime(100000);
  CHECK(rig.output.desktops.size() == 1);
  CHECK(rig.model.AppCount() == 17);
}

// Covers: desktop R11, R32
void TestTheDesktopStartsOnItsOwnConnectionAndItsPidIsHeldUnderDesktop() {
  Rig rig;
  rig.model.SetStartup({Node(StartupEntry::Kind::kDesktop)}, "/startup.kdl");
  rig.model.OnTime(0);
  CHECK(rig.output.desktops.size() == 1);
  CHECK(rig.output.starts.size() == 1);
  CHECK(rig.output.starts.at(0).first == rig.output.desktops.at(0));
  CHECK(rig.model.HeldProcesses().desktop.empty());
  rig.model.OnProcessReply(StartsDesktop{}, OkReply(800), 0);
  const auto held = rig.model.HeldProcesses();
  CHECK(held.desktop.size() == 1);
  CHECK(held.desktop.at(0).pid == 800);
  CHECK(held.apps.empty());
  // It starts once: a second request while it runs starts nothing.
  rig.model.OnTime(5000);
  CHECK(rig.output.desktops.size() == 1);
}

// Covers: desktop R13, R33
void TestAFailedDesktopStartPrintsItsLineAndIsTriedAgainAfterOneSecond() {
  Rig rig;
  rig.output.fail_desktop = 2;
  rig.model.SetStartup({Node(StartupEntry::Kind::kDesktop)}, "/startup.kdl");
  rig.model.OnTime(0);
  CHECK(rig.output.printed ==
        std::vector<std::string>{
            "display-core: cannot start the desktop: error 2"});
  CHECK(rig.model.AppCount() == 0);
  CHECK(rig.model.NextDeadline() == std::optional<std::int64_t>(1000));
  rig.output.fail_desktop = 0;
  rig.model.OnTime(1000);
  CHECK(rig.output.desktops.size() == 1);
  CHECK(rig.model.AppCount() == 1);
}

// Covers: desktop R33
void TestAnErrorReplyForTheDesktopClosesItsConnectionAndItIsTriedAgain() {
  Rig rig;
  rig.model.SetStartup({Node(StartupEntry::Kind::kDesktop)}, "/startup.kdl");
  rig.model.OnTime(0);
  rig.model.OnProcessReply(
      StartsDesktop{},
      processes::Reply{.status = processes::ReplyStatus::kError, .value = 11},
      10);
  CHECK(rig.output.printed ==
        std::vector<std::string>{
            "display-core: cannot start the desktop: error 11"});
  CHECK(rig.model.AppCount() == 0);
  rig.model.OnTime(1010);
  CHECK(rig.output.desktops.size() == 2);
}

// Covers: desktop R14, R20
void TestAnEndedProcessIsAnAppsRunNoMoreAndIsNotClaimed() {
  Rig rig;
  StartTheApp(rig, 1, "org.a.0");
  rig.model.OnProcessReply(StartsBundle{0}, OkReply(700), 0);
  rig.model.OnEnded(
      processes::Ended{
          .pid = 700, .how = processes::EndedHow::kExited, .value = 0},
      5);
  CHECK(!rig.model.Apps().Running(0));
  CHECK(rig.model.HeldProcesses().apps.empty());
}

// Covers: desktop R21
void TestTheAppsRecordIsWrittenAtOnceAndThenNoMoreOftenThanEverySecond() {
  Rig rig;
  StartTheApp(rig, 2, "org.a.1");
  // The app's start is pending: the first record leaves it out.
  CHECK(rig.output.app_records == std::vector<std::string>{""});
  rig.model.OnProcessReply(StartsBundle{1}, OkReply(700), 10);
  rig.model.OnTime(500);
  CHECK(rig.output.app_records.size() == 1);
  CHECK(rig.model.NextDeadline() == std::optional<std::int64_t>(1000));
  rig.model.OnTime(1000);
  CHECK(rig.output.app_records.size() == 2);
  CHECK(rig.output.app_records.back() == "org.a.1 700 starting 0 0\n");
  rig.model.OnEnded(
      processes::Ended{
          .pid = 700, .how = processes::EndedHow::kExited, .value = 0},
      1020);
  rig.model.OnTime(1500);
  CHECK(rig.output.app_records.size() == 2);
  rig.model.OnTime(2000);
  CHECK(rig.output.app_records.size() == 3);
  CHECK(rig.output.app_records.back().empty());
}

// Covers: desktop R19
void TestASignalAnAppSessionAsksForGoesToTheHelperForNoWorker() {
  Rig rig;
  StartTheApp(rig, 1, "org.a.0");
  rig.model.OnProcessReply(StartsBundle{0}, OkReply(700), 0);
  // The desktop's end signals the desktop, whose reply nothing reads.
  rig.model.OnProcessReply(
      SignalsApp{},
      processes::Reply{.status = processes::ReplyStatus::kOk, .value = 0}, 0);
  CHECK(rig.output.printed.empty());
}

void TestTheFirstTestClientStartsAtOnce() {
  Rig rig;
  rig.model.SetStartup(Clients({"One", "Two"}), "/startup.kdl");
  CHECK(rig.output.clients.empty());
  rig.model.OnTime(100);
  CHECK(rig.output.clients == (Started{{0, "One"}}));
  rig.model.OnTime(200);
  CHECK(rig.output.clients.size() == 1);
}

void TestTheNextTestClientStartsWhenTheFirstOnesWindowIsShown() {
  Rig rig;
  rig.model.SetStartup(Clients({"One", "Two"}), "/startup.kdl");
  rig.model.OnTime(0);
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1, 40);
  rig.model.OnTime(50);
  CHECK(rig.output.clients == (Started{{0, "One"}, {1, "Two"}}));
}

void TestTheNextTestClientStartsFiveSecondsAfterTheLastWhenNoWindowCame() {
  Rig rig;
  rig.model.SetStartup(Clients({"One", "Two"}), "/startup.kdl");
  rig.model.OnTime(1000);
  CHECK(rig.model.NextDeadline() == std::optional<std::int64_t>(6000));
  rig.model.OnTime(5999);
  CHECK(rig.output.clients.size() == 1);
  rig.model.OnTime(6000);
  CHECK(rig.output.clients == (Started{{0, "One"}, {1, "Two"}}));
  CHECK(!rig.model.NextDeadline().has_value());
}

void TestAFailureToStartATestClientIsPrintedAndTheNextOneStillStarts() {
  Rig rig;
  rig.output.fail_client = 11;
  rig.model.SetStartup(Clients({"One", "Two"}), "/startup.kdl");
  rig.model.OnTime(0);
  CHECK(rig.output.printed ==
        std::vector<std::string>{
            "display-core: cannot start the test client \"One\": error 11"});
  rig.output.fail_client = 0;
  rig.model.OnTime(5000);
  CHECK(rig.output.clients == (Started{{1, "Two"}}));
}

void TestAnErrorReplyForATestClientIsPrintedWithItsTitle() {
  Rig rig;
  rig.model.SetStartup(Clients({"One", "Two"}), "/startup.kdl");
  rig.model.OnTime(0);
  rig.model.OnProcessReply(StartsApp{0}, OkReply(700), 0);
  CHECK(rig.output.printed.empty());
  rig.model.OnProcessReply(
      StartsApp{0},
      processes::Reply{.status = processes::ReplyStatus::kError, .value = 13},
      0);
  CHECK(rig.output.printed ==
        std::vector<std::string>{
            "display-core: cannot start the test client \"One\": error 13"});
  // A reply for an entry the file doesn't have prints nothing.
  rig.model.OnProcessReply(
      StartsApp{9},
      processes::Reply{.status = processes::ReplyStatus::kError, .value = 13},
      0);
  CHECK(rig.output.printed.size() == 1);
}

void TestNoStartupStartsNoTestClient() {
  Rig rig;
  rig.model.OnTime(0);
  rig.model.OnTime(10000);
  CHECK(rig.output.clients.empty());
}

// Covers: desktop R8, toolkit-demo R9: a test client is an unidentified
// connection, so none of the found apps is its run, it has no tile and the
// focused app stays none while its window has keyboard focus.
void TestATestClientFromTheStartupFileHasNoAppSoNoTileAndNoAppMenu() {
  Rig rig;
  rig.model.SetApps(Found(2));
  rig.model.SetStartup(Clients({"One"}), "/startup.kdl");
  rig.model.OnTime(0);
  rig.model.OnProcessReply(StartsApp{0}, OkReply(700), 0);
  const WorkerId id = rig.Connect(700);
  rig.Open(id, 1);
  CHECK(rig.model.Windows().Focused() == (WindowKey{1, 1}));
  CHECK(rig.model.AppCount() == 1);
  CHECK(!rig.model.Apps().Running(0));
  CHECK(!rig.model.Apps().Running(1));
  CHECK(rig.model.Apps().Pids().empty());
  CHECK(!rig.model.Apps().Focused().has_value());
  CHECK(rig.output.bundles.empty());
  CHECK(rig.output.Of<worker::Start>().at(0).bundle.empty());
}

void TestAMessageBeforeHelloIsAProtocolError() {
  Rig rig;
  const WorkerId id = rig.Start(321);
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
  const WorkerId id = rig.Start(321);
  rig.model.OnWorker(id, worker::Hello{.min_version = 12, .max_version = 13},
                     0);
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
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.requests.size() == 1);
}

void TestAWorkerThatHasBeenCondemnedIsNotServedAnyMore() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.model.OnWorker(id, worker::WindowGone{9}, 0);
  CHECK(rig.output.closed_channels.back() == id);
  rig.model.OnWorker(id, WindowOf(1), 0);
  rig.model.OnProtocolError(id, "again");
  CHECK(rig.model.Windows().BottomToTop().empty());
  CHECK(rig.output.printed.size() == 1);
}

void TestAWindowIsPlacedRaisedFocusedAndDamaged() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  static_cast<void>(Draw(rig, 1));
  static_cast<void>(Draw(rig, 0));
  CHECK(!rig.model.WantsFrame());
  rig.Open(id, 1);
  const auto *window = TheWindow(rig);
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
  static_cast<void>(rig.ConnectTwoWithWindows());
  const auto focus = rig.output.Of<worker::Focus>();
  CHECK(focus.size() == 3);
  CHECK(!focus.at(1).focused);
  CHECK(focus.at(2).focused);
  CHECK(rig.model.Windows().Focused() == (WindowKey{2, 1}));
}

// The desktop started from the startup file, its worker started and settled.
WorkerId ConnectDesktop(Rig &rig) {
  rig.model.SetStartup({Node(StartupEntry::Kind::kDesktop)}, "/startup.kdl");
  rig.model.OnTime(0);
  const WorkerId id = rig.output.starts.at(0).second;
  rig.model.OnProcessReply(StartsDesktop{}, OkReply(800), 0);
  rig.model.OnProcessReply(StartsWorker{id}, OkReply(801), 0);
  rig.model.OnWorker(id, worker::Hello{.min_version = 11, .max_version = 11},
                     0);
  rig.Settle(id);
  return id;
}

// The window of the key, which the case needs to exist: it is checked here.
const solibre::display::Window *Shown(const Rig &rig, const WindowKey &key) {
  const auto *window = rig.model.Windows().Find(key);
  CHECK(window != nullptr);
  return window;
}

// A desktop window `id` of the kind at the place, from the worker.
void OpenDesktopWindow(Rig &rig, WorkerId id, std::uint32_t window,
                       worker::WindowKind kind, const PixelRect &place) {
  rig.model.OnWorker(id,
                     worker::Window{.window = window,
                                    .title = "d",
                                    .width = place.width,
                                    .height = place.height,
                                    .min_width = 64,
                                    .min_height = 64,
                                    .resizable = false,
                                    .kind = kind,
                                    .x = place.x,
                                    .y = place.y},
                     0);
  rig.Settle(id);
}

// The desktop's bar as window 1 and dock as window 2.
void OpenBarAndDock(Rig &rig, WorkerId desktop) {
  OpenDesktopWindow(rig, desktop, 1, worker::WindowKind::kBar,
                    PixelRect{.x = 0, .y = 0, .width = 1280, .height = 28});
  OpenDesktopWindow(rig, desktop, 2, worker::WindowKind::kDock,
                    PixelRect{.x = 440, .y = 740, .width = 400, .height = 52});
}

// Covers: desktop R35
void TestADesktopWindowIsPlacedWhereItSaysAboveTheNormalOnesAndNotFocused() {
  Rig rig;
  const WorkerId desktop = ConnectDesktop(rig);
  const WorkerId app = rig.Connect(5);
  rig.Open(app, 1);
  const WindowKey normal{.app = 2, .id = 1};
  OpenBarAndDock(rig, desktop);
  const auto *bar = Shown(rig, WindowKey{.app = 1, .id = 1});
  const auto *dock = Shown(rig, WindowKey{.app = 1, .id = 2});
  CHECK(bar->kind == solibre::display::WindowKind::kBar);
  CHECK(dock->kind == solibre::display::WindowKind::kDock);
  CHECK(bar->content.x == 0);
  CHECK(bar->content.width == 1280);
  CHECK(dock->content.x == 440);
  CHECK(dock->content.y == 740);
  CHECK(bar->worker == desktop);
  CHECK(rig.model.Windows().BottomToTop().front().key == normal);
}

// Covers: desktop R35: no focus goes to a bar or a dock
void TestABarAndADockTakeNoKeyboardFocus() {
  Rig rig;
  const WorkerId desktop = ConnectDesktop(rig);
  const WorkerId app = rig.Connect(5);
  rig.Open(app, 1);
  OpenBarAndDock(rig, desktop);
  CHECK(rig.model.Windows().Focused() == (WindowKey{2, 1}));
  CHECK(rig.output.To<worker::Focus>(desktop).empty());
}

// Covers: desktop R35, R26
void TestAMenuWindowTakesKeyboardFocusFromTheWindowThatHadIt() {
  Rig rig;
  const WorkerId desktop = ConnectDesktop(rig);
  const WorkerId app = rig.Connect(5);
  rig.Open(app, 1);
  OpenDesktopWindow(rig, desktop, 3, worker::WindowKind::kMenu,
                    PixelRect{.x = 100, .y = 28, .width = 200, .height = 90});
  CHECK(rig.model.Windows().Focused() == (WindowKey{1, 3}));
  CHECK(rig.model.Windows().ReturnWindow() == std::optional(WindowKey{2, 1}));
  const auto lost = rig.output.To<worker::Focus>(app);
  CHECK(lost.size() == 2);
  CHECK(lost.at(0).focused);
  CHECK(!lost.at(1).focused);
  const auto taken = rig.output.To<worker::Focus>(desktop);
  CHECK(taken.size() == 1);
  CHECK(taken.at(0).window == 3);
  CHECK(taken.at(0).focused);
}

// ----- toolkit-parts R10 to R13, R24 to R27: owners, panels and pop-ups

worker::Window OwnedWindow(std::uint32_t window, std::uint32_t owner) {
  worker::Window opened{
      .window = window, .title = "d", .width = 100, .height = 80};
  opened.owner = owner;
  return opened;
}

worker::Window PopUpWindow(std::uint32_t window, std::uint32_t owner,
                           std::int32_t width = 100) {
  worker::Window opened{
      .window = window, .title = "", .width = width, .height = 100};
  opened.kind = worker::WindowKind::kPopUp;
  opened.owner = owner;
  opened.x = 10;
  opened.y = 40;
  return opened;
}

// An app whose window 1 is open and focused.
WorkerId OneWindowApp(Rig &rig) {
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  return id;
}

// Covers: toolkit-parts R12
void TestADialogIsPlacedDirectlyAboveItsOwner() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.Open(id, 2);
  rig.model.OnWorker(id, OwnedWindow(3, 1), 0);
  const auto &order = rig.model.Windows().BottomToTop();
  CHECK(order.size() == 3);
  CHECK(order.at(1).key == (WindowKey{1, 1}));
  CHECK(order.at(2).key == (WindowKey{1, 3}));
  CHECK(order.at(0).key == (WindowKey{1, 2}));
  CHECK(order.at(2).owner == std::optional(WindowKey{1, 1}));
}

// Covers: toolkit-parts R12, R14
void TestADialogOfAWindowThatIsNotThereIsAProtocolError() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.model.OnWorker(id, OwnedWindow(2, 9), 0);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.requests.size() == 1);
  CHECK(rig.model.Windows().BottomToTop().size() == 1);
}

// Covers: toolkit-parts R11, R14
void TestAPanelWindowFromTheDesktopIsAProtocolError() {
  Rig rig;
  const WorkerId desktop = ConnectDesktop(rig);
  worker::Window opened{.window = 1, .title = "p", .width = 100, .height = 80};
  opened.kind = worker::WindowKind::kPanel;
  rig.model.OnWorker(desktop, opened, 0);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.model.Windows().BottomToTop().empty());
}

// Covers: toolkit-parts R11
void TestAPanelWindowOfAnAppThatIsNotFocusedIsHiddenAndTakesNoFocus() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  worker::Window opened{.window = 2, .title = "p", .width = 100, .height = 80};
  opened.kind = worker::WindowKind::kPanel;
  rig.model.OnWorker(id, opened, 0);
  const solibre::display::Window *panel =
      rig.model.Windows().Find(WindowKey{.app = 1, .id = 2});
  CHECK(rig.output.printed.empty());
  if (panel == nullptr) {
    CHECK(false);
    return;
  }
  CHECK(panel->kind == WindowKind::kPanel);
  CHECK(panel->hidden);
  CHECK(rig.model.Windows().Focused() == (WindowKey{1, 1}));
  CHECK(rig.output.To<worker::Focus>(id).size() == 1);
}

// Covers: toolkit-parts R10
void TestTheButtonsOfAWindowAreTheOnesItAskedFor() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  worker::Window opened{.window = 1, .title = "w", .width = 200, .height = 100};
  opened.buttons = 6;
  rig.model.OnWorker(id, opened, 0);
  const solibre::display::Window *window =
      rig.model.Windows().Find(WindowKey{.app = 1, .id = 1});
  if (window == nullptr) {
    CHECK(false);
    return;
  }
  CHECK(!window->buttons.HasClose());
  CHECK(window->buttons.HasMinimize() && window->buttons.HasZoom());
}

// Covers: toolkit-parts R26
void TestAPopUpOfTheFocusedWindowTakesTheKeyboardFocus() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.model.OnWorker(id, PopUpWindow(2, 1), 0);
  CHECK(rig.model.Windows().PopUp() == std::optional(WindowKey{1, 2}));
  CHECK(rig.model.Windows().Focused() == (WindowKey{1, 2}));
  const auto focus = rig.output.To<worker::Focus>(id);
  CHECK(focus.size() == 3);
  CHECK(focus.at(1).window == 1);
  CHECK(focus.at(2).window == 2);
  CHECK(focus.at(2).focused);
  CHECK(!focus.at(1).focused);
}

// Covers: toolkit-parts R24: the worker gives a pop-up's place from its
// owner's content, which only the core knows on the screen.
void TestAPopUpIsPlacedFromItsOwnersContent() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.model.OnWorker(id, PopUpWindow(2, 1), 0);
  const auto *owner = rig.model.Windows().Find(WindowKey{.app = 1, .id = 1});
  const auto *pop_up = rig.model.Windows().Find(WindowKey{.app = 1, .id = 2});
  CHECK(owner != nullptr);
  CHECK(pop_up != nullptr);
  if (owner == nullptr || pop_up == nullptr) {
    return;
  }
  CHECK(pop_up->content.x == owner->content.x + 10);
  CHECK(pop_up->content.y == owner->content.y + 40);
}

// Covers: toolkit-parts R26
void TestAPopUpOfAWindowWithoutTheFocusIsClosedWithNoFault() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.Open(id, 2);
  rig.model.OnWorker(id, PopUpWindow(3, 1), 0);
  CHECK(rig.output.printed.empty());
  CHECK(!rig.model.Windows().PopUp().has_value());
  const auto closes = rig.output.To<worker::Close>(id);
  CHECK(closes.size() == 1);
  CHECK(closes.at(0).window == 3);
  // The worker's answer to the close is nothing to the core.
  rig.model.OnWorker(id, worker::WindowGone{3}, 0);
  CHECK(rig.output.printed.empty());
  CHECK(rig.model.Windows().Focused() == (WindowKey{1, 2}));
}

// Covers: toolkit-parts R26, R14
void TestASecondPopUpOrOneTooBigIsAProtocolError() {
  Rig rig;
  const WorkerId id = OneWindowApp(rig);
  rig.model.OnWorker(id, PopUpWindow(2, 1), 0);
  rig.model.OnWorker(id, PopUpWindow(3, 1), 0);
  CHECK(rig.output.printed.size() == 1);
  Rig big;
  const WorkerId other = OneWindowApp(big);
  big.model.OnWorker(other, PopUpWindow(2, 1, 4000), 0);
  CHECK(big.output.printed.size() == 1);
}

// Covers: toolkit-parts R26
void TestAPressOutsideAPopUpClosesItAndGivesTheFocusBack() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.model.OnWorker(id, PopUpWindow(2, 1), 0);
  rig.Click(900, 500);
  CHECK(!rig.model.Windows().PopUp().has_value());
  CHECK(rig.model.Windows().Focused() == (WindowKey{1, 1}));
  const auto closes = rig.output.To<worker::Close>(id);
  CHECK(closes.size() == 1);
  CHECK(closes.at(0).window == 2);
  const auto focus = rig.output.To<worker::Focus>(id);
  CHECK(focus.back().focused);
  CHECK(focus.back().window == 1);
  // The press and its release went no further.
  CHECK(rig.output.To<worker::Pointer>(id).empty());
}

// Covers: toolkit-parts R26
void TestAPressOnAPopUpIsTheAppsAndKeepsItOpen() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.model.OnWorker(id, PopUpWindow(2, 1), 0);
  const solibre::display::Window *pop_up =
      rig.model.Windows().Find(WindowKey{.app = 1, .id = 2});
  if (pop_up == nullptr) {
    CHECK(false);
    return;
  }
  rig.Click(pop_up->content.x + 20, pop_up->content.y + 20);
  CHECK(rig.model.Windows().PopUp().has_value());
  CHECK(rig.output.To<worker::Close>(id).empty());
}

// Covers: toolkit-parts R26
void TestAPopUpGoesWithItsOwner() {
  Rig rig;
  const WorkerId id = OneWindowApp(rig);
  rig.model.OnWorker(id, PopUpWindow(2, 1), 0);
  rig.model.OnWorker(id, worker::WindowGone{1}, 0);
  CHECK(!rig.model.Windows().PopUp().has_value());
  CHECK(rig.output.printed.empty());
  CHECK(rig.output.To<worker::Close>(id).size() == 1);
}

// Covers: desktop R34, R35: a worker that is not the desktop's may not
void TestADesktopWindowFromAnotherWorkerIsAProtocolError() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  OpenDesktopWindow(rig, id, 1, worker::WindowKind::kBar,
                    PixelRect{.x = 0, .y = 0, .width = 1280, .height = 28});
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.printed.at(0).contains("desktop window"));
  CHECK(rig.model.Windows().BottomToTop().empty());
  CHECK(rig.output.requests.size() == 1);
}

worker::Menu OneMenu(std::uint32_t index) {
  return worker::Menu{.menu = index, .title = "File", .count = 1};
}

// Sends menu `index` as the worker does (file-tracking R42): its head, its
// items in batches of 32, and the end of the list.
void SendMenu(Rig &rig, WorkerId id, std::uint32_t index,
              const std::string &title,
              const std::vector<worker::MenuItem> &items) {
  const auto count = static_cast<std::uint32_t>(items.size());
  rig.model.OnWorker(
      id, worker::Menu{.menu = index, .title = title, .count = count}, 0);
  for (std::size_t from = 0; from < items.size(); from += 32) {
    const auto last = std::min(from + 32, items.size());
    worker::MenuItems batch{
        .target = index, .list = 0, .count = count, .items = {}};
    batch.items.assign(items.begin() + static_cast<std::ptrdiff_t>(from),
                       items.begin() + static_cast<std::ptrdiff_t>(last));
    rig.model.OnWorker(id, std::move(batch), 0);
  }
  rig.model.OnWorker(id, worker::MenuItemsEnd{.target = index, .list = 0}, 0);
}

void SendOneMenu(Rig &rig, WorkerId id, std::uint32_t index) {
  SendMenu(rig, id, index, "File",
           {worker::MenuItem{.item = index + 1,
                             .title = "Open",
                             .enabled = true,
                             .shortcut = ""}});
}

// Covers: desktop R22: a menu set from its `menus-begin` to its `menus-end`
// is taken, a set cut off partway then sent whole as well.
void TestAMenuSetFromAWorkerIsTakenWithNoError() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.model.OnWorker(id, worker::MenusBegin{}, 0);
  SendOneMenu(rig, id, 0);
  SendOneMenu(rig, id, 1);
  // Cut off here by a refusal: the whole set comes again.
  rig.model.OnWorker(id, worker::MenusBegin{}, 0);
  SendOneMenu(rig, id, 0);
  SendOneMenu(rig, id, 1);
  rig.model.OnWorker(id, worker::MenusEnd{.settings = true, .count = 2}, 0);
  CHECK(rig.output.printed.empty());
  CHECK(rig.output.requests.empty());
}

// Covers: desktop R22: a menu out of its set's order is a protocol error.
void TestAMenuOutsideItsSetIsAProtocolError() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.model.OnWorker(id, OneMenu(0), 0);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.printed.at(0).contains("menu outside a menu set"));
  CHECK(rig.output.requests.size() == 1);
}

// Covers: desktop R35, Limits: a second `bar`
void TestASecondBarFromTheDesktopIsAProtocolError() {
  Rig rig;
  const WorkerId desktop = ConnectDesktop(rig);
  OpenDesktopWindow(rig, desktop, 1, worker::WindowKind::kBar,
                    PixelRect{.x = 0, .y = 0, .width = 1280, .height = 28});
  CHECK(rig.output.printed.empty());
  OpenDesktopWindow(rig, desktop, 2, worker::WindowKind::kBar,
                    PixelRect{.x = 0, .y = 0, .width = 1280, .height = 28});
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.model.Windows().BottomToTop().size() == 1);
}

void TestABufferIsMappedAndKeptByItsWorker() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.Buffer(id, 1, 1);
  CHECK(rig.mapper.alive == 1);
  rig.mapper.fail = true;
  rig.Buffer(id, 1, 2);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.printed.at(0) == "display-core: worker 101: cannot map");
}

void TestABufferThatBreaksALimitIsAProtocolError() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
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

// The points of the polygon the frame draws the cursor with: the fill before
// the last command.
std::size_t CursorPoints(const solibre::display::Frame &frame) {
  return std::get<solibre::display::FillPolygon>(
             frame.list[frame.list.size() - 2])
      .points.size();
}

// Covers: toolkit-demo R50: the I-beam over a window whose worker asked for
// `text`, the arrow once the pointer leaves its content or the worker asks for
// `arrow`.
void TestTheCursorIsTheIBeamOverAWindowThatAskedForTheTextShape() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.MoveTo(100, 100);
  (void)rig.model.BuildFrame(1);
  rig.model.FrameShown(1);
  CHECK(CursorPoints(rig.model.BuildFrame(0)) == 7);
  rig.model.FrameShown(0);
  rig.model.OnWorker(
      id, worker::Cursor{.window = 1, .shape = worker::CursorShape::kText}, 10);
  CHECK(rig.model.WantsFrame());
  const auto frame = rig.model.BuildFrame(1);
  CHECK(CursorPoints(frame) == 12);
  rig.model.FrameShown(1);
  // Over the title bar, and over no window, the arrow.
  rig.MoveTo(100, 60, 20);
  CHECK(CursorPoints(rig.model.BuildFrame(0)) == 7);
  rig.model.FrameShown(0);
  rig.MoveTo(100, 100, 30);
  CHECK(CursorPoints(rig.model.BuildFrame(1)) == 12);
  rig.model.FrameShown(1);
  rig.model.OnWorker(
      id, worker::Cursor{.window = 1, .shape = worker::CursorShape::kArrow},
      40);
  CHECK(CursorPoints(rig.model.BuildFrame(0)) == 7);
}

// Covers: toolkit-demo R47, Decorations: a window's minimum and `resizable`
// are those its worker gave.
void TestAWindowTakesItsMinimumAndResizableFromItsWorker() {
  Rig rig;
  static_cast<void>(rig.ConnectResizable());
  const auto *window = TheWindow(rig);
  if (window == nullptr) {
    return;
  }
  CHECK(window->min_width == 100);
  CHECK(window->min_height == 80);
  CHECK(window->resizable);
}

void TestAWindowOfAWorkerThatGaveNoMinimumHasTheSmallestAndIsNotResizable() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 2);
  const auto *plain = rig.model.Windows().Find(WindowKey{.app = 1, .id = 2});
  CHECK(plain != nullptr);
  if (plain == nullptr) {
    return;
  }
  CHECK(!plain->resizable);
  CHECK(plain->min_width == 64);
  CHECK(plain->min_height == 64);
}

// Covers: toolkit-demo R50: the two-headed arrow over a resize area, kept
// during the resize wherever the pointer goes, the arrow again after it.
void TestTheCursorOverAResizeAreaIsTwoHeadedAndKeptDuringTheResize() {
  Rig rig;
  static_cast<void>(rig.ConnectResizable());
  rig.MoveTo(243, 120);
  CHECK(CursorPoints(rig.model.BuildFrame(0)) == 10);
  rig.model.FrameShown(0);
  rig.PressLeft();
  rig.MoveTo(500, 400, 10);
  CHECK(CursorPoints(rig.model.BuildFrame(1)) == 10);
  rig.model.FrameShown(1);
  rig.ReleaseLeft(20);
  CHECK(CursorPoints(rig.model.BuildFrame(0)) == 7);
}

// Covers: toolkit-demo R47: the core sends `resize` with the newest size
// whenever the worker has answered the last one with `resized`.
void TestOneResizeIsOutstandingUntilItIsAnswered() {
  Rig rig;
  const WorkerId id = rig.ConnectResizable();
  rig.MoveTo(243, 120);
  rig.PressLeft();
  rig.MoveTo(263, 120, 10);
  const auto first = rig.output.To<worker::Resize>(id);
  CHECK(first.size() == 1);
  CHECK(first.at(0).window == 1);
  CHECK(first.at(0).width == 220);
  CHECK(first.at(0).height == 100);
  rig.MoveTo(273, 120, 20);
  rig.MoveTo(283, 120, 30);
  CHECK(rig.output.To<worker::Resize>(id).size() == 1);
}

void TestTheNewestSizeIsSentOnceTheLastResizeIsAnswered() {
  Rig rig;
  const WorkerId id = rig.ConnectResizable();
  rig.MoveTo(243, 120);
  rig.PressLeft();
  rig.MoveTo(263, 120, 10);
  rig.MoveTo(273, 120, 20);
  rig.MoveTo(283, 120, 30);
  rig.model.OnWorker(
      id, worker::Resized{.window = 1, .width = 220, .height = 100}, 40);
  const auto resizes = rig.output.To<worker::Resize>(id);
  CHECK(resizes.size() == 2);
  CHECK(resizes.at(1).width == 240);
  CHECK(resizes.at(1).height == 100);
  // Answered, and the size wanted is the size sent: nothing more.
  rig.model.OnWorker(
      id, worker::Resized{.window = 1, .width = 240, .height = 100}, 50);
  CHECK(rig.output.To<worker::Resize>(id).size() == 2);
  CHECK(rig.output.printed.empty());
}

// Presses in the right resize area of the resizable window at 2,000 ms and
// moves 20 units at 2,100 ms with the worker's connection full: the worker.
WorkerId StartARefusedResize(Rig &rig) {
  const WorkerId id = rig.ConnectResizable();
  rig.model.OnTime(2000);
  rig.MoveTo(243, 120, 2000);
  rig.PressLeft(2000);
  rig.output.accepting = false;
  rig.MoveTo(263, 120, 2100);
  return id;
}

// Covers: toolkit-demo R47: a `resize` the connection can't take is not
// outstanding, and the newest size is due 16 ms after the refusal.
void TestARefusedResizeIsNotOutstandingAndIsDueSixteenMillisecondsLater() {
  Rig rig;
  static_cast<void>(StartARefusedResize(rig));
  CHECK(rig.output.refused.size() == 1);
  CHECK(rig.output.Of<worker::Resize>().empty());
  CHECK(rig.model.NextDeadline() == 2116);
}

// Covers: toolkit-demo R47: no other try is made before then.
void TestNoTryIsMadeBeforeTheRetryAndMotionDoesNotMoveIt() {
  Rig rig;
  static_cast<void>(StartARefusedResize(rig));
  rig.MoveTo(273, 120, 2105);
  rig.MoveTo(283, 120, 2110);
  rig.model.OnTime(2115);
  CHECK(rig.output.refused.size() == 1);
  CHECK(rig.model.NextDeadline() == 2116);
}

void TestTheRetryTriesTheNewestSizeAndAgainSixteenMillisecondsAfterARefusal() {
  Rig rig;
  static_cast<void>(StartARefusedResize(rig));
  rig.MoveTo(283, 120, 2110);
  rig.model.OnTime(2116);
  CHECK(rig.output.refused.size() == 2);
  CHECK(std::get<worker::Resize>(rig.output.refused.at(1).message).width ==
        240);
  CHECK(rig.model.NextDeadline() == 2132);
}

void TestARetryTheConnectionTakesLeavesNoDeadlineAndMakesTheResizeOutstanding() {
  Rig rig;
  const WorkerId id = StartARefusedResize(rig);
  rig.output.accepting = true;
  rig.model.OnTime(2116);
  const auto resizes = rig.output.To<worker::Resize>(id);
  CHECK(resizes.size() == 1);
  CHECK(resizes.at(0).width == 220);
  const auto next = rig.model.NextDeadline();
  const bool left = next.has_value() && *next <= 2132;
  CHECK(!left);
  rig.MoveTo(300, 120, 2140);
  CHECK(rig.output.To<worker::Resize>(id).size() == 1);
  rig.model.OnWorker(
      id, worker::Resized{.window = 1, .width = 220, .height = 100}, 2150);
  CHECK(rig.output.To<worker::Resize>(id).size() == 2);
}

// Covers: toolkit-demo R47: no try is made when the size is back to the one
// last sent, and no deadline is left for it.
void TestARetryOfASizeBackAtTheLastSentOneIsNotMadeAndLeavesNoDeadline() {
  Rig rig;
  static_cast<void>(StartARefusedResize(rig));
  rig.MoveTo(243, 120, 2105);
  rig.model.OnTime(2116);
  CHECK(rig.output.refused.size() == 1);
  CHECK(rig.output.Of<worker::Resize>().empty());
  const auto next = rig.model.NextDeadline();
  const bool left = next.has_value() && *next <= 2116;
  CHECK(!left);
}

// Covers: toolkit-demo R47: the due state clears when the worker goes.
void TestARetryDueWhenTheWorkerGoesLeavesNoDeadline() {
  Rig rig;
  const WorkerId id = StartARefusedResize(rig);
  rig.output.accepting = true;
  const std::size_t refusals = rig.output.refused.size();
  static_cast<void>(rig.Crash(id, 2105));
  CHECK(rig.model.NextDeadline() != 2116);
  rig.model.OnTime(2200);
  CHECK(rig.output.refused.size() == refusals);
  CHECK(rig.output.To<worker::Resize>(id).empty());
}

// Covers: toolkit-demo Limits: a `resized` answers only the outstanding
// `resize`, at its size.
void TestAResizedThatAnswersNothingIsAProtocolError() {
  Rig rig;
  const WorkerId id = rig.ConnectResizable();
  rig.model.OnWorker(
      id, worker::Resized{.window = 1, .width = 220, .height = 100}, 0);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.requests.size() == 1);
}

void TestAResizedOfAnotherSizeThanTheResizeIsAProtocolError() {
  Rig rig;
  const WorkerId id = rig.ConnectResizable();
  rig.MoveTo(243, 120);
  rig.PressLeft();
  rig.MoveTo(263, 120, 10);
  rig.model.OnWorker(
      id, worker::Resized{.window = 1, .width = 221, .height = 100}, 20);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.requests.size() == 1);
}

// Covers: toolkit-demo R47: a window created again at another size than the
// core shows keeps the shown size, and the core sends `resize` to it.
void TestAWindowCreatedAgainAtAnotherSizeKeepsTheShownSizeAndIsToldToResize() {
  Rig rig;
  const WorkerId id = rig.ConnectResizable();
  const WorkerId next = rig.CrashAndMakeTheWindowAgain(
      id, ResizableWindowOf(1, "again", 150, 90));
  const auto *window = TheWindow(rig);
  if (window == nullptr) {
    return;
  }
  CHECK(window->content.width == 200);
  CHECK(window->content.height == 100);
  CHECK(window->title == "again");
  const auto resizes = rig.output.To<worker::Resize>(next);
  CHECK(resizes.size() == 1);
  CHECK(resizes.at(0).window == 1);
  CHECK(resizes.at(0).width == 200);
  CHECK(resizes.at(0).height == 100);
}

void TestAWindowCreatedAgainAtTheShownSizeIsToldNothing() {
  Rig rig;
  const WorkerId id = rig.ConnectResizable();
  const WorkerId next =
      rig.CrashAndMakeTheWindowAgain(id, ResizableWindowOf(1, "same"));
  CHECK(rig.output.To<worker::Resize>(next).empty());
}

// Covers: toolkit-demo R47: the content box shows the latest frame at its top
// left, with the background where it does not reach, until a frame of the new
// size arrives.
void TestAResizedWindowShowsItsLatestFrameAtItsTopLeftUntilTheNewOneArrives() {
  Rig rig;
  const WorkerId id = rig.ConnectResizable();
  rig.FirstFrame(id);
  static_cast<void>(Draw(rig, 0));
  rig.MoveTo(243, 120);
  rig.PressLeft();
  rig.MoveTo(263, 120, 10);
  CHECK(rig.model.WantsFrame());
  const auto frame = rig.model.BuildFrame(1);
  const auto image = std::ranges::find_if(frame.list, [](const auto &command) {
    return std::holds_alternative<DrawImage>(command);
  });
  CHECK(image != frame.list.end());
  if (image == frame.list.end()) {
    return;
  }
  const PixelRect dest = std::get<DrawImage>(*image).dest;
  CHECK(dest.x == 40);
  CHECK(dest.y == 72);
  CHECK(dest.width == 200);
  CHECK(dest.height == 100);
}

// Covers: toolkit-demo Limits: a `cursor` naming a window that is not open is
// a protocol error.
void TestACursorForAWindowThatIsNotOpenIsAProtocolError() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.model.OnWorker(
      id, worker::Cursor{.window = 7, .shape = worker::CursorShape::kText}, 0);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.requests.size() == 1);
}

void TestAFrameIsShownFromTheNextFrameTheCoreDraws() {
  Rig rig;
  rig.ConnectWithFrame();
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->shown == nullptr);
  CHECK(HasImage(rig.model.BuildFrame(1)));
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->shown != nullptr);
}

void TestAFrameWithNoDamageOnScreenIsShownAtOnce() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.Buffer(id, 1, 1);
  // The content box is 200 by 100; this damage is outside it.
  rig.Frame(id, 1, 1,
            worker::Rect{.x = 300, .y = 300, .width = 10, .height = 10});
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->shown != nullptr);
}

void TestAFrameUnderAnotherWindowIsShownAtOnce() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.Buffer(id, 1, 1);
  rig.Open(id, 2);
  // Window 2 is 32 units down and right of window 1 and covers this part of
  // window 1's content box.
  rig.Frame(id, 1, 1,
            worker::Rect{.x = 40, .y = 40, .width = 10, .height = 10});
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->shown != nullptr);
}

void TestALaterFrameReleasesAnEarlierOneNotYetShown() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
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
  const WorkerId id = rig.ConnectWithWindow();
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
  const WorkerId id = rig.ConnectWithFrame();
  static_cast<void>(Draw(rig, 1));
  rig.model.OnWorker(id, worker::WindowGone{1}, 0);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1}) == nullptr);
  CHECK(rig.mapper.alive == 0);
  CHECK(!rig.model.Windows().Focused().has_value());
  CHECK(rig.model.WantsFrame());
}

// A connected worker with windows 1 and 2 open, the clock at 50, and the
// first window's close clicked at 100.
WorkerId CloseTheFirstOfTwoWindows(Rig &rig) {
  const WorkerId id = rig.ConnectWithWindow();
  rig.Open(id, 2);
  rig.model.OnTime(50);
  rig.Close(WindowKey{.app = 1, .id = 1}, 100);
  return id;
}

void TestAWindowStillThereThreeSecondsAfterCloseIsRemoved() {
  Rig rig;
  static_cast<void>(CloseTheFirstOfTwoWindows(rig));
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
  const WorkerId id = rig.ConnectWithWindow();
  rig.Open(id, 2);
  rig.Buffer(id, 1, 1);
  rig.Close(WindowKey{.app = 1, .id = 1}, 0);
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
  rig.ConnectWithWindow();
  rig.Close(WindowKey{.app = 1, .id = 1}, 0);
  rig.model.OnTime(3000);
  CHECK(rig.output.requests.size() == 1);
  CHECK(rig.output.requests.at(0).signal.pid == 101);
  CHECK(rig.output.requests.at(0).signal.signal == 9);
  CHECK(rig.output.closed == std::vector<AppId>{1});
  CHECK(rig.output.printed.empty());
}

void TestANoWindowLeftOfAWorkerThatSentAppGoneKillsIt() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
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
  rig.model.OnEnded(
      processes::Ended{
          .pid = 101, .how = processes::EndedHow::kKilled, .value = 9},
      10);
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

void TestEachCloseClickSendsCloseAndTheFirstDeadlineStays() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.Open(id, 2);
  rig.Close(WindowKey{.app = 1, .id = 1}, 100);
  rig.Close(WindowKey{.app = 1, .id = 1}, 2000);
  CHECK(rig.output.Of<worker::Close>().size() == 2);
  rig.model.OnTime(3100);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1}) == nullptr);
}

void TestAWindowGoneAfterACloseLeavesNothingWaiting() {
  Rig rig;
  const WorkerId id = CloseTheFirstOfTwoWindows(rig);
  rig.model.OnWorker(id, worker::WindowGone{1}, 150);
  // Only the record of the removal is left to write.
  rig.model.OnTime(2000);
  CHECK(!rig.model.NextDeadline().has_value());
}

void TestTheLastWindowGoneOfAWorkerWhoseAppIsThereKillsNothing() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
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

void TestAFramesDamageIsOffsetToTheWindowAndWanted() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.Buffer(id, 1, 1);
  static_cast<void>(Draw(rig, 1));
  static_cast<void>(Draw(rig, 0));
  CHECK(!rig.model.WantsFrame());
  rig.Frame(id, 1, 1,
            worker::Rect{.x = 10, .y = 20, .width = 30, .height = 40});
  CHECK(rig.model.WantsFrame());
  const auto frame = rig.model.BuildFrame(1);
  CHECK(frame.clip.Covers({50, 92, 30, 40}));
  CHECK(frame.clip.Area() == 1200);
}

// Covers: toolkit-demo R8, Frame times: a worker's frame is counted by its
// draw time, full when its damage covers more than half its buffer.
void TestAWorkersFramesAreCountedAsFullAboveHalfTheBuffer() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.Buffer(id, 1, 1);
  rig.Buffer(id, 1, 2);
  rig.Frame(id, 1, 1, {.x = 0, .y = 0, .width = 10, .height = 10}, 1500);
  CHECK(rig.stats.Text().contains("worker-partial 1 1.5 1.5 1.5\n"));
  // Exactly half is not more than half.
  rig.Frame(id, 1, 2, {.x = 0, .y = 0, .width = 200, .height = 50}, 2000);
  CHECK(rig.stats.Text().contains("worker-partial 2 "));
  rig.Frame(id, 1, 1, {.x = 0, .y = 0, .width = 200, .height = 51}, 30000);
  CHECK(rig.stats.Text().contains("worker-full 1 30.0 30.0 30.0\n"));
}

void TestAFocusChangeDamagesTheTitleBarOfTheWindowThatLostIt() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  static_cast<void>(Draw(rig, 1));
  static_cast<void>(Draw(rig, 0));
  rig.Open(id, 2);
  const auto frame = rig.model.BuildFrame(1);
  CHECK(frame.clip.Covers({40, 44, 200, 28}));
}

// Covers: desktop R54: a `window-title` is the window's new title, which
// damages its title bar and not its content, and the record says.
void TestAWindowTitleDamagesTheTitleBarAndChangesTheRecord() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.model.OnTime(50);
  static_cast<void>(Draw(rig, 1));
  static_cast<void>(Draw(rig, 0));
  rig.output.records.clear();
  rig.model.OnWorker(id, worker::WindowTitle{.window = 1, .title = "Documents"},
                     100);
  CHECK(TheWindow(rig)->title == "Documents");
  const auto frame = rig.model.BuildFrame(1);
  CHECK(frame.clip.Covers({40, 44, 200, 28}));
  CHECK(!frame.clip.Covers({40, 72, 200, 100}));
  rig.model.OnTime(1300);
  CHECK(rig.output.records ==
        std::vector<std::string>{"101 1 40 72 200 100 1 ok Documents\n"});
  // The same title again changes nothing to write.
  rig.model.OnWorker(id, worker::WindowTitle{.window = 1, .title = "Documents"},
                     1400);
  rig.model.OnTime(2600);
  CHECK(rig.output.records.size() == 1);
}

void TestAKeyGoesOnlyToTheFocusedWindowsWorker() {
  Rig rig;
  const auto [first, second] = rig.ConnectTwoWithWindows();
  rig.model.OnInput(KeyPress{.text = "a", .keysym = 0x61}, 10);
  CHECK(rig.output.To<worker::Key>(first).empty());
  CHECK(rig.output.To<worker::Key>(second).size() == 1);
  CHECK(rig.output.To<worker::Key>(second).at(0).text == "a");
}

// Covers: system-settings R10: with no window focused a key goes to no
// worker, and does not repeat.
void TestAKeyWithNoWindowFocusedGoesToNoWorker() {
  Rig rig;
  rig.ConnectWithWindow();
  rig.Click(900, 700);
  CHECK(!rig.model.Windows().Focused().has_value());
  rig.model.OnInput(
      KeyPress{.text = "a", .keysym = 0x61, .keycode = 30, .repeats = true},
      10);
  rig.model.OnTime(2000);
  CHECK(rig.output.Of<worker::Key>().empty());
}

// Covers: system-settings R10: a press over no window leaves none focused and
// the pointer over none is the arrow.
void TestAPressOverNoWindowFocusesNoneAndTheCursorIsTheArrow() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.model.OnWorker(
      id, worker::Cursor{.window = 1, .shape = worker::CursorShape::kText}, 10);
  rig.MoveTo(100, 100, 20);
  CHECK(CursorPoints(rig.model.BuildFrame(1)) == 12);
  rig.model.FrameShown(1);
  rig.Click(900, 700, 30);
  CHECK(!rig.model.Windows().Focused().has_value());
  CHECK(CursorPoints(rig.model.BuildFrame(0)) == 7);
}

void ExpectARepeatOfA(const worker::Key &key) {
  CHECK(key.repeat);
  CHECK(key.pressed);
  CHECK(key.text == "a");
  CHECK(key.keysym == 0x61);
  CHECK(key.window == 1);
}

// Covers: toolkit-demo R36: a repeating key held 500 ms is sent again as
// `key` with `repeat` true every 33 ms, to the focused window, until its
// release.
void TestARepeatingKeyHeldFiveHundredMillisecondsIsSentAgainEveryThirtyThree() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.model.OnInput(
      KeyPress{.text = "a", .keysym = 0x61, .keycode = 30, .repeats = true},
      1000);
  CHECK(!rig.output.To<worker::Key>(id).at(0).repeat);
  // The window record is written first; then only the repeat is due.
  rig.model.OnTime(1000);
  CHECK(rig.model.NextDeadline() == std::optional<std::int64_t>(1500));
  rig.model.OnTime(1499);
  CHECK(rig.output.To<worker::Key>(id).size() == 1);
  rig.model.OnTime(1500);
  CHECK(rig.output.To<worker::Key>(id).size() == 2);
  ExpectARepeatOfA(rig.output.To<worker::Key>(id).at(1));
}

// Covers: toolkit-demo R36: the next repeat is due 33 ms after the one before.
void TestTheNextRepeatIsDueThirtyThreeMillisecondsAfter() {
  Rig rig;
  const WorkerId id = rig.ConnectAndRepeatA();
  CHECK(rig.model.NextDeadline() == std::optional<std::int64_t>(1533));
  rig.model.OnTime(1533);
  CHECK(rig.output.To<worker::Key>(id).size() == 3);
}

// Covers: toolkit-demo R36: the key's release ends the repeat.
void TestTheReleaseOfTheRepeatingKeyEndsTheRepeat() {
  Rig rig;
  const WorkerId id = rig.ConnectAndRepeatA();
  CHECK(rig.output.To<worker::Key>(id).size() == 2);
  rig.model.OnInput(KeyRelease{.keysym = 0x61, .keycode = 30}, 1540);
  CHECK(rig.output.To<worker::Key>(id).size() == 3);
  CHECK(!rig.output.To<worker::Key>(id).at(2).repeat);
  rig.model.OnTime(1600);
  CHECK(rig.output.To<worker::Key>(id).size() == 3);
  CHECK(rig.model.NextDeadline() != std::optional<std::int64_t>(1566));
}

// Covers: toolkit-demo R36: another key's press ends the repeat, and a key the
// keymap does not repeat never starts one.
void TestAnotherKeysPressOrAKeyThatDoesNotRepeatMakesNoRepeat() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.model.OnInput(
      KeyPress{.text = "a", .keysym = 0x61, .keycode = 30, .repeats = true},
      1000);
  rig.model.OnInput(
      KeyPress{.text = "b", .keysym = 0x62, .keycode = 48, .repeats = false},
      1200);
  rig.model.OnTime(2000);
  CHECK(rig.output.To<worker::Key>(id).size() == 2);
  rig.model.OnInput(
      KeyPress{.text = "c", .keysym = 0x63, .keycode = 46, .repeats = false},
      3000);
  rig.model.OnTime(4000);
  CHECK(rig.output.To<worker::Key>(id).size() == 3);
}

// Covers: toolkit-demo R36: losing keyboard focus, or the window going, ends
// the repeat.
void TestLosingKeyboardFocusEndsTheRepeat() {
  Rig rig;
  const auto [first, second] = rig.ConnectTwoWithWindows();
  rig.model.OnInput(
      KeyPress{.text = "a", .keysym = 0x61, .keycode = 30, .repeats = true},
      1000);
  CHECK(rig.output.To<worker::Key>(second).size() == 1);
  // A press over the first window focuses it, which the second loses.
  rig.Click(50, 80, 1100);
  rig.model.OnTime(1600);
  CHECK(rig.output.To<worker::Key>(second).size() == 1);
  CHECK(rig.output.To<worker::Key>(first).empty());
}

void TestAPressOverAWindowRaisesAndFocusesItAndTellsBothWorkers() {
  Rig rig;
  const auto [first, second] = rig.ConnectTwoWithWindows();
  rig.Click(50, 80, 20);
  CHECK(rig.model.Windows().Focused() == (WindowKey{1, 1}));
  CHECK(rig.model.Windows().BottomToTop().back().key == (WindowKey{1, 1}));
  CHECK(!rig.output.To<worker::Focus>(second).back().focused);
  CHECK(rig.output.To<worker::Focus>(first).back().focused);
  CHECK(rig.output.To<worker::Pointer>(first).size() >= 2);
}

// Covers: toolkit-demo R37: a scroll goes to the worker of the window under
// the pointer, whichever window has keyboard focus.
void TestAScrollGoesToTheWorkerOfTheWindowUnderThePointer() {
  Rig rig;
  const auto [first, second] = rig.ConnectTwoWithWindows();
  // The second window has the focus; the pointer is over the first.
  Expect(rig.model.Windows().Focused() == (WindowKey{.app = 2, .id = 1}));
  rig.MoveTo(45, 77, 10);
  rig.model.OnInput(
      Scroll{
          .source = ScrollSource::kWheel, .dx = 0, .dy = -120, .stop = false},
      11);
  const auto scrolls = rig.output.To<worker::Scroll>(first);
  Expect(scrolls.size() == 1);
  Expect(rig.output.To<worker::Scroll>(second).empty());
  const worker::Scroll sent =
      scrolls.empty() ? worker::Scroll{} : scrolls.at(0);
  Expect(sent.window == 1);
  Expect(sent.dy == -120);
  Expect(sent.source == worker::ScrollSource::kWheel);
  Expect(rig.model.Windows().Focused() == (WindowKey{.app = 2, .id = 1}));
}

void TestAScrollOverNoWindowGoesToNoWorker() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.MoveTo(900, 700, 10);
  rig.model.OnInput(
      Scroll{
          .source = ScrollSource::kWheel, .dx = 0, .dy = -120, .stop = false},
      11);
  CHECK(rig.output.To<worker::Scroll>(id).empty());
}

// The pointer is in device pixels and the windows in logical units: at scale 2
// the pointer at device (300, 300) is over the window at logical (150, 150).
void TestAPressIsRoutedByTheLogicalPositionAtScaleTwo() {
  Rig rig(2);
  const WorkerId id = rig.ConnectWithWindow();
  rig.Click(300, 300, 20);
  const auto pointers = rig.output.To<worker::Pointer>(id);
  const auto press = std::ranges::find_if(pointers, [](const auto &event) {
    return event.kind == worker::PointerKind::kPress;
  });
  CHECK(press != pointers.end());
  if (press != pointers.end()) {
    // Relative to the content box at logical (40, 72).
    CHECK(press->x == 110 * 256);
    CHECK(press->y == 78 * 256);
  }
}

void TestAClickOnTheCloseButtonClosesTheWindowAndWaitsThreeSeconds() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.model.OnTime(50);
  rig.Click(56, 58, 100);
  rig.Settle(id, 100);
  CHECK(rig.output.Of<worker::Close>().size() == 1);
  CHECK(rig.output.Of<worker::Close>().at(0).window == 1);
  CHECK(rig.model.NextDeadline() == 3100);
}

bool HasFillOf(const solibre::display::Frame &frame,
               const solibre::display::Colour &colour) {
  return std::ranges::any_of(frame.list, [&](const auto &command) {
    const auto *fill = std::get_if<solibre::display::FillRoundedRect>(&command);
    return fill != nullptr && fill->colour == colour;
  });
}

void TestTheCloseButtonUnderThePointerIsDrawnHovered() {
  Rig rig;
  rig.ConnectWithWindow();
  const auto hover =
      solibre::display::Resolve(SampleTheme(),
                                solibre::display::Variant::kLight)
          .At(solibre::display::ColourRole::kWindowCloseFillHover);
  CHECK(!HasFillOf(rig.model.BuildFrame(1), hover));
  rig.MoveTo(56, 58);
  CHECK(rig.model.CloseHovered() == (WindowKey{1, 1}));
  CHECK(HasFillOf(rig.model.BuildFrame(0), hover));
  rig.MoveTo(900, 700);
  CHECK(!rig.model.CloseHovered().has_value());
}

void TestARemovedWindowIsNoLongerHovered() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.MoveTo(56, 58);
  rig.model.OnWorker(id, worker::WindowGone{1}, 10);
  CHECK(!rig.model.CloseHovered().has_value());
}

void TestAStuckWorkersWindowsStayMarkedWhenItsAppIsGone() {
  Rig rig;
  const WorkerId id = rig.ConnectSilent();
  rig.model.OnWorker(id, worker::AppGone{}, 1100);
  rig.model.OnWorker(id, worker::Synced{1}, 1200);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
}

void TestADragMovesTheWindowAndTheRecordSaysSo() {
  Rig rig;
  rig.ConnectWithWindow();
  rig.model.OnTime(50);
  CHECK(rig.output.records.size() == 1);
  rig.MoveTo(100, 58, 100);
  rig.model.OnInput(PointerButton{.button = Button::kLeft, .pressed = true},
                    100);
  rig.MoveTo(130, 78, 100);
  rig.model.OnInput(PointerButton{.button = Button::kLeft, .pressed = false},
                    100);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->content.x == 70);
  rig.model.OnTime(1200);
  CHECK(rig.output.records.size() == 2);
  CHECK(rig.output.records.back() == "101 1 70 92 200 100 1 ok w\n");
}

void TestOnlyMessagesOtherThanSyncAndReleaseArmASync() {
  Rig rig;
  const WorkerId id = rig.Connect(5, false);
  rig.model.OnWorker(id, worker::Synced{1}, 10);
  CHECK(rig.output.Of<worker::Sync>().size() == 1);
  rig.model.OnWorker(id, WindowOf(1), 20);
  CHECK(rig.output.Of<worker::Sync>().size() == 2);
  rig.model.OnWorker(id, worker::Synced{2}, 30);
  rig.Buffer(id, 1, 1);
  rig.Buffer(id, 1, 2);
  rig.Frame(id, 1, 1);
  rig.Frame(id, 1, 2);
  CHECK(rig.output.Of<worker::Release>().size() == 1);
  CHECK(rig.output.Of<worker::Sync>().size() == 2);
  rig.model.CloseWindow(WindowKey{.app = 1, .id = 1}, 40);
  CHECK(rig.output.Of<worker::Sync>().size() == 3);
}

void TestAnAnswerSendsTheNextSyncWhenMessagesWereSentSince() {
  Rig rig;
  const WorkerId id = rig.Connect(5, false);
  rig.model.OnWorker(id, WindowOf(1), 20);
  CHECK(rig.output.Of<worker::Sync>().size() == 1);
  rig.model.OnWorker(id, worker::Synced{1}, 30);
  CHECK(rig.output.Of<worker::Sync>().size() == 2);
  CHECK(rig.output.Of<worker::Sync>().at(1).serial == 2);
}

void TestASyncNotAnsweredInASecondMarksOnlyTheStuckWorkersWindows() {
  Rig rig;
  const WorkerId stuck = rig.Connect(5, false);
  const WorkerId fine = rig.Connect(6);
  rig.model.OnWorker(
      stuck,
      worker::Window{.window = 1, .title = "w", .width = 200, .height = 100},
      0);
  rig.Open(fine, 1);
  rig.model.OnTime(10);
  CHECK(rig.model.NextDeadline() == 1000);
  rig.model.OnTime(999);
  CHECK(!rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
  rig.model.OnTime(1000);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
  CHECK(!rig.model.Windows().Find(WindowKey{2, 1})->unresponsive);
  CHECK(rig.output.printed ==
        std::vector<std::string>{"display-core: worker 101 is not responding"});
}

bool HasRectFillOf(const solibre::display::Frame &frame,
                   const solibre::display::Colour &colour) {
  return std::ranges::any_of(frame.list, [&](const auto &command) {
    const auto *fill = std::get_if<solibre::display::FillRect>(&command);
    return fill != nullptr && fill->colour == colour;
  });
}

// Covers: toolkit-demo R48, Decorations, Window record, Messages: the worker's
// `not-responding` marks its app's windows, in the title bar and the record,
// and `responding` takes the mark off.
void TestNotRespondingMarksTheWorkersWindowsAndRespondingEndsIt() {
  Rig rig;
  const WorkerId id = rig.ConnectWithFrame();
  const auto mark =
      solibre::display::Resolve(SampleTheme(),
                                solibre::display::Variant::kLight)
          .At(solibre::display::ColourRole::kWindowTitleFillUnresponsive);
  CHECK(!HasRectFillOf(rig.model.BuildFrame(0), mark));
  rig.model.OnTime(100);
  rig.output.records.clear();

  rig.model.OnWorker(id, worker::NotResponding{}, 200);
  CHECK(rig.model.WantsFrame());
  CHECK(HasRectFillOf(rig.model.BuildFrame(1), mark));
  CHECK(!rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
  rig.model.OnWorker(id, worker::Responding{}, 1500);
  // The mark is gone with the flag, in the frame the model builds next.
  CHECK(!HasRectFillOf(rig.model.BuildFrame(0), mark));
}

void TestTheMarkIsPrintedOnceAndRecordedUntilRespondingEndsIt() {
  Rig rig;
  const WorkerId id = rig.ConnectWithFrame();
  rig.model.OnTime(100);
  rig.output.records.clear();

  rig.model.OnWorker(id, worker::NotResponding{}, 200);
  CHECK(rig.output.printed ==
        std::vector<std::string>{
            "display-core: app of worker 101 is not responding"});
  rig.model.OnTime(1300);
  CHECK(rig.output.records ==
        std::vector<std::string>{"101 1 40 72 200 100 1 not-responding w\n"});
  // Said again, it is the same state and prints nothing.
  rig.model.OnWorker(id, worker::NotResponding{}, 1400);
  CHECK(rig.output.printed.size() == 1);

  rig.model.OnWorker(id, worker::Responding{}, 1500);
  CHECK(rig.output.printed.at(1) ==
        "display-core: app of worker 101 is responding");
  CHECK(rig.output.printed.size() == 2);
  rig.model.OnTime(2600);
  CHECK(rig.output.records.back() == "101 1 40 72 200 100 1 ok w\n");
}

void TestARespondingThatNothingMarkedChangesNothing() {
  Rig rig;
  const WorkerId id = rig.ConnectWithFrame();
  rig.model.OnWorker(id, worker::Responding{}, 200);
  CHECK(rig.output.printed.empty());
}

void TestASyncAnswerNeverClearsNotResponding() {
  Rig rig;
  const WorkerId id = rig.ConnectWithFrame();
  rig.model.OnWorker(id, worker::NotResponding{}, 200);
  // A sync is sent and answered: the mark of the app stays.
  rig.Open(id, 2, 300);
  rig.model.OnTime(1400);
  CHECK(rig.output.records.back().contains("not-responding w"));
  CHECK(!rig.output.records.back().contains(" ok "));
}

void TestRespondingNeverClearsTheSyncWatchdogsMarkAndASyncAnswerKeepsTheOther() {
  Rig rig;
  const WorkerId id = rig.ConnectSilent();
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
  rig.model.OnWorker(id, worker::NotResponding{}, 1100);
  rig.model.OnWorker(id, worker::Responding{}, 1200);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);

  rig.model.OnWorker(id, worker::NotResponding{}, 1300);
  rig.model.OnWorker(id, worker::Synced{1}, 1500);
  CHECK(!rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
  rig.Settle(id, 1500);
  rig.model.OnTime(2600);
  CHECK(rig.output.records.back().contains("not-responding w"));
}

void TestAWorkerStillSilentThreeSecondsLaterIsKilledOnce() {
  Rig rig;
  rig.ConnectSilent();
  rig.model.OnTime(2100);
  CHECK(rig.model.NextDeadline() == 4000);
  rig.model.OnTime(3999);
  CHECK(rig.output.requests.empty());
  rig.model.OnTime(4000);
  CHECK(rig.output.printed.at(1) ==
        "display-core: worker 101 missed its frame deadlines; restarting it");
  CHECK(rig.output.requests.size() == 1);
  CHECK(rig.output.requests.at(0).signal.pid == 101);
  CHECK(!rig.model.NextDeadline().has_value());
  rig.model.OnTime(9000);
  CHECK(rig.output.printed.size() == 2);
  CHECK(rig.output.requests.size() == 1);
}

void TestTheAnswerMakesTheWindowsResponsiveAgain() {
  Rig rig;
  const WorkerId id = rig.ConnectSilent();
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
  rig.model.OnWorker(id, worker::Synced{1}, 1500);
  CHECK(!rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
  rig.Settle(id, 1500);
  rig.model.OnTime(9000);
  CHECK(rig.output.requests.empty());
  CHECK(rig.output.printed.size() == 1);
}

void TestAWorkerWithNoSyncOutstandingIsNotChecked() {
  Rig rig;
  static_cast<void>(rig.Connect(5));
  rig.model.OnTime(5000);
  CHECK(rig.output.printed.empty());
  CHECK(!rig.model.NextDeadline().has_value());
}

void TestAnExitOfZeroRemovesTheWindowsAndClosesTheCopy() {
  Rig rig;
  rig.ConnectWithWindow();
  rig.model.OnEnded(
      processes::Ended{
          .pid = 101, .how = processes::EndedHow::kExited, .value = 0},
      10);
  CHECK(rig.model.Windows().BottomToTop().empty());
  CHECK(rig.output.closed == std::vector<AppId>{1});
  CHECK(rig.model.AppCount() == 0);
  CHECK(rig.model.WorkerCount() == 0);
  CHECK(rig.output.printed.empty());
  CHECK(rig.output.starts.size() == 1);
}

void TestACrashPrintsItsLineAndStartsANewWorkerAtOnce() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  const WorkerId next = rig.Crash(id, 10);
  CHECK(next != 0);
  CHECK(rig.output.printed ==
        std::vector<std::string>{
            "display-core: worker 101 ended: killed by signal 11"});
  CHECK(rig.output.starts.size() == 2);
  CHECK(rig.output.starts.at(1).first == 1);
  CHECK(rig.output.Of<worker::Start>().size() == 2);
  CHECK(rig.output.Of<worker::Start>().at(1).session == 1);
  CHECK(rig.output.closed.empty());
}

void TestAnExitWithAStatusIsACrashToo() {
  Rig rig;
  rig.Connect(5);
  rig.model.OnEnded(
      processes::Ended{
          .pid = 101, .how = processes::EndedHow::kExited, .value = 3},
      10);
  CHECK(rig.output.printed ==
        std::vector<std::string>{"display-core: worker 101 ended: exited 3"});
  CHECK(rig.output.starts.size() == 2);
}

void TestACrashedWorkersWindowKeepsItsLastFrameAndIsUnresponsive() {
  Rig rig;
  const WorkerId id = rig.ConnectWithFrame();
  static_cast<void>(Draw(rig, 1));
  static_cast<void>(rig.Crash(id, 10));
  const auto *window = TheWindow(rig);
  if (window == nullptr) {
    return;
  }
  CHECK(window->unresponsive);
  CHECK(window->shown != nullptr);
  CHECK(rig.mapper.alive == 1);
}

void TestAWindowCreatedAgainKeepsItsPlaceStackingAndFocus() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.Open(id, 2);
  rig.Click(50, 80);
  const auto top = rig.model.Windows().BottomToTop().back().content;
  CHECK(rig.model.Windows().BottomToTop().back().key == (WindowKey{1, 1}));
  const WorkerId next =
      rig.CrashAndMakeTheWindowAgain(id, WindowOf(1, "again", 150, 90));
  const auto &after = rig.model.Windows().BottomToTop();
  CHECK(after.size() == 2);
  CHECK(after.back().key == (WindowKey{1, 1}));
  CHECK(after.back().content.x == top.x);
  CHECK(after.back().content.y == top.y);
  CHECK(after.back().title == "again");
  CHECK(after.back().worker == next);
  CHECK(rig.model.Windows().Focused() == (WindowKey{1, 1}));
}

void TestARecreatedWindowTakesTheNewTitleAndTheFocusIsSentToItsWorker() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  const WorkerId next =
      rig.CrashAndMakeTheWindowAgain(id, WindowOf(1, "again", 150, 90));
  const auto *window = TheWindow(rig);
  if (window == nullptr) {
    return;
  }
  CHECK(window->title == "again");
  CHECK(rig.output.To<worker::Focus>(next).size() == 1);
  CHECK(rig.output.To<worker::Focus>(next).at(0).focused);
}

void TestAFrameFromAStuckRestartedWorkerDoesNotMakeItsWindowResponsive() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  const WorkerId next = rig.CrashAndMakeTheWindowAgain(id);
  rig.Buffer(next, 1, 1);
  rig.model.OnTime(1300);
  CHECK(rig.output.printed.back().ends_with("is not responding"));
  rig.Frame(next, 1, 1);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
}

void TestAFrameFromARestartedWorkerWhoseAppIsGoneKeepsTheMark() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  const WorkerId next = rig.Crash(id, 100);
  rig.Open(next, 1, 200);
  rig.model.OnWorker(next, worker::AppGone{}, 300);
  rig.FirstFrame(next);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
}

void TestAnExitOfZeroAfterTheCoreKilledTheWorkerIsStillACrash() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.model.OnWorker(id, worker::WindowGone{9}, 0);
  rig.model.OnEnded(
      processes::Ended{
          .pid = 101, .how = processes::EndedHow::kExited, .value = 0},
      10);
  CHECK(rig.output.printed.back() ==
        "display-core: worker 101 ended: exited 0");
  CHECK(rig.output.starts.size() == 2);
}

void TestARecreatedWindowIsResponsiveFromItsFirstFrame() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  const WorkerId next = rig.Crash(id, 100);
  rig.Open(next, 1, 200);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
  rig.FirstFrame(next);
  CHECK(!rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
  rig.model.OnTime(2000);
  CHECK(!rig.model.NextDeadline().has_value());
}

void TestAWindowNotCreatedAgainInFiveSecondsIsRemoved() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.Open(id, 2);
  const WorkerId next = rig.Crash(id, 100);
  rig.Open(next, 2, 200);
  rig.model.OnTime(1500);
  CHECK(rig.model.NextDeadline() == 5100);
  rig.model.OnTime(5099);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1}) != nullptr);
  rig.model.OnTime(5100);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1}) == nullptr);
  CHECK(rig.model.Windows().Find(WindowKey{1, 2}) != nullptr);
}

void TestTheFourthCrashInAMinuteRemovesTheWindowsAndStartsNoWorker() {
  Rig rig;
  WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  id = rig.Crash(id, 10000);
  id = rig.Crash(id, 20000);
  id = rig.Crash(id, 30000);
  CHECK(rig.output.starts.size() == 4);
  CHECK(rig.Crash(id, 40000) == 0);
  CHECK(rig.output.starts.size() == 4);
  CHECK(rig.output.printed.back() ==
        "display-core: worker for app 5 keeps failing");
  CHECK(rig.model.Windows().BottomToTop().empty());
  CHECK(rig.output.closed == std::vector<AppId>{1});
  CHECK(rig.model.AppCount() == 0);
}

void TestCrashesFarApartAreNotTooMany() {
  Rig rig;
  WorkerId id = rig.Connect(5);
  for (std::int64_t at = 10000; at <= 120000; at += 30000) {
    id = rig.Crash(id, at);
    CHECK(id != 0);
  }
  CHECK(rig.output.closed.empty());
}

void TestAChannelEndingFirstKillsTheWorkerWithoutALine() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.model.OnChannelClosed(id);
  CHECK(rig.output.requests.size() == 1);
  CHECK(rig.output.requests.at(0).signal.pid == 101);
  CHECK(rig.output.printed.empty());
  static_cast<void>(rig.Crash(id, 10));
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.starts.size() == 2);
}

void TestAProtocolErrorsKillIsACrash() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.model.OnWorker(id, worker::WindowGone{9}, 0);
  static_cast<void>(rig.Crash(id, 10));
  CHECK(rig.output.printed.size() == 2);
  CHECK(rig.output.starts.size() == 2);
}

void TestEveryEndRemovesTheReconnectSocket() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.model.OnWorker(id, worker::AppGone{}, 0);
  rig.model.OnEnded(
      processes::Ended{
          .pid = 101, .how = processes::EndedHow::kKilled, .value = 9},
      10);
  CHECK(rig.output.removed_sockets == std::vector<std::int32_t>{101});
  const WorkerId other = rig.Connect(6);
  static_cast<void>(rig.Crash(other, 20));
  CHECK(rig.output.removed_sockets.back() == 102);
}

void TestAnEndOfAProcessTheCoreDoesNotKnowChangesNothing() {
  Rig rig;
  static_cast<void>(rig.Connect(5));
  rig.model.OnEnded(
      processes::Ended{
          .pid = 999, .how = processes::EndedHow::kKilled, .value = 9},
      10);
  CHECK(rig.output.removed_sockets.empty());
  CHECK(rig.output.printed.empty());
  CHECK(rig.model.WorkerCount() == 1);
}

void TestTheOldWorkersBuffersAreNeverReleasedToTheNewOne() {
  Rig rig;
  const WorkerId id = rig.ConnectWithFrame();
  static_cast<void>(Draw(rig, 1));
  const WorkerId next = rig.Crash(id, 100);
  rig.Open(next, 1, 200);
  rig.FirstFrame(next);
  static_cast<void>(Draw(rig, 0));
  CHECK(rig.output.Of<worker::Release>().empty());
  CHECK(rig.mapper.alive == 1);
}

void TestAnEndedWorkersChannelIsClosed() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  CHECK(rig.output.closed_channels.empty());
  static_cast<void>(rig.Crash(id, 10));
  CHECK(rig.output.closed_channels == std::vector<WorkerId>{id});
}

void TestAnErrorReplyClosesTheWorkersChannel() {
  Rig rig;
  rig.Adopt();
  const WorkerId id = rig.output.starts.at(0).second;
  rig.model.OnProcessReply(
      StartsWorker{id},
      processes::Reply{.status = processes::ReplyStatus::kError, .value = 11},
      0);
  CHECK(rig.output.closed_channels == std::vector<WorkerId>{id});
}

void TestAPacketTheDecoderRefusedIsAProtocolErrorWithItsProblem() {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.model.OnProtocolError(id, "packet too short");
  CHECK(rig.output.printed ==
        std::vector<std::string>{"display-core: worker 101: packet too short"});
  CHECK(rig.output.requests.size() == 1);
  CHECK(rig.output.requests.at(0).signal.pid == 101);
  rig.model.OnProtocolError(id, "again");
  CHECK(rig.output.requests.size() == 1);
}

void TestARestartThatCannotStartRemovesTheAppsWindows() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.output.fail_start = true;
  CHECK(rig.Crash(id, 10) == 0);
  CHECK(rig.output.printed.back() ==
        "display-core: cannot start a worker: error 12");
  CHECK(rig.model.Windows().BottomToTop().empty());
  CHECK(rig.output.closed == std::vector<AppId>{1});
  CHECK(rig.model.AppCount() == 0);
}

// The pid the rig gives a worker.
std::int32_t PidOf(WorkerId id) { return static_cast<std::int32_t>(100 + id); }

void TestAWindowTheCoreRemovesReleasesTheBuffersItHeldAndAnswersLaterFrames() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.Open(id, 2);
  rig.Buffer(id, 1, 1);
  rig.Buffer(id, 1, 2);
  rig.Frame(id, 1, 1);
  static_cast<void>(Draw(rig, 1));
  rig.Frame(id, 1, 2);
  CHECK(rig.output.Of<worker::Release>().empty());
  rig.Close(WindowKey{.app = 1, .id = 1}, 0);
  rig.model.OnTime(3000);
  const auto released = rig.output.Of<worker::Release>();
  CHECK(released.size() == 2);
  CHECK(std::ranges::count(released, 1U, &worker::Release::buffer) == 1);
  CHECK(std::ranges::count(released, 2U, &worker::Release::buffer) == 1);
  // A frame the worker drew before it saw the release is answered, so its
  // buffer is not held for ever.
  rig.Frame(id, 1, 1);
  CHECK(rig.output.Of<worker::Release>().size() == 3);
  CHECK(rig.output.Of<worker::Release>().back().buffer == 1);
  CHECK(rig.output.printed.empty());
}

void TestARemovedWindowIsNoLongerAwaitedAfterACrash() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  static_cast<void>(rig.Crash(id, 100));
  rig.model.OnTime(1500);
  CHECK(rig.model.NextDeadline() == 5100);
  rig.Close(WindowKey{.app = 1, .id = 1}, 1500);
  rig.model.OnTime(4500);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1}) == nullptr);
  // Nothing is awaited or closing, and the new worker's kill is under way.
  CHECK(rig.model.NextDeadline() == std::nullopt);
}

void TestTheNewWorkerOfAnAppWhoseWindowTheCoreRemovedIsEnded() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  const WorkerId next = rig.Crash(id, 100);
  rig.Close(WindowKey{.app = 1, .id = 1}, 100);
  rig.model.OnTime(3100);
  CHECK(rig.output.requests.size() == 1);
  CHECK(rig.output.requests.at(0).signal.pid == PidOf(next));
  CHECK(rig.output.closed == std::vector<AppId>{1});
}

// R47 removes the window and says no more: an app with no window is allowed
// (as just after it connects), so it keeps its worker and its connection.
void TestTheNewWorkerOfAnAppThatNeverCreatesItsWindowAgainKeepsItsConnection() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  static_cast<void>(rig.Crash(id, 100));
  rig.model.OnTime(5100);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1}) == nullptr);
  CHECK(rig.output.requests.empty());
  CHECK(rig.output.closed.empty());
  CHECK(rig.model.AppCount() == 1);
}

// The worker the last close removed was already being killed for a crash: its
// end still starts no worker and closes the app's copy (R41), and still
// prints the crash's line (R47).
void TestACrashKilledWorkerWhoseLastWindowIsRemovedStartsNoWorkerButSaysItEnded() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.Close(WindowKey{.app = 1, .id = 1}, 0);
  rig.model.OnWorker(id, worker::WindowGone{9}, 10);
  rig.model.OnTime(3000);
  CHECK(rig.model.Windows().BottomToTop().empty());
  CHECK(rig.output.closed == std::vector<AppId>{1});
  CHECK(rig.output.requests.size() == 1);
  CHECK(rig.Crash(id, 3100) == 0);
  CHECK(rig.output.starts.size() == 1);
  CHECK(rig.output.printed.size() == 2);
  CHECK(rig.output.printed.back() ==
        WorkerEndedMessage(PidOf(id), processes::EndedHow::kKilled, 11));
  CHECK(rig.model.AppCount() == 0);
}

void TestAnAppThatEndsAfterACrashTakesItsOldWindowsWithIt() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  const WorkerId next = rig.Crash(id, 100);
  rig.model.OnWorker(next, worker::AppGone{}, 200);
  rig.model.OnEnded(
      processes::Ended{
          .pid = PidOf(next), .how = processes::EndedHow::kKilled, .value = 9},
      300);
  CHECK(rig.model.Windows().BottomToTop().empty());
  CHECK(rig.model.AppCount() == 0);
}

void TestARestartedWorkersWindowStaysMarkedUntilItsFirstFrame() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  const WorkerId next = rig.CrashAndMakeTheWindowAgain(id);
  rig.model.OnTime(1300);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
  rig.Settle(next, 1400);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
  rig.FirstFrame(next);
  CHECK(!rig.model.Windows().Find(WindowKey{1, 1})->unresponsive);
}

void TestAFrameWhoseDamageIsOffTheScreenIsShownAtOnce() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.MoveTo(100, 58);
  rig.model.OnInput(PointerButton{.button = Button::kLeft, .pressed = true}, 0);
  rig.MoveTo(100, 799);
  rig.model.OnInput(PointerButton{.button = Button::kLeft, .pressed = false},
                    0);
  // The content box is now below the screen.
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->content.y >= 800);
  rig.Buffer(id, 1, 1);
  rig.Frame(id, 1, 1);
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->shown != nullptr);
}

void TestARecordNamesTheAppsNewWorkerForAWindowNotCreatedAgainYet() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  const WorkerId next = rig.Crash(id, 100);
  rig.model.OnTime(2000);
  CHECK(!rig.output.records.empty());
  CHECK(rig.output.records.back().starts_with(std::to_string(PidOf(next)) +
                                              " 1 "));
}

void TestAFrameAtScaleTwoDamagesTheDevicePixelsOfTheWindow() {
  Rig rig(2);
  const WorkerId id = rig.ConnectWithWindow();
  rig.Buffer(id, 1, 1, 2);
  static_cast<void>(Draw(rig, 1));
  static_cast<void>(Draw(rig, 0));
  CHECK(!rig.model.WantsFrame());
  // The content box is at logical (40, 72), so at device (80, 144).
  rig.Frame(id, 1, 1,
            worker::Rect{.x = 10, .y = 20, .width = 30, .height = 40});
  const auto frame = rig.model.BuildFrame(1);
  CHECK(frame.clip.Covers({90, 164, 30, 40}));
  CHECK(frame.clip.Area() == 1200);
}

void TestDamageInsideTheScaledContentBoxIsOnScreenAtScaleTwo() {
  Rig rig(2);
  const WorkerId id = rig.ConnectWithWindow();
  rig.Buffer(id, 1, 1, 2);
  // 300 is inside the 400-pixel content box, but outside a 200-pixel one.
  rig.Frame(id, 1, 1,
            worker::Rect{.x = 300, .y = 10, .width = 10, .height = 10});
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->shown == nullptr);
}

void TestDamageOutsideTheScaledContentBoxIsCutAwayAtScaleTwo() {
  Rig rig(2);
  const WorkerId id = rig.ConnectWithWindow();
  rig.Buffer(id, 1, 1, 2);
  rig.Frame(id, 1, 1,
            worker::Rect{.x = 410, .y = 10, .width = 10, .height = 10});
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->shown != nullptr);
}

void TestAFrameUnderAnotherWindowIsShownAtOnceAtScaleTwo() {
  Rig rig(2);
  const WorkerId id = rig.ConnectWithWindow();
  rig.Buffer(id, 1, 1, 2);
  rig.Open(id, 2);
  // Window 2's frame covers this part of window 1's content box.
  rig.Frame(id, 1, 1,
            worker::Rect{.x = 80, .y = 80, .width = 20, .height = 20});
  CHECK(rig.model.Windows().Find(WindowKey{1, 1})->shown != nullptr);
}

void TestTheRecordIsInDevicePixelsAtScaleTwo() {
  Rig rig(2);
  rig.ConnectWithWindow();
  rig.model.OnTime(20);
  CHECK(rig.output.records ==
        std::vector<std::string>{"101 1 80 144 400 200 1 ok w\n"});
}

void TestAHeldProcessIsAWorkerWithAPidOrATestClientNotYetEnded() {
  Rig rig;
  rig.model.SetStartup(Clients({"One", "Two"}), "/startup.kdl");
  rig.model.OnTime(0);
  CHECK(rig.model.HeldProcesses().workers.empty());
  CHECK(rig.model.HeldProcesses().apps.empty());
  rig.model.OnProcessReply(StartsApp{0}, OkReply(700), 0);
  const WorkerId id = rig.Connect(5);
  const auto held = rig.model.HeldProcesses();
  CHECK(held.workers.size() == 1);
  CHECK(std::cmp_equal(held.workers.at(0).pid, 100 + id));
  CHECK(held.apps.size() == 1);
  CHECK(held.apps.at(0).pid == 700);
}

void TestAWorkerWithNoPidYetIsNotHeld() {
  Rig rig;
  rig.Adopt();
  CHECK(rig.model.WorkerCount() == 1);
  CHECK(rig.model.HeldProcesses().workers.empty());
}

void TestATestClientThatFailedToStartIsNotHeld() {
  Rig rig;
  StartOneTestClient(rig, processes::ReplyStatus::kError, 13);
  CHECK(rig.model.HeldProcesses().apps.empty());
}

void TestATestClientIsHeldUntilItsEnded() {
  Rig rig;
  StartOneTestClient(rig, processes::ReplyStatus::kOk, 700);
  rig.model.OnEnded(
      processes::Ended{
          .pid = 700, .how = processes::EndedHow::kExited, .value = 0},
      5);
  CHECK(rig.model.HeldProcesses().apps.empty());
}

void TestAWorkerThatEndedIsNoLongerHeld() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  CHECK(rig.model.HeldProcesses().workers.size() == 1);
  rig.model.OnEnded(processes::Ended{.pid = static_cast<std::int32_t>(100 + id),
                                     .how = processes::EndedHow::kExited,
                                     .value = 0},
                    10);
  CHECK(rig.model.HeldProcesses().workers.empty());
}

void TestAGoneWorkerThatHeldAWindowAndHoldsNoneExitedWithStatusZero() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.model.OnWorker(id, worker::WindowGone{1}, 5);
  CHECK(rig.model.Windows().BottomToTop().empty());
  rig.model.OnEnded(processes::Ended{.pid = static_cast<std::int32_t>(100 + id),
                                     .how = processes::EndedHow::kGone,
                                     .value = 0},
                    10);
  CHECK(rig.output.printed.empty());
  CHECK(rig.output.closed == std::vector<AppId>{1});
  CHECK(rig.model.AppCount() == 0);
  CHECK(rig.output.starts.size() == 1);
}

// Ends the worker `id` as `gone` and expects it a crash: its line is printed,
// a worker is started again, and no app is closed.
void ExpectAGoneWorkerCrashed(Rig &rig, WorkerId id) {
  rig.model.OnEnded(processes::Ended{.pid = static_cast<std::int32_t>(100 + id),
                                     .how = processes::EndedHow::kGone,
                                     .value = 0},
                    10);
  CHECK(rig.output.printed ==
        std::vector<std::string>{"display-core: worker 101 ended: gone"});
  CHECK(rig.output.starts.size() == 2);
  CHECK(rig.output.closed.empty());
}

void TestAGoneWorkerThatStillHoldsAWindowCrashed() {
  Rig rig;
  ExpectAGoneWorkerCrashed(rig, rig.ConnectWithWindow());
}

void TestAGoneWorkerThatNeverHeldAWindowCrashed() {
  Rig rig;
  ExpectAGoneWorkerCrashed(rig, rig.Connect(5));
}

// A connection the startup file started, and its worker.
struct Connected {
  WorkerId worker = 0;
  AppId app = 0;
};

// The desktop, if asked, and then `count` found apps, each started by its
// startup node 5 seconds after the last, answered by the helper, and its
// worker connected and settled.
struct World {
  Connected desktop;
  std::vector<Connected> apps;
};

Connected ConnectStarted(Rig &rig, const ProcessPurpose &purpose,
                         AppId connection, std::uint32_t pid) {
  const WorkerId id = rig.output.starts.back().second;
  rig.model.OnProcessReply(purpose, OkReply(pid), 0);
  rig.model.OnProcessReply(StartsWorker{id},
                           OkReply(static_cast<std::uint32_t>(100 + id)), 0);
  rig.model.OnWorker(id, worker::Hello{.min_version = 11, .max_version = 11},
                     0);
  rig.Settle(id);
  return {.worker = id, .app = connection};
}

World StartWorld(Rig &rig, std::size_t apps, bool desktop = true,
                 std::optional<std::size_t> opener = std::nullopt,
                 std::optional<std::size_t> holder = std::nullopt) {
  std::vector<StartupEntry> nodes;
  if (desktop) {
    nodes.push_back(Node(StartupEntry::Kind::kDesktop));
  }
  for (std::size_t index = 0; index < apps; ++index) {
    nodes.push_back(
        Node(StartupEntry::Kind::kApp, "org.a." + std::to_string(index)));
  }
  rig.model.SetApps(Found(apps, opener, holder));
  rig.model.SetStartup(std::move(nodes), "/startup.kdl");
  World world;
  std::int64_t now = 0;
  if (desktop) {
    rig.model.OnTime(now);
    world.desktop =
        ConnectStarted(rig, StartsDesktop{}, rig.output.desktops.back(), 800);
    now += 5000;
  }
  for (std::size_t index = 0; index < apps; ++index) {
    rig.model.OnTime(now);
    world.apps.push_back(
        ConnectStarted(rig, StartsBundle{index}, rig.output.bundles.back().app,
                       static_cast<std::uint32_t>(500 + index)));
    // The desktop is told each app's new state, and answers its sync.
    if (desktop) {
      rig.Settle(world.desktop.worker, now);
    }
    now += 5000;
  }
  return world;
}

// Opens window `window` of the app, shown at 0, and settles its worker.
WindowKey OpenOf(Rig &rig, const Connected &app, std::uint32_t window) {
  rig.Open(app.worker, window);
  return WindowKey{.app = app.app, .id = window};
}

// The world of two apps and the desktop, and the first and second app's
// window 1.
struct TwoAppsWithAWindowEach {
  World world;
  WindowKey first;
  WindowKey second;
};

TwoAppsWithAWindowEach StartTwoAppsWithAWindowEach(Rig &rig) {
  World world = StartWorld(rig, 2);
  const WindowKey first = OpenOf(rig, world.apps.at(0), 1);
  const WindowKey second = OpenOf(rig, world.apps.at(1), 1);
  return {.world = std::move(world), .first = first, .second = second};
}

// The desktop opens a menu window `window`, and it takes the keyboard.
WindowKey OpenMenu(Rig &rig, const World &world, std::uint32_t window) {
  OpenDesktopWindow(rig, world.desktop.worker, window,
                    worker::WindowKind::kMenu,
                    PixelRect{.x = 100, .y = 28, .width = 200, .height = 90});
  return WindowKey{.app = world.desktop.app, .id = window};
}

void GoneOf(Rig &rig, const Connected &app, std::uint32_t window) {
  rig.model.OnWorker(app.worker, worker::WindowGone{window}, 0);
}

bool WasClosed(const Rig &rig, AppId app) {
  return std::ranges::find(rig.output.closed, app) != rig.output.closed.end();
}

std::size_t FocusMessages(const Rig &rig, const Connected &app) {
  return rig.output.To<worker::Focus>(app.worker).size();
}

// Two found apps with a window each, the second's on top and focused, and the
// desktop's bar.
struct TwoApps {
  World world;
  WindowKey first;
  WindowKey second;
};

TwoApps OpenTwoApps(Rig &rig) {
  TwoApps two;
  two.world = StartWorld(rig, 2);
  two.first = OpenOf(rig, two.world.apps.at(0), 1);
  two.second = OpenOf(rig, two.world.apps.at(1), 1);
  return two;
}

// Covers: desktop R15, R30: the snapshot's stack is the stack as it is, each
// normal window with its kind, its connection and its app
void TestTheSnapshotsStackHasEachNormalWindowsConnectionAndApp() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const auto snapshot = rig.model.Snapshot();
  CHECK(snapshot.stack.size() == 2);
  const StackEntry &first = snapshot.stack.at(0);
  CHECK(first.key == two.first);
  CHECK(first.kind == WindowKind::kNormal);
  CHECK(first.connection == Connection::kFoundApp);
  CHECK(first.app == 0);
  CHECK(snapshot.stack.at(1).key == two.second);
  CHECK(snapshot.stack.at(1).app == 1);
  CHECK(snapshot.focused == std::optional(two.second));
}

// Covers: desktop R15, R35: a window of the desktop's is in the stack with
// its kind and the desktop's connection
void TestTheSnapshotsStackHasTheDesktopsWindowsKindAndConnection() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  OpenDesktopWindow(rig, two.world.desktop.worker, 1, worker::WindowKind::kBar,
                    PixelRect{.x = 0, .y = 0, .width = 1280, .height = 28});
  const auto snapshot = rig.model.Snapshot();
  CHECK(snapshot.stack.size() == 3);
  const StackEntry &bar = snapshot.stack.at(2);
  CHECK(bar.key == (WindowKey{two.world.desktop.app, 1}));
  CHECK(bar.kind == WindowKind::kBar);
  CHECK(bar.connection == Connection::kDesktop);
}

// Covers: desktop R26, R30: the snapshot says whether a menu is shown and the
// window focus returns to
void TestTheSnapshotSaysTheMenuAndItsReturnWindow() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  CHECK(!rig.model.Snapshot().menu_shown);
  const WindowKey menu = OpenMenu(rig, two.world, 2);
  const auto snapshot = rig.model.Snapshot();
  CHECK(snapshot.menu_shown);
  CHECK(snapshot.menu_return == std::optional(two.second));
  CHECK(snapshot.focused == std::optional(menu));
}

// Covers: desktop R14, R20, R30: the snapshot has each found app's connection
// and its worker's not-responding mark
void TestTheSnapshotHasEachAppsConnectionAndNotRespondingMark() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  auto snapshot = rig.model.Snapshot();
  CHECK(snapshot.apps.size() == 2);
  CHECK(snapshot.apps.at(0).connected);
  CHECK(!snapshot.apps.at(1).not_responding);
  rig.model.OnWorker(two.world.apps.at(1).worker, worker::NotResponding{}, 0);
  snapshot = rig.model.Snapshot();
  CHECK(snapshot.apps.at(1).not_responding);
  CHECK(!snapshot.apps.at(0).not_responding);
}

// Covers: desktop R15, R30: a press that moves focus tells AppSessions once,
// and an event that moves none, never
void TestAPressThatMovesFocusTellsAppSessionsOnceAndAMotionNever() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  CHECK(rig.model.Apps().Focused() == std::optional<std::size_t>(1));
  const auto before = rig.model.FocusCalls();
  rig.MoveTo(50, 80, 20);
  CHECK(rig.model.FocusCalls().told == before.told);
  rig.Click(50, 80, 20);
  CHECK(rig.model.Windows().Focused() == std::optional(two.first));
  CHECK(rig.model.FocusCalls().told == before.told + 1);
  CHECK(rig.model.FocusCalls().asked == before.asked);
  CHECK(rig.model.Apps().Focused() == std::optional<std::size_t>(0));
}

// Covers: desktop R72: the focused window gone moves focus to the focused
// app's topmost remaining window, asked once at the event's end
void TestTheFocusedWindowGoneFocusesItsAppsTopmostWindowOnce() {
  Rig rig;
  const World world = StartWorld(rig, 1, false);
  const Connected &app = world.apps.at(0);
  const WindowKey lower = OpenOf(rig, app, 1);
  const WindowKey upper = OpenOf(rig, app, 2);
  CHECK(rig.model.Windows().Focused() == std::optional(upper));
  const auto before = rig.model.FocusCalls();
  GoneOf(rig, app, 2);
  CHECK(rig.model.Windows().Focused() == std::optional(lower));
  CHECK(rig.output.To<worker::Focus>(app.worker).back().window == 1);
  CHECK(rig.output.To<worker::Focus>(app.worker).back().focused);
  CHECK(rig.model.FocusCalls().asked == before.asked + 1);
  CHECK(rig.model.FocusCalls().told == before.told + 1);
}

// Covers: desktop R72, R15: no window of the app left, focus goes to none,
// and the focused app stays
void TestTheFocusedWindowGoneWithNoneLeftOfItsAppFocusesNoWindow() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const auto before = rig.model.FocusCalls();
  GoneOf(rig, two.world.apps.at(1), 1);
  CHECK(!rig.model.Windows().Focused().has_value());
  CHECK(rig.model.Apps().Focused() == std::optional<std::size_t>(1));
  CHECK(rig.model.FocusCalls().asked == before.asked + 1);
  CHECK(rig.model.FocusCalls().told == before.told + 1);
}

KeyPress SuperPress() {
  return KeyPress{.text = "",
                  .keysym = 0xffeb,
                  .keycode = 125,
                  .repeats = false,
                  .level1 = 0xffeb,
                  .level2 = 0xffeb};
}

// Escape pressed alone.
KeyPress EscapePress() {
  return KeyPress{.text = "",
                  .keysym = 0xff1b,
                  .keycode = 1,
                  .repeats = false,
                  .level1 = 0xff1b,
                  .level2 = 0xff1b};
}

KeyPress LetterPress(char letter, std::uint32_t code) {
  const auto level = static_cast<std::uint32_t>(letter);
  return KeyPress{.text = std::string(1, letter),
                  .keysym = level,
                  .keycode = code,
                  .repeats = true,
                  .level1 = level,
                  .level2 = level};
}

// Super held and `letter` pressed, as the keyboard would at `time`.
void PressSuperAnd(Rig &rig, char letter, std::uint32_t code,
                   std::int64_t time) {
  rig.model.OnInput(SuperPress(), time);
  rig.model.OnInput(LetterPress(letter, code), time);
}

// Whether the model asked to kill the app of process 501 with signal 9.
bool KilledTheAppOfPid501(const Rig &rig) {
  const auto signal =
      std::ranges::find_if(rig.output.requests, [](const Requested &request) {
        return std::holds_alternative<SignalsApp>(request.purpose);
      });
  return signal != rig.output.requests.end() && signal->signal.pid == 501 &&
         signal->signal.signal == 9;
}

// Covers: desktop R29, R72: Super+W sends `close` to the focused window and
// goes no further, and the window's going moves focus once
void TestSuperWClosesTheFocusedWindowAndItsGoingMovesFocusOnce() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const Connected &top = two.world.apps.at(1);
  PressSuperAnd(rig, 'w', 17, 100);
  const auto closes = rig.output.To<worker::Close>(top.worker);
  CHECK(closes.size() == 1);
  const bool closes_the_window = closes.size() == 1 && closes.at(0).window == 1;
  CHECK(closes_the_window);
  // Only the Super press went on to the window.
  CHECK(rig.output.To<worker::Key>(top.worker).size() == 1);
  const auto before = rig.model.FocusCalls();
  GoneOf(rig, top, 1);
  CHECK(!rig.model.Windows().Focused().has_value());
  CHECK(rig.model.FocusCalls().told == before.told + 1);
  CHECK(rig.model.FocusCalls().asked == before.asked + 1);
}

// Covers: desktop R29: a taken press ends the key repeat and starts none
void TestATakenPressMakesNoRepeatAndGoesToNoWorker() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const Connected &top = two.world.apps.at(1);
  rig.model.OnInput(SuperPress(), 100);
  rig.model.OnInput(LetterPress('q', 16), 200);
  rig.model.OnTime(1000);
  rig.model.OnTime(2000);
  // Only the Super press went on to the window, and no repeat followed.
  CHECK(rig.output.To<worker::Key>(top.worker).size() == 1);
}

// Covers: desktop R19, R72, R16: a force quit signals the app and removes its
// windows at once, moving focus once; its end then focuses the topmost window
// of an app that runs
void TestAForceQuitSignalsRemovesTheWindowsAndMovesFocusOnce() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const Connected &top = two.world.apps.at(1);
  rig.model.OnWorker(top.worker, worker::NotResponding{}, 0);
  rig.model.OnInput(SuperPress(), 100);
  const auto before = rig.model.FocusCalls();
  rig.model.OnInput(LetterPress('q', 16), 100);
  CHECK(KilledTheAppOfPid501(rig));
  CHECK(!rig.model.Windows().Find(two.second));
  CHECK(!rig.model.Windows().Focused().has_value());
  CHECK(rig.model.FocusCalls().told == before.told + 1);
  CHECK(rig.model.Apps().Focused() == std::optional<std::size_t>(1));
  rig.model.OnEnded(
      processes::Ended{
          .pid = 501, .how = processes::EndedHow::kKilled, .value = 9},
      200);
  CHECK(rig.model.Windows().Focused() == std::optional(two.first));
  CHECK(rig.model.Apps().Focused() == std::optional<std::size_t>(0));
  CHECK(rig.model.FocusCalls().told == before.told + 2);
}

// Covers: desktop R14, R16, R18: a stopped app's connection stays while its
// windows do, and ends with the last
void TestAStoppedAppsConnectionEndsWithItsLastWindow() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const Connected &first = two.world.apps.at(0);
  rig.model.OnEnded(
      processes::Ended{
          .pid = 500, .how = processes::EndedHow::kExited, .value = 0},
      100);
  CHECK(rig.model.Windows().Find(two.first) != nullptr);
  const auto stopped = rig.model.Snapshot();
  CHECK(stopped.stack.at(0).connection == Connection::kStoppedApp);
  CHECK(!stopped.apps.at(0).connected);
  CHECK(!WasClosed(rig, first.app));
  GoneOf(rig, first, 1);
  CHECK(WasClosed(rig, first.app));
}

// Covers: desktop R18: a stopped app with no window ends at once
void TestAStoppedAppWithNoWindowEndsItsConnectionAtOnce() {
  Rig rig;
  const World world = StartWorld(rig, 1, false);
  rig.model.OnEnded(
      processes::Ended{
          .pid = 500, .how = processes::EndedHow::kExited, .value = 0},
      100);
  CHECK(WasClosed(rig, world.apps.at(0).app));
}

// Covers: desktop R18: a found app's worker and connection stay when its
// last window is removed after a close nobody answered
void TestAFoundAppsLastWindowRemovedAfterACloseLeavesItsConnection() {
  Rig rig;
  const World world = StartWorld(rig, 1, false);
  const Connected &app = world.apps.at(0);
  const WindowKey key = OpenOf(rig, app, 1);
  rig.Close(key, 100);
  rig.model.OnTime(3200);
  CHECK(rig.model.Windows().Find(key) == nullptr);
  CHECK(!WasClosed(rig, app.app));
  CHECK(rig.model.WorkerCount() == 1);
}

// Covers: desktop R26: a menu closed returns focus to the window that had
// it, once, at the batch's end
void TestAMenuClosedReturnsFocusOnceByTheEndOfTheBatch() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const WindowKey menu = OpenMenu(rig, two.world, 2);
  const std::size_t focus_messages = FocusMessages(rig, two.world.apps.at(1));
  const auto before = rig.model.FocusCalls();
  GoneOf(rig, two.world.desktop, menu.id);
  rig.model.OnBatchEnd(two.world.desktop.worker);
  CHECK(rig.model.Windows().Focused() == std::optional(two.second));
  CHECK(FocusMessages(rig, two.world.apps.at(1)) == focus_messages + 1);
  CHECK(
      rig.output.To<worker::Focus>(two.world.apps.at(1).worker).back().focused);
  CHECK(rig.model.FocusCalls().asked == before.asked + 1);
  CHECK(rig.model.FocusCalls().told == before.told + 1);
  CHECK(!rig.model.Windows().MenuShown());
}

// Covers: desktop R26: with nothing after the removal, the next event gives
// focus back before it does anything else
void TestAMenuClosedWithNothingAfterItReturnsFocusAtTheNextEvent() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const WindowKey menu = OpenMenu(rig, two.world, 2);
  GoneOf(rig, two.world.desktop, menu.id);
  CHECK(!rig.model.Windows().Focused().has_value());
  rig.model.OnTime(10);
  CHECK(rig.model.Windows().Focused() == std::optional(two.second));
}

// Covers: desktop R26: another worker's message is the next event
void TestAnotherWorkersMessageGivesTheFocusBackBeforeItIsHandled() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const WindowKey menu = OpenMenu(rig, two.world, 2);
  GoneOf(rig, two.world.desktop, menu.id);
  rig.model.OnWorker(two.world.apps.at(0).worker, worker::Synced{0}, 10);
  CHECK(rig.model.Windows().Focused() == std::optional(two.second));
}

// Two apps with a menu of the desktop open over them, and the focus messages
// the top app had had by then.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct MenuOverTwoApps {
  explicit MenuOverTwoApps(Rig &rig)
      : two(OpenTwoApps(rig)),
        old_menu(OpenMenu(rig, two.world, 2)),
        focus_messages(FocusMessages(rig, two.world.apps.at(1))) {}

  TwoApps two;
  WindowKey old_menu;
  std::size_t focus_messages;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Covers: desktop R26: a menu removed and a menu shown in one batch of the
// desktop's messages gives no focus to the window under them in between
void TestAMenuSwitchedInOneBatchGivesFocusToNoWindowBetween() {
  Rig rig;
  const MenuOverTwoApps over(rig);
  const auto before = rig.model.FocusCalls();
  GoneOf(rig, over.two.world.desktop, over.old_menu.id);
  OpenDesktopWindow(rig, over.two.world.desktop.worker, 3,
                    worker::WindowKind::kMenu,
                    PixelRect{.x = 300, .y = 28, .width = 200, .height = 90});
  rig.model.OnBatchEnd(over.two.world.desktop.worker);
  const WindowKey new_menu{.app = over.two.world.desktop.app, .id = 3};
  CHECK(rig.model.Windows().Focused() == std::optional(new_menu));
  CHECK(rig.model.Windows().ReturnWindow() == std::optional(over.two.second));
  CHECK(FocusMessages(rig, over.two.world.apps.at(1)) == over.focus_messages);
  CHECK(rig.model.FocusCalls().told == before.told + 1);
  CHECK(rig.model.FocusCalls().asked == before.asked);
}

// The desktop shows the menu window 4, a submenu of the menu window 3.
void OpenSubmenu(Rig &rig, const TwoApps &two) {
  worker::Window submenu{.window = 4, .title = "s", .width = 100, .height = 80};
  submenu.kind = worker::WindowKind::kMenu;
  submenu.owner = 3;
  rig.model.OnWorker(two.world.desktop.worker, submenu, 0);
}

// Covers: file-tracking R36, ADR 0040: a submenu is a menu window that names
// its menu window as its owner, and is stacked above it
void TestAMenuWindowMayNameAMenuWindowAsItsOwner() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const WindowKey menu = OpenMenu(rig, two.world, 3);
  OpenSubmenu(rig, two);
  const auto *shown =
      Shown(rig, WindowKey{.app = two.world.desktop.app, .id = 4});
  CHECK(shown->owner == std::optional(menu));
  CHECK(rig.model.Windows().BottomToTop().back().key ==
        (WindowKey{two.world.desktop.app, 4}));
}

// Covers: file-tracking R36, desktop R26: a submenu that closes while its menu
// window stays gives the keyboard focus back to it, so Escape still reaches it
void TestASubmenuThatClosesGivesItsMenuWindowTheFocusBack() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const WindowKey menu = OpenMenu(rig, two.world, 3);
  OpenSubmenu(rig, two);
  CHECK(rig.model.Windows().Focused() ==
        std::optional(WindowKey{two.world.desktop.app, 4}));
  GoneOf(rig, two.world.desktop, 4);
  CHECK(rig.model.Windows().Focused() == std::optional(menu));
  rig.model.OnInput(EscapePress(), 100);
  CHECK(rig.output.To<worker::Key>(two.world.desktop.worker).size() == 1);
}

// Covers: file-tracking R36, ADR 0040: a menu window's owner is a menu window,
// and no other window
void TestAMenuWindowOwnedByAnythingButAMenuWindowIsAProtocolError() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  OpenBarAndDock(rig, two.world.desktop.worker);
  OpenMenu(rig, two.world, 3);
  worker::Window submenu{.window = 4, .title = "s", .width = 100, .height = 80};
  submenu.kind = worker::WindowKind::kMenu;
  submenu.owner = 1;
  rig.model.OnWorker(two.world.desktop.worker, submenu, 0);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.model.Windows().Find(WindowKey{two.world.desktop.app, 4}) ==
        nullptr);
}

// Covers: desktop R26: a menu shown first and then the old one removed
void TestAMenuShownBeforeTheOldOneIsRemovedKeepsTheReturnWindow() {
  Rig rig;
  const MenuOverTwoApps over(rig);
  OpenDesktopWindow(rig, over.two.world.desktop.worker, 3,
                    worker::WindowKind::kMenu,
                    PixelRect{.x = 300, .y = 28, .width = 200, .height = 90});
  GoneOf(rig, over.two.world.desktop, over.old_menu.id);
  rig.model.OnBatchEnd(over.two.world.desktop.worker);
  CHECK(rig.model.Windows().Focused() ==
        std::optional(WindowKey{over.two.world.desktop.app, 3}));
  CHECK(rig.model.Windows().ReturnWindow() == std::optional(over.two.second));
  CHECK(FocusMessages(rig, over.two.world.apps.at(1)) == over.focus_messages);
}

// Covers: desktop R26: a menu removed and a normal window another worker
// shows next focuses the new window, the window under the menu having had its
// focus back first
void TestAMenuRemovedAndANormalWindowShownNextFocusesTheNewWindow() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const WindowKey menu = OpenMenu(rig, two.world, 2);
  GoneOf(rig, two.world.desktop, menu.id);
  const WindowKey shown = OpenOf(rig, two.world.apps.at(0), 2);
  CHECK(rig.model.Windows().Focused() == std::optional(shown));
  const auto focus = rig.output.To<worker::Focus>(two.world.apps.at(1).worker);
  const bool had_it_back_then_lost_it = focus.size() >= 2 &&
                                        focus.at(focus.size() - 2).focused &&
                                        !focus.back().focused;
  CHECK(had_it_back_then_lost_it);
}

// Covers: desktop R26: a normal window shown while the menu is open becomes
// the window focus returns to
void TestANormalWindowShownBeforeTheMenuIsRemovedGetsTheFocusBack() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const WindowKey menu = OpenMenu(rig, two.world, 2);
  const WindowKey shown = OpenOf(rig, two.world.apps.at(0), 2);
  GoneOf(rig, two.world.desktop, menu.id);
  rig.model.OnBatchEnd(two.world.desktop.worker);
  CHECK(rig.model.Windows().Focused() == std::optional(shown));
}

// Covers: desktop R26: the desktop's connection ending inside an action
// closes its menu, and focus returns by the event's end
void TestTheDesktopsEndClosesItsMenuAndFocusReturnsByTheEventsEnd() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  static_cast<void>(OpenMenu(rig, two.world, 2));
  const auto before = rig.model.FocusCalls();
  rig.model.OnEnded(
      processes::Ended{
          .pid = 800, .how = processes::EndedHow::kKilled, .value = 9},
      100);
  CHECK(rig.model.Windows().Focused() == std::optional(two.second));
  CHECK(rig.model.FocusCalls().told == before.told + 1);
}

// Covers: desktop R26: Escape goes to the menu, which the desktop closes
void TestEscapeGoesToTheMenuAndItsClosingReturnsFocus() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const WindowKey menu = OpenMenu(rig, two.world, 2);
  rig.model.OnInput(EscapePress(), 100);
  CHECK(rig.output.To<worker::Key>(two.world.desktop.worker).size() == 1);
  GoneOf(rig, two.world.desktop, menu.id);
  rig.model.OnBatchEnd(two.world.desktop.worker);
  CHECK(rig.model.Windows().Focused() == std::optional(two.second));
}

// Covers: desktop R26: the window under the menu gone while it is open, so
// R72's answer is the focused app's topmost window
void TestAMenuClosedWhenItsReturnWindowIsGoneFocusesTheAppsTopmost() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const WindowKey second_window = OpenOf(rig, two.world.apps.at(1), 2);
  const WindowKey menu = OpenMenu(rig, two.world, 3);
  GoneOf(rig, two.world.apps.at(1), second_window.id);
  GoneOf(rig, two.world.desktop, menu.id);
  rig.model.OnBatchEnd(two.world.desktop.worker);
  CHECK(rig.model.Windows().Focused() == std::optional(two.second));
}

// The startup file names `org.a.0` again at 20000; gives the focus calls made
// before that.
auto ActivateTheFirstAppAgain(Rig &rig) {
  rig.model.SetStartup({Node(StartupEntry::Kind::kApp, "org.a.0")},
                       "/startup.kdl");
  auto before = rig.model.FocusCalls();
  rig.model.OnTime(20000);
  return before;
}

// Expects the first app to be the focused one, and the worker told once since
// `before`.
template <typename Calls>
void ExpectTheFirstAppFocusedAndToldOnce(const Rig &rig, const Calls &before) {
  CHECK(rig.model.Apps().Focused() == std::optional<std::size_t>(0));
  CHECK(rig.model.FocusCalls().told == before.told + 1);
}

// Covers: desktop R17: activating an app that shows no window leaves no
// window focused and makes it the focused app, past OnFocused(none)
void TestReopeningAnAppLeavesNoWindowFocusedAndTheAppFocused() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  GoneOf(rig, two.world.apps.at(0), 1);
  const auto before = ActivateTheFirstAppAgain(rig);
  CHECK(!rig.model.Windows().Focused().has_value());
  ExpectTheFirstAppFocusedAndToldOnce(rig, before);
}

// Covers: desktop R17: activating an app with windows raises them and
// focuses the topmost, once
void TestActivatingAnAppWithWindowsRaisesThemAndFocusesTheTopmost() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const auto before = ActivateTheFirstAppAgain(rig);
  CHECK(rig.model.Windows().BottomToTop().back().key == two.first);
  CHECK(rig.model.Windows().Focused() == std::optional(two.first));
  ExpectTheFirstAppFocusedAndToldOnce(rig, before);
}

// Covers: desktop R34: a request of the desktop's from an app that is not the
// desktop is a protocol error, whichever it is.
template <typename Request>
void ExpectAnAppsRequestIsRefused(const Request &request) {
  Rig rig;
  const WorkerId id = rig.Connect(5);
  rig.Open(id, 1);
  rig.model.OnWorker(id, request, 0);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.printed.at(0).contains("not the desktop"));
  CHECK(rig.output.requests.size() == 1);
}

void TestARequestOfTheDesktopFromAnotherAppIsAProtocolError() {
  ExpectAnAppsRequestIsRefused(worker::Activate{0});
  ExpectAnAppsRequestIsRefused(worker::QuitApp{0});
  ExpectAnAppsRequestIsRefused(worker::OpenSettings{0});
  ExpectAnAppsRequestIsRefused(worker::OpenAbout{0});
  ExpectAnAppsRequestIsRefused(worker::Pick{.app = 0, .item = 1});
}

// Covers: text-editor R14: an app's `open-document` is sent as an `open` to a
// running app that opens text.
void TestAnOpenDocumentIsSentToARunningOpener() {
  Rig rig;
  const World world = StartWorld(rig, 2, true, 1);
  rig.model.OnWorker(world.apps.at(0).worker,
                     worker::OpenDocument{"/users/user/a.txt"}, 0);
  const auto opens = rig.output.Of<worker::Open>();
  CHECK(opens.size() == 1);
  CHECK(opens.at(0).path == "/users/user/a.txt");
  CHECK(rig.output.printed.empty());
}

// Checks that the one `open` sent so far is of the path, and nothing printed.
void ExpectOneOpenOf(const Rig &rig, const std::string &path) {
  const auto opens = rig.output.Of<worker::Open>();
  CHECK(opens.size() == 1);
  CHECK(opens.at(0).path == path);
  CHECK(rig.output.printed.empty());
}

// Covers: text-editor R14: with the opener stopped, its start is begun and its
// `start` says `opening`, then the `open` follows.
void TestAnOpenDocumentStartsAStoppedOpenerWhoseStartSaysOpening() {
  Rig rig;
  rig.model.SetApps(Found(2, 1));
  rig.model.SetStartup({Node(StartupEntry::Kind::kApp, "org.a.0")},
                       "/startup.kdl");
  rig.model.OnTime(0);
  const Connected first =
      ConnectStarted(rig, StartsBundle{0}, rig.output.bundles.back().app, 500);
  CHECK(rig.output.bundles.size() == 1);
  rig.model.OnWorker(first.worker, worker::OpenDocument{"/users/user/a.txt"},
                     10);
  CHECK(rig.output.bundles.size() == 2);
  CHECK(rig.output.bundles.at(1).index == 1);
  static_cast<void>(
      ConnectStarted(rig, StartsBundle{1}, rig.output.bundles.back().app, 501));
  const auto starts = rig.output.Of<worker::Start>();
  CHECK(starts.size() == 2);
  CHECK(starts.at(1).opening);
  CHECK(!starts.at(0).opening);
  ExpectOneOpenOf(rig, "/users/user/a.txt");
}

// Covers: text-editor R14: with no app that opens text, the core prints a line.
void TestAnOpenDocumentWithNoOpenerPrintsItsLine() {
  Rig rig;
  const World world = StartWorld(rig, 1);
  rig.model.OnWorker(world.apps.at(0).worker,
                     worker::OpenDocument{"/users/user/a.txt"}, 0);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.printed.at(0) ==
        "display-core: no app opens /users/user/a.txt");
  CHECK(rig.output.requests.empty());
}

// Covers: text-editor R14: an `open-document` of the desktop's, or of a path
// that is not absolute or is over 4,095 bytes, is a protocol error.
void TestABadOpenDocumentIsAProtocolError() {
  Rig rig;
  const World world = StartWorld(rig, 2, true, 1);
  rig.model.OnWorker(world.desktop.worker, worker::OpenDocument{"/a"}, 0);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.requests.size() == 1);
  rig.model.OnWorker(world.apps.at(0).worker, worker::OpenDocument{"a/b"}, 0);
  CHECK(rig.output.printed.size() == 2);
  rig.model.OnWorker(world.apps.at(1).worker,
                     worker::OpenDocument{"/" + std::string(4095, 'a')}, 0);
  CHECK(rig.output.printed.size() == 3);
  CHECK(rig.output.Of<worker::Open>().empty());
}

// Covers: system-settings R7: a `set-variant` from a connection without the
// theme right is a protocol error and changes nothing: the desktop's, an
// app's of the edition without it, and an unidentified one's.
void TestASetVariantFromAWorkerWithoutTheRightIsAProtocolError() {
  Rig rig;
  const World world = StartWorld(rig, 2, true, std::nullopt, 1);
  const WorkerId unidentified = rig.Connect(9);
  rig.model.OnWorker(world.desktop.worker,
                     worker::SetVariant{worker::ThemeVariant::kDark}, 0);
  CHECK(rig.output.printed.size() == 1);
  rig.model.OnWorker(world.apps.at(0).worker,
                     worker::SetVariant{worker::ThemeVariant::kDark}, 0);
  CHECK(rig.output.printed.size() == 2);
  rig.model.OnWorker(unidentified,
                     worker::SetVariant{worker::ThemeVariant::kDark}, 0);
  CHECK(rig.output.printed.size() == 3);
  CHECK(rig.store.stored.empty());
  CHECK(rig.output.Of<worker::Variant>().empty());
}

// The one `variant` the worker was sent, in `dark`, and whether it was
// `requested`.
void ExpectOneDarkVariant(const Rig &rig, WorkerId id, bool requested) {
  const auto sent = rig.output.To<worker::Variant>(id);
  CHECK(sent.size() == 1);
  if (sent.size() == 1) {
    CHECK(sent.at(0).variant == worker::ThemeVariant::kDark);
    CHECK(sent.at(0).requested == requested);
  }
}

// The first command of a frame is the background, in the variant.
void ExpectBackgroundIn(const solibre::display::Frame &frame, Variant variant) {
  CHECK(std::get<solibre::display::FillRect>(frame.list.at(0)).colour ==
        SampleColour(ColourRole::kDesktopBackground, variant));
}

// Covers: system-settings R4, R8: the holder's `set-variant` switches every
// worker, `requested` to its own alone, and is stored.
void TestASetVariantFromTheHolderSwitchesEveryWorkerAndStores() {
  Rig rig;
  const World world = StartWorld(rig, 2, true, std::nullopt, 1);
  rig.model.OnWorker(world.apps.at(1).worker,
                     worker::SetVariant{worker::ThemeVariant::kDark}, 0);
  CHECK(rig.output.printed.empty());
  CHECK(rig.store.stored == std::vector<Variant>{Variant::kDark});
  ExpectOneDarkVariant(rig, world.desktop.worker, false);
  ExpectOneDarkVariant(rig, world.apps.at(0).worker, false);
  ExpectOneDarkVariant(rig, world.apps.at(1).worker, true);
  const auto frame = rig.model.BuildFrame(1);
  ExpectBackgroundIn(frame, Variant::kDark);
  CHECK(frame.full);
}

// Covers: system-settings R4: a `set-variant` naming the current variant does
// nothing: no switch, no message, nothing stored, nothing to draw.
void TestASetVariantNamingTheCurrentVariantDoesNothing() {
  Rig rig;
  const World world = StartWorld(rig, 1, false, std::nullopt, 0);
  Draw(rig, 1);
  Draw(rig, 0);
  rig.model.OnWorker(world.apps.at(0).worker,
                     worker::SetVariant{worker::ThemeVariant::kLight}, 0);
  CHECK(rig.store.stored.empty());
  CHECK(rig.output.Of<worker::Variant>().empty());
  CHECK(!rig.model.WantsFrame());
}

// Covers: system-settings R6: a change from elsewhere switches every worker,
// with no `requested`, and stores nothing; the same again changes nothing.
void TestAStoredVariantFromElsewhereSwitchesAndStoresNothing() {
  Rig rig;
  const World world = StartWorld(rig, 2, true, std::nullopt, 0);
  rig.model.OnStoredVariant(Variant::kDark);
  CHECK(rig.store.stored.empty());
  ExpectOneDarkVariant(rig, world.desktop.worker, false);
  ExpectOneDarkVariant(rig, world.apps.at(0).worker, false);
  ExpectOneDarkVariant(rig, world.apps.at(1).worker, false);
  CHECK(rig.model.WantsFrame());
  rig.model.OnStoredVariant(Variant::kDark);
  CHECK(rig.output.Of<worker::Variant>().size() == 3);
}

void TestAWorkerNotStartedYetGetsNoVariant() {
  Rig rig;
  rig.Adopt();
  rig.model.OnStoredVariant(Variant::kDark);
  CHECK(rig.output.Of<worker::Variant>().empty());
}

// Covers: system-settings R3: the model starts in the variant it is given, so
// its first frame and each `theme` are in it.
void TestTheModelStartsInTheVariantItIsGiven() {
  Rig rig(1, Variant::kDark);
  static_cast<void>(rig.Connect(5));
  CHECK(rig.output.theme_variants.size() == 1);
  CHECK(rig.output.theme_variants.at(0) == worker::ThemeVariant::kDark);
  ExpectBackgroundIn(rig.model.BuildFrame(1), Variant::kDark);
  CHECK(rig.store.stored.empty());
}

// Covers: text-editor R16: an app's `raise-window` raises its own normal
// window above the others and focuses it.
void TestAnAppsRaiseWindowRaisesAndFocusesItsOwnNormalWindow() {
  Rig rig;
  const auto [world, first, second] = StartTwoAppsWithAWindowEach(rig);
  CHECK(rig.model.Windows().Focused() == std::optional(second));
  rig.model.OnWorker(world.apps.at(0).worker, worker::RaiseWindow{1}, 0);
  CHECK(rig.model.Windows().Focused() == std::optional(first));
  CHECK(rig.model.Windows().BottomToTop().back().key == first);
  CHECK(rig.output.printed.empty());
  // Another app's window is not its own.
  rig.model.OnWorker(world.apps.at(0).worker, worker::RaiseWindow{2}, 0);
  CHECK(rig.output.printed.size() == 1);
}

// Covers: desktop R34: a request that names an app past the found apps is a
// protocol error of the desktop's.
template <typename Request>
void ExpectARequestPastTheAppsIsRefused(const Request &request) {
  Rig rig;
  const World world = StartWorld(rig, 2);
  rig.model.OnWorker(world.desktop.worker, request, 0);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.printed.at(0).contains("past the found apps"));
  CHECK(rig.output.requests.size() == 1);
}

void TestADesktopRequestPastTheFoundAppsIsAProtocolError() {
  ExpectARequestPastTheAppsIsRefused(worker::Activate{2});
  ExpectARequestPastTheAppsIsRefused(worker::QuitApp{2});
  ExpectARequestPastTheAppsIsRefused(worker::OpenSettings{2});
  ExpectARequestPastTheAppsIsRefused(worker::OpenAbout{2});
  ExpectARequestPastTheAppsIsRefused(worker::Pick{.app = 2, .item = 1});
}

// Covers: desktop R17, R34: the desktop's `activate` starts an app that is
// stopped.
void TestTheDesktopsActivateStartsAStoppedApp() {
  Rig rig;
  rig.model.SetApps(Found(2));
  const WorkerId desktop = ConnectDesktop(rig);
  rig.model.OnWorker(desktop, worker::Activate{1}, 0);
  CHECK(rig.output.bundles.size() == 1);
  CHECK(rig.output.bundles.at(0).index == 1);
  CHECK(rig.output.printed.empty());
}

// Covers: desktop R25, R27, R34: a `pick` of an app that isn't focused, or
// an item it has not, and Settings of an app that has none, are ignored.
void TestARequestThatNamesNothingItCanActOnIsIgnored() {
  Rig rig;
  const World world = StartWorld(rig, 2);
  rig.model.OnWorker(world.desktop.worker, worker::Pick{.app = 0, .item = 1},
                     0);
  rig.model.OnWorker(world.desktop.worker, worker::Pick{.app = 1, .item = 99},
                     0);
  rig.model.OnWorker(world.desktop.worker, worker::OpenSettings{1}, 0);
  CHECK(rig.output.printed.empty());
  CHECK(rig.output.requests.empty());
}

// Covers: desktop R39: `raise-window` raises a normal window of the desktop's
// above the other windows and focuses it.
void TestTheDesktopsRaiseWindowRaisesAndFocusesItsNormalWindow() {
  Rig rig;
  const World world = StartWorld(rig, 1);
  rig.Open(world.desktop.worker, 1);
  const WindowKey own{.app = world.desktop.app, .id = 1};
  const WindowKey other = OpenOf(rig, world.apps.at(0), 1);
  CHECK(rig.model.Windows().Focused() == std::optional(other));
  rig.model.OnWorker(world.desktop.worker, worker::RaiseWindow{1}, 0);
  CHECK(rig.model.Windows().Focused() == std::optional(own));
  CHECK(rig.model.Windows().BottomToTop().back().key == own);
  CHECK(rig.output.printed.empty());
}

// Covers: desktop R34, R39: `raise-window` of a window the desktop's
// connection doesn't hold, such as another connection's, is a protocol error
// that raises nothing.
void TestRaiseWindowOfAnotherConnectionsWindowIsAProtocolError() {
  Rig rig;
  const auto [world, first, second] = StartTwoAppsWithAWindowEach(rig);
  rig.model.OnWorker(world.desktop.worker, worker::RaiseWindow{1}, 0);
  CHECK(rig.output.printed.size() == 1);
  CHECK(rig.output.printed.at(0).contains("not one of its normal windows"));
  CHECK(rig.output.requests.size() == 1);
  CHECK(rig.model.Windows().Focused() == std::optional(second));
  CHECK(rig.model.Windows().BottomToTop().front().key == first);
}

// Covers: desktop R33, R34: a desktop that is started is sent each found
// app, with how many there are, and each app's state, and nothing of any
// other app.
void TestTheDesktopIsSentTheFoundAppsAndTheirStates() {
  Rig rig;
  const World world = StartWorld(rig, 2);
  const auto found = rig.output.To<worker::FoundApp>(world.desktop.worker);
  CHECK(found.size() == 2);
  const bool counted = found.size() == 2 && found.at(0).count == 2 &&
                       found.at(0).id == "org.a.0" &&
                       found.at(1).id == "org.a.1" &&
                       found.at(1).bundle == "/applications/a1.app";
  CHECK(counted);
  const auto states = rig.output.To<worker::AppState>(world.desktop.worker);
  CHECK(!states.empty());
  // No app is sent any of the desktop's messages.
  CHECK(rig.output.To<worker::FoundApp>(world.apps.at(0).worker).empty());
  CHECK(rig.output.To<worker::AppState>(world.apps.at(1).worker).empty());
}

// The `menus-begin`, one menu with an `Open` item of id 3 on `Super+O`, and
// the `menus-end` of the app's worker.
void SetTheAppsMenu(Rig &rig, const Connected &app) {
  rig.model.OnWorker(app.worker, worker::MenusBegin{}, 0);
  SendMenu(
      rig, app.worker, 0, "File",
      {worker::MenuItem{
          .item = 3, .title = "Open", .enabled = true, .shortcut = "Super+O"}});
  rig.model.OnWorker(app.worker,
                     worker::MenusEnd{.settings = false, .count = 1}, 0);
}

// Covers: desktop R22, R27, R28: a found app's menu set, then its shortcut,
// sends its worker `picked`, and the key goes no further.
void TestAFoundAppsMenuSetThenItsShortcutSendsPicked() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const Connected &top = two.world.apps.at(1);
  SetTheAppsMenu(rig, top);
  rig.model.OnInput(SuperPress(), 100);
  rig.model.OnInput(LetterPress('o', 24), 100);
  const auto picked = rig.output.To<worker::Picked>(top.worker);
  CHECK(picked.size() == 1);
  const bool is_open = picked.size() == 1 && picked.at(0).item == 3;
  CHECK(is_open);
  CHECK(rig.output.To<worker::Picked>(two.world.apps.at(0).worker).empty());
  // Only the Super press went on to the window.
  CHECK(rig.output.To<worker::Key>(top.worker).size() == 1);
}

// Covers: file-tracking R42: a menu's batches make its whole list, so the
// shortcut of the 40th item picks it, and the set is no protocol error.
void TestABatchedMenuSetThenAShortcutOfItsLastItemSendsPicked() {
  // jscpd:ignore-start (the same rig as the tests beside it)
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const Connected &top = two.world.apps.at(1);
  // jscpd:ignore-end
  rig.model.OnWorker(top.worker, worker::MenusBegin{}, 0);
  rig.model.OnWorker(top.worker,
                     worker::Menu{.menu = 0, .title = "Long", .count = 40}, 0);
  for (std::uint32_t from = 1; from <= 40; from += 32) {
    worker::MenuItems batch{.target = 0, .list = 0, .count = 40, .items = {}};
    for (std::uint32_t item = from; item < std::min(from + 32, 41U); ++item) {
      batch.items.push_back({.item = item,
                             .title = "Item",
                             .enabled = true,
                             .shortcut = item == 40 ? "Super+O" : ""});
    }
    rig.model.OnWorker(top.worker, std::move(batch), 0);
  }
  rig.model.OnWorker(top.worker, worker::MenuItemsEnd{.target = 0, .list = 0},
                     0);
  rig.model.OnWorker(top.worker,
                     worker::MenusEnd{.settings = false, .count = 1}, 0);
  rig.model.OnInput(SuperPress(), 100);
  rig.model.OnInput(LetterPress('o', 24), 100);
  CHECK(rig.output.printed.empty());
  const auto picked = rig.output.To<worker::Picked>(top.worker);
  CHECK(picked.size() == 1);
  const bool is_last = picked.size() == 1 && picked.at(0).item == 40;
  CHECK(is_last);
}

// Covers: toolkit-polish R46: the desktop is sent each item's check.
void TestTheDesktopIsSentTheFocusedAppsChecks() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const Connected &top = two.world.apps.at(1);
  rig.model.OnWorker(top.worker, worker::MenusBegin{}, 0);
  SendMenu(rig, top.worker, 0, "View",
           {worker::MenuItem{.item = 3,
                             .title = "Wrap",
                             .enabled = true,
                             .shortcut = "",
                             .checkable = true,
                             .checked = true}});
  rig.model.OnWorker(top.worker,
                     worker::MenusEnd{.settings = false, .count = 1}, 0);
  const auto batches =
      rig.output.To<worker::FocusedMenuItems>(two.world.desktop.worker);
  CHECK(!batches.empty());
  const bool checked = !batches.empty() && batches.back().items.size() == 1 &&
                       batches.back().items.at(0).checkable &&
                       batches.back().items.at(0).checked;
  CHECK(checked);
}

// Covers: file-tracking R42: the focused app's set goes to the desktop's
// worker as it comes: the focused app, each menu's head, its batches and
// end, and the end of the set.
void TestTheFocusedAppsSetPassesToTheDesktopsWorker() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const Connected &top = two.world.apps.at(1);
  const WorkerId desktop = two.world.desktop.worker;
  // The app is asked for its menus when it takes the focus; the set it
  // sends comes to the desktop's worker whole, never held by the core.
  rig.model.OnWorker(top.worker, worker::MenusBegin{}, 0);
  SendMenu(rig, top.worker, 0, "File",
           {worker::MenuItem{
               .item = 3, .title = "Open", .enabled = true, .shortcut = ""}});
  rig.model.OnWorker(top.worker,
                     worker::MenusEnd{.settings = false, .count = 1}, 0);
  const auto apps = rig.output.To<worker::FocusedApp>(desktop);
  const bool told = !apps.empty() && apps.back().app == 1;
  CHECK(told);
  const auto heads = rig.output.To<worker::FocusedMenu>(desktop);
  const bool head = heads.size() == 1 && heads.at(0).title == "File" &&
                    heads.at(0).count == 1;
  CHECK(head);
  CHECK(rig.output.To<worker::FocusedMenuItems>(desktop).size() == 1);
  CHECK(rig.output.To<worker::FocusedMenuItemsEnd>(desktop).size() == 1);
  CHECK(!rig.output.To<worker::FocusedMenusEnd>(desktop).empty());
  // An app that is not focused has its set counted and dropped.
  const std::size_t before = rig.output.To<worker::FocusedMenu>(desktop).size();
  const Connected &first = two.world.apps.at(0);
  rig.model.OnWorker(first.worker, worker::MenusBegin{}, 0);
  SendMenu(rig, first.worker, 0, "File",
           {worker::MenuItem{
               .item = 3, .title = "Open", .enabled = true, .shortcut = ""}});
  rig.model.OnWorker(first.worker,
                     worker::MenusEnd{.settings = false, .count = 1}, 0);
  CHECK(rig.output.To<worker::FocusedMenu>(desktop).size() == before);
  CHECK(rig.output.printed.empty());
}

// How many `send-menus` the core has sent the app of the two at `place`.
std::size_t SendMenusSentTo(const Rig &rig, const TwoApps &two,
                            std::size_t place) {
  return rig.output.To<worker::SendMenus>(two.world.apps.at(place).worker)
      .size();
}

// Covers: file-tracking R42: the app that takes the focus is asked for its
// menus, once, and the app that does not have it is not.
void TestTheAppThatTakesTheFocusIsSentSendMenus() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  CHECK(SendMenusSentTo(rig, two, 1) == 1);
  CHECK(SendMenusSentTo(rig, two, 0) == 1);
  CHECK(rig.output.printed.empty());
}

// Covers: file-tracking R42: the desktop's `menus-dropped` has the focused app
// asked for its menus again, and no other app is.
void TestTheDesktopsMenusDroppedAsksTheFocusedAppForItsMenusAgain() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  rig.model.OnWorker(two.world.desktop.worker, worker::MenusDropped{}, 0);
  CHECK(SendMenusSentTo(rig, two, 1) == 2);
  CHECK(SendMenusSentTo(rig, two, 0) == 1);
  CHECK(rig.output.printed.empty());
}

// Covers: file-tracking R42: an app that is not the desktop sends no
// `menus-dropped`.
void TestAnAppsMenusDroppedIsAProtocolError() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  rig.model.OnWorker(two.world.apps.at(1).worker, worker::MenusDropped{}, 0);
  CHECK(!rig.output.printed.empty());
}

// Covers: file-tracking R42: a list of 10,000 items passes batch by batch, and
// the core holds none of it: its count is checked, never the items.
void TestATenThousandItemMenuPassesBatchByBatch() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const Connected &top = two.world.apps.at(1);
  std::vector<worker::MenuItem> items;
  for (std::uint32_t item = 1; item <= 10000; ++item) {
    items.push_back(
        {.item = item, .title = "Item", .enabled = true, .shortcut = ""});
  }
  rig.model.OnWorker(top.worker, worker::MenusBegin{}, 0);
  SendMenu(rig, top.worker, 0, "Long", items);
  rig.model.OnWorker(top.worker,
                     worker::MenusEnd{.settings = false, .count = 1}, 0);
  CHECK(rig.output.printed.empty());
  const auto batches =
      rig.output.To<worker::FocusedMenuItems>(two.world.desktop.worker);
  CHECK(batches.size() == 313);
  CHECK(!rig.output.To<worker::FocusedMenusEnd>(two.world.desktop.worker)
             .empty());
}

// Covers: desktop R27, R28, R34: the desktop's `pick` of the focused app's
// enabled item sends the app `picked`.
void TestTheDesktopsPickSendsTheFocusedAppPicked() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const Connected &top = two.world.apps.at(1);
  SetTheAppsMenu(rig, top);
  rig.model.OnWorker(two.world.desktop.worker,
                     worker::Pick{.app = 1, .item = 3}, 0);
  const auto picked = rig.output.To<worker::Picked>(top.worker);
  const bool is_open = picked.size() == 1 && picked.at(0).item == 3;
  CHECK(is_open);
  // The core holds no menu, so an item the menus do not have goes on too, and
  // the app's worker drops it (file-tracking R29); an app that does not have
  // the focus gets none.
  rig.model.OnWorker(two.world.desktop.worker,
                     worker::Pick{.app = 1, .item = 4}, 0);
  rig.model.OnWorker(two.world.desktop.worker,
                     worker::Pick{.app = 0, .item = 3}, 0);
  CHECK(rig.output.To<worker::Picked>(top.worker).size() == 2);
  CHECK(rig.output.To<worker::Picked>(two.world.apps.at(0).worker).empty());
  CHECK(rig.output.printed.empty());
}

// Covers: desktop R19, R34: the desktop's `quit-app` of a running app asks it
// to quit, and of one that is not responding signals it at once.
void TestTheDesktopsQuitAppAsksOrSignalsTheApp() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const Connected &first = two.world.apps.at(0);
  const Connected &top = two.world.apps.at(1);
  rig.model.OnWorker(two.world.desktop.worker, worker::QuitApp{0}, 0);
  CHECK(rig.output.To<worker::Quit>(first.worker).size() == 1);
  rig.model.OnWorker(top.worker, worker::NotResponding{}, 0);
  rig.model.OnWorker(two.world.desktop.worker, worker::QuitApp{1}, 100);
  CHECK(KilledTheAppOfPid501(rig));
  CHECK(!rig.model.Windows().Find(two.second));
  CHECK(rig.output.To<worker::Quit>(top.worker).empty());
}

// Covers: desktop R25, R34: the desktop's `open-settings` of an app that
// handles Settings sends it `settings`.
void TestTheDesktopsOpenSettingsSendsSettingsToAnAppThatHandlesThem() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const Connected &top = two.world.apps.at(1);
  rig.model.OnWorker(two.world.desktop.worker, worker::OpenSettings{1}, 0);
  CHECK(rig.output.To<worker::Settings>(top.worker).empty());
  rig.model.OnWorker(top.worker, worker::MenusBegin{}, 0);
  rig.model.OnWorker(top.worker, worker::MenusEnd{.settings = true, .count = 0},
                     0);
  rig.model.OnWorker(two.world.desktop.worker, worker::OpenSettings{1}, 0);
  CHECK(rig.output.To<worker::Settings>(top.worker).size() == 1);
}

// Covers: toolkit-parts R32: the desktop's `open-about` of a running app
// sends it `about`.
void TestTheDesktopsOpenAboutSendsAboutToARunningApp() {
  Rig rig;
  const TwoApps two = OpenTwoApps(rig);
  const Connected &top = two.world.apps.at(1);
  rig.model.OnWorker(two.world.desktop.worker, worker::OpenAbout{1}, 0);
  CHECK(rig.output.To<worker::About>(top.worker).size() == 1);
  CHECK(rig.output.printed.empty());
}

// Covers: toolkit-parts R31: `start` carries the app's About values, with its
// name, id and icon from the manifest.
void TestAFoundAppsStartCarriesItsAboutValues() {
  FoundApp app;
  app.icon = "ic";
  app.about.version = "1.2";
  app.about.credits = "Thanks";
  app.about.website = "https://e.example";
  const worker::Start start = StartOfAnEditionApp(app);
  CHECK(start.about.name == "E" && start.about.id == "org.e.0" &&
        start.about.icon == "ic");
  CHECK(start.about.version == "1.2" && start.about.credits == "Thanks" &&
        start.about.website == "https://e.example" &&
        start.about.build.empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAHeldProcessIsAWorkerWithAPidOrATestClientNotYetEnded();
  TestAWorkerWithNoPidYetIsNotHeld();
  TestATestClientThatFailedToStartIsNotHeld();
  TestATestClientIsHeldUntilItsEnded();
  TestAWorkerThatEndedIsNoLongerHeld();
  TestAGoneWorkerThatHeldAWindowAndHoldsNoneExitedWithStatusZero();
  TestAGoneWorkerThatStillHoldsAWindowCrashed();
  TestAGoneWorkerThatNeverHeldAWindowCrashed();
  TestTheNinthUnidentifiedConnectionIsRefused();
  TestAnAdoptedAppStartsItsWorker();
  TestAWorkerThatCannotBeStartedIsAnErrorReply();
  TestTheHelpersErrorReplyClosesTheAppToo();
  TestTheOpeningMessagesAreOneSendWithOneSync();
  TestAFoundAppsWorkerIsToldTheBundleFolderItWasStartedFrom();
  TestAnEditionAppsWorkerIsToldItsFolderInTheEditionsRoot();
  TestAFoundAppWithTheThemeRightIsToldSoInItsStart();
  TestTheDesktopsWorkerIsToldItIsTheDesktopAndItsServiceBundle();
  TestAnUnidentifiedConnectionsWorkerIsToldNoBundleAndNoDesktop();
  TestEachWorkerIsSentTheScreensSizeInUnitsRightAfterStart();
  TestAStartupAppIsStartedThroughItsBundleAndItsWorkerOnItsOwnConnection();
  TestTheHelpersReplysPidIsTheAppsRunAndIsClaimedUnderApps();
  TestAStartupAppThatNamesNoFoundAppPrintsItsLineAndTheNextOneStarts();
  TestAConnectionThatCannotBeMadePrintsTheStartsLineAndEndsTheStart();
  TestAnErrorReplyPrintsTheStartsLineAndClosesTheAppsConnection();
  TestAnAppStartedAtTheLimitOfSixteenConnectionsStartsNothingAndSaysWhy();
  TestTheDesktopStartsOnItsOwnConnectionAndItsPidIsHeldUnderDesktop();
  TestAFailedDesktopStartPrintsItsLineAndIsTriedAgainAfterOneSecond();
  TestAnErrorReplyForTheDesktopClosesItsConnectionAndItIsTriedAgain();
  TestAnEndedProcessIsAnAppsRunNoMoreAndIsNotClaimed();
  TestTheAppsRecordIsWrittenAtOnceAndThenNoMoreOftenThanEverySecond();
  TestASignalAnAppSessionAsksForGoesToTheHelperForNoWorker();
  TestTheFirstTestClientStartsAtOnce();
  TestTheNextTestClientStartsWhenTheFirstOnesWindowIsShown();
  TestTheNextTestClientStartsFiveSecondsAfterTheLastWhenNoWindowCame();
  TestAFailureToStartATestClientIsPrintedAndTheNextOneStillStarts();
  TestAnErrorReplyForATestClientIsPrintedWithItsTitle();
  TestNoStartupStartsNoTestClient();
  TestATestClientFromTheStartupFileHasNoAppSoNoTileAndNoAppMenu();
  TestAMessageBeforeHelloIsAProtocolError();
  TestHelloWithNoCommonVersionIsAProtocolError();
  TestAProtocolErrorKillsTheWorkerOnce();
  TestAWindowIsPlacedRaisedFocusedAndDamaged();
  TestANewWindowTakesTheFocusFromTheOneThatHadIt();
  TestADesktopWindowIsPlacedWhereItSaysAboveTheNormalOnesAndNotFocused();
  TestABarAndADockTakeNoKeyboardFocus();
  TestAMenuWindowTakesKeyboardFocusFromTheWindowThatHadIt();
  TestADialogIsPlacedDirectlyAboveItsOwner();
  TestADialogOfAWindowThatIsNotThereIsAProtocolError();
  TestAPanelWindowFromTheDesktopIsAProtocolError();
  TestAPanelWindowOfAnAppThatIsNotFocusedIsHiddenAndTakesNoFocus();
  TestTheButtonsOfAWindowAreTheOnesItAskedFor();
  TestAPopUpOfTheFocusedWindowTakesTheKeyboardFocus();
  TestAPopUpIsPlacedFromItsOwnersContent();
  TestAPopUpOfAWindowWithoutTheFocusIsClosedWithNoFault();
  TestASecondPopUpOrOneTooBigIsAProtocolError();
  TestAPressOutsideAPopUpClosesItAndGivesTheFocusBack();
  TestAPressOnAPopUpIsTheAppsAndKeepsItOpen();
  TestAPopUpGoesWithItsOwner();
  TestADesktopWindowFromAnotherWorkerIsAProtocolError();
  TestAMenuSetFromAWorkerIsTakenWithNoError();
  TestAMenuOutsideItsSetIsAProtocolError();
  TestARequestOfTheDesktopFromAnotherAppIsAProtocolError();
  TestAnOpenDocumentIsSentToARunningOpener();
  TestAnOpenDocumentStartsAStoppedOpenerWhoseStartSaysOpening();
  TestAnOpenDocumentWithNoOpenerPrintsItsLine();
  TestABadOpenDocumentIsAProtocolError();
  TestASetVariantFromAWorkerWithoutTheRightIsAProtocolError();
  TestASetVariantFromTheHolderSwitchesEveryWorkerAndStores();
  TestASetVariantNamingTheCurrentVariantDoesNothing();
  TestAStoredVariantFromElsewhereSwitchesAndStoresNothing();
  TestAWorkerNotStartedYetGetsNoVariant();
  TestTheModelStartsInTheVariantItIsGiven();
  TestAnAppsRaiseWindowRaisesAndFocusesItsOwnNormalWindow();
  TestADesktopRequestPastTheFoundAppsIsAProtocolError();
  TestTheDesktopsActivateStartsAStoppedApp();
  TestARequestThatNamesNothingItCanActOnIsIgnored();
  TestTheDesktopsRaiseWindowRaisesAndFocusesItsNormalWindow();
  TestRaiseWindowOfAnotherConnectionsWindowIsAProtocolError();
  TestTheDesktopIsSentTheFoundAppsAndTheirStates();
  TestAFoundAppsMenuSetThenItsShortcutSendsPicked();
  TestABatchedMenuSetThenAShortcutOfItsLastItemSendsPicked();
  TestTheDesktopIsSentTheFocusedAppsChecks();
  TestTheFocusedAppsSetPassesToTheDesktopsWorker();
  TestTheAppThatTakesTheFocusIsSentSendMenus();
  TestTheDesktopsMenusDroppedAsksTheFocusedAppForItsMenusAgain();
  TestAnAppsMenusDroppedIsAProtocolError();
  TestATenThousandItemMenuPassesBatchByBatch();
  TestTheDesktopsPickSendsTheFocusedAppPicked();
  TestTheDesktopsQuitAppAsksOrSignalsTheApp();
  TestTheDesktopsOpenSettingsSendsSettingsToAnAppThatHandlesThem();
  TestTheDesktopsOpenAboutSendsAboutToARunningApp();
  TestAFoundAppsStartCarriesItsAboutValues();
  TestASecondBarFromTheDesktopIsAProtocolError();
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
  TestEachCloseClickSendsCloseAndTheFirstDeadlineStays();
  TestAWindowGoneAfterACloseLeavesNothingWaiting();
  TestTheLastWindowGoneOfAWorkerWhoseAppIsThereKillsNothing();
  TestAWorkerEndedByTheCoreIsNotKilledAndClosedTwice();
  TestAFramesDamageIsOffsetToTheWindowAndWanted();
  TestAWorkersFramesAreCountedAsFullAboveHalfTheBuffer();
  TestAFocusChangeDamagesTheTitleBarOfTheWindowThatLostIt();
  TestAWindowTitleDamagesTheTitleBarAndChangesTheRecord();
  TestAKeyGoesOnlyToTheFocusedWindowsWorker();
  TestAKeyWithNoWindowFocusedGoesToNoWorker();
  TestAPressOverNoWindowFocusesNoneAndTheCursorIsTheArrow();
  TestAScrollGoesToTheWorkerOfTheWindowUnderThePointer();
  TestAScrollOverNoWindowGoesToNoWorker();
  TestTheCursorIsTheIBeamOverAWindowThatAskedForTheTextShape();
  TestACursorForAWindowThatIsNotOpenIsAProtocolError();
  TestAWindowTakesItsMinimumAndResizableFromItsWorker();
  TestAWindowOfAWorkerThatGaveNoMinimumHasTheSmallestAndIsNotResizable();
  TestTheCursorOverAResizeAreaIsTwoHeadedAndKeptDuringTheResize();
  TestOneResizeIsOutstandingUntilItIsAnswered();
  TestTheNewestSizeIsSentOnceTheLastResizeIsAnswered();
  TestARefusedResizeIsNotOutstandingAndIsDueSixteenMillisecondsLater();
  TestNoTryIsMadeBeforeTheRetryAndMotionDoesNotMoveIt();
  TestTheRetryTriesTheNewestSizeAndAgainSixteenMillisecondsAfterARefusal();
  TestARetryTheConnectionTakesLeavesNoDeadlineAndMakesTheResizeOutstanding();
  TestARetryOfASizeBackAtTheLastSentOneIsNotMadeAndLeavesNoDeadline();
  TestARetryDueWhenTheWorkerGoesLeavesNoDeadline();
  TestAResizedThatAnswersNothingIsAProtocolError();
  TestAResizedOfAnotherSizeThanTheResizeIsAProtocolError();
  TestAWindowCreatedAgainAtAnotherSizeKeepsTheShownSizeAndIsToldToResize();
  TestAWindowCreatedAgainAtTheShownSizeIsToldNothing();
  TestAResizedWindowShowsItsLatestFrameAtItsTopLeftUntilTheNewOneArrives();
  TestARepeatingKeyHeldFiveHundredMillisecondsIsSentAgainEveryThirtyThree();
  TestTheNextRepeatIsDueThirtyThreeMillisecondsAfter();
  TestTheReleaseOfTheRepeatingKeyEndsTheRepeat();
  TestAnotherKeysPressOrAKeyThatDoesNotRepeatMakesNoRepeat();
  TestLosingKeyboardFocusEndsTheRepeat();
  TestAPressOverAWindowRaisesAndFocusesItAndTellsBothWorkers();
  TestAPressIsRoutedByTheLogicalPositionAtScaleTwo();
  TestAClickOnTheCloseButtonClosesTheWindowAndWaitsThreeSeconds();
  TestTheCloseButtonUnderThePointerIsDrawnHovered();
  TestADragMovesTheWindowAndTheRecordSaysSo();
  TestOnlyMessagesOtherThanSyncAndReleaseArmASync();
  TestAnAnswerSendsTheNextSyncWhenMessagesWereSentSince();
  TestASyncNotAnsweredInASecondMarksOnlyTheStuckWorkersWindows();
  TestNotRespondingMarksTheWorkersWindowsAndRespondingEndsIt();
  TestTheMarkIsPrintedOnceAndRecordedUntilRespondingEndsIt();
  TestARespondingThatNothingMarkedChangesNothing();
  TestASyncAnswerNeverClearsNotResponding();
  TestRespondingNeverClearsTheSyncWatchdogsMarkAndASyncAnswerKeepsTheOther();
  TestAWorkerStillSilentThreeSecondsLaterIsKilledOnce();
  TestTheAnswerMakesTheWindowsResponsiveAgain();
  TestAWorkerWithNoSyncOutstandingIsNotChecked();
  TestARemovedWindowIsNoLongerHovered();
  TestAStuckWorkersWindowsStayMarkedWhenItsAppIsGone();
  TestAnExitOfZeroRemovesTheWindowsAndClosesTheCopy();
  TestACrashPrintsItsLineAndStartsANewWorkerAtOnce();
  TestAnExitWithAStatusIsACrashToo();
  TestACrashedWorkersWindowKeepsItsLastFrameAndIsUnresponsive();
  TestAWindowCreatedAgainKeepsItsPlaceStackingAndFocus();
  TestARecreatedWindowIsResponsiveFromItsFirstFrame();
  TestAWindowNotCreatedAgainInFiveSecondsIsRemoved();
  TestTheFourthCrashInAMinuteRemovesTheWindowsAndStartsNoWorker();
  TestCrashesFarApartAreNotTooMany();
  TestAChannelEndingFirstKillsTheWorkerWithoutALine();
  TestAProtocolErrorsKillIsACrash();
  TestEveryEndRemovesTheReconnectSocket();
  TestAnEndOfAProcessTheCoreDoesNotKnowChangesNothing();
  TestTheOldWorkersBuffersAreNeverReleasedToTheNewOne();
  TestARestartThatCannotStartRemovesTheAppsWindows();
  TestAnEndedWorkersChannelIsClosed();
  TestAnErrorReplyClosesTheWorkersChannel();
  TestAPacketTheDecoderRefusedIsAProtocolErrorWithItsProblem();
  TestARecreatedWindowTakesTheNewTitleAndTheFocusIsSentToItsWorker();
  TestAFrameFromAStuckRestartedWorkerDoesNotMakeItsWindowResponsive();
  TestAFrameFromARestartedWorkerWhoseAppIsGoneKeepsTheMark();
  TestAnExitOfZeroAfterTheCoreKilledTheWorkerIsStillACrash();
  TestAWorkerThatHasBeenCondemnedIsNotServedAnyMore();
  TestAWindowTheCoreRemovesReleasesTheBuffersItHeldAndAnswersLaterFrames();
  TestARemovedWindowIsNoLongerAwaitedAfterACrash();
  TestTheNewWorkerOfAnAppWhoseWindowTheCoreRemovedIsEnded();
  TestTheNewWorkerOfAnAppThatNeverCreatesItsWindowAgainKeepsItsConnection();
  TestACrashKilledWorkerWhoseLastWindowIsRemovedStartsNoWorkerButSaysItEnded();
  TestAnAppThatEndsAfterACrashTakesItsOldWindowsWithIt();
  TestARestartedWorkersWindowStaysMarkedUntilItsFirstFrame();
  TestAFrameWhoseDamageIsOffTheScreenIsShownAtOnce();
  TestARecordNamesTheAppsNewWorkerForAWindowNotCreatedAgainYet();
  TestAFrameAtScaleTwoDamagesTheDevicePixelsOfTheWindow();
  TestDamageInsideTheScaledContentBoxIsOnScreenAtScaleTwo();
  TestDamageOutsideTheScaledContentBoxIsCutAwayAtScaleTwo();
  TestAFrameUnderAnotherWindowIsShownAtOnceAtScaleTwo();
  TestTheRecordIsInDevicePixelsAtScaleTwo();
  TestTheSnapshotsStackHasEachNormalWindowsConnectionAndApp();
  TestTheSnapshotsStackHasTheDesktopsWindowsKindAndConnection();
  TestTheSnapshotSaysTheMenuAndItsReturnWindow();
  TestTheSnapshotHasEachAppsConnectionAndNotRespondingMark();
  TestAPressThatMovesFocusTellsAppSessionsOnceAndAMotionNever();
  TestTheFocusedWindowGoneFocusesItsAppsTopmostWindowOnce();
  TestTheFocusedWindowGoneWithNoneLeftOfItsAppFocusesNoWindow();
  TestSuperWClosesTheFocusedWindowAndItsGoingMovesFocusOnce();
  TestATakenPressMakesNoRepeatAndGoesToNoWorker();
  TestAForceQuitSignalsRemovesTheWindowsAndMovesFocusOnce();
  TestAStoppedAppsConnectionEndsWithItsLastWindow();
  TestAStoppedAppWithNoWindowEndsItsConnectionAtOnce();
  TestAFoundAppsLastWindowRemovedAfterACloseLeavesItsConnection();
  TestAMenuClosedReturnsFocusOnceByTheEndOfTheBatch();
  TestAMenuClosedWithNothingAfterItReturnsFocusAtTheNextEvent();
  TestAnotherWorkersMessageGivesTheFocusBackBeforeItIsHandled();
  TestAMenuSwitchedInOneBatchGivesFocusToNoWindowBetween();
  TestAMenuWindowMayNameAMenuWindowAsItsOwner();
  TestASubmenuThatClosesGivesItsMenuWindowTheFocusBack();
  TestAMenuWindowOwnedByAnythingButAMenuWindowIsAProtocolError();
  TestAMenuShownBeforeTheOldOneIsRemovedKeepsTheReturnWindow();
  TestAMenuRemovedAndANormalWindowShownNextFocusesTheNewWindow();
  TestANormalWindowShownBeforeTheMenuIsRemovedGetsTheFocusBack();
  TestTheDesktopsEndClosesItsMenuAndFocusReturnsByTheEventsEnd();
  TestEscapeGoesToTheMenuAndItsClosingReturnsFocus();
  TestAMenuClosedWhenItsReturnWindowIsGoneFocusesTheAppsTopmost();
  TestReopeningAnAppLeavesNoWindowFocusedAndTheAppFocused();
  TestActivatingAnAppWithWindowsRaisesThemAndFocusesTheTopmost();
  return check_status();
}
