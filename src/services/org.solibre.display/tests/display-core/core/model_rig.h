// The model's rig for its tests: a fake output, pixel mapper and variant
// store, and a model over them with each worker at pid 100 plus its id.
#ifndef TESTS_DISPLAY_CORE_CORE_MODEL_RIG_H_
#define TESTS_DISPLAY_CORE_CORE_MODEL_RIG_H_

// jscpd:ignore-start (each test names the headers it uses)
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
#include "../../drawing/fixtures.h"
#include "core/display_model.h"
#include "core/found_apps.h"
#include "core/frame_stats.h"
#include "core/messages.h"
#include "core/pixels.h"
#include "core/variant_store.h"
#include "core/windows.h"
#include "protocol/processes.h"
#include "protocol/worker.h"

// The ids, sizes and times are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::display::testing {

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
inline processes::Reply OkReply(std::uint32_t pid) {
  return {.status = processes::ReplyStatus::kOk, .value = pid};
}

// Window `number`'s `window` message: titled `name` and `wide` by `high`
// units, of the plain kind and not resizable.
inline worker::Window WindowOf(std::uint32_t number, std::string name = "w",
                               std::int32_t wide = 200,
                               std::int32_t high = 100) {
  return {.window = number,
          .title = std::move(name),
          .width = wide,
          .height = high};
}

// The same window made resizable, with a minimum of 100 by 80 units.
inline worker::Window ResizableWindowOf(std::uint32_t number,
                                        std::string name = "w",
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
    model.OnWorker(id, worker::Hello{.min_version = 13, .max_version = 13}, 0);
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
    model.OnWorker(next, worker::Hello{.min_version = 13, .max_version = 13},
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
// Draws a frame the way the loop does, and tells the model it was shown.
inline solibre::display::Frame Draw(Rig &rig, std::size_t buffer) {
  auto frame = rig.model.BuildFrame(buffer);
  rig.model.FrameShown(buffer);
  return frame;
}

// Window 1 of worker 1, which the case needs to exist: it is checked here.
inline const auto *TheWindow(const Rig &rig) {
  const auto *window = rig.model.Windows().Find(WindowKey{.app = 1, .id = 1});
  CHECK(window != nullptr);
  return window;
}

}  // namespace solibre::display::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

#endif  // TESTS_DISPLAY_CORE_CORE_MODEL_RIG_H_
