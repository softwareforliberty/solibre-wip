// The display core's composition.
#include "display.h"

#include <solibre/identities.h>
#include <solibre/paths.h>

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <expected>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/display_model.h"
#include "core/found_apps.h"
#include "core/frame_pump.h"
#include "core/frame_stats.h"
#include "core/input_events.h"
#include "core/messages.h"
#include "core/output.h"
#include "core/scene.h"
#include "core/session.h"
#include "core/settings.h"
#include "core/startup.h"
#include "devices/input.h"
#include "devices/keymap.h"
#include "devices/screens.h"
#include "drawing/draw_list.h"
#include "drawing/theme.h"
#include "kit/clock.h"
#include "kit/event_loop.h"
#include "protocol/processes.h"
#include "render/cpu_renderer.h"
#include "shared/devices.h"
#include "sys/app_folders.h"
#include "sys/app_socket.h"
#include "sys/device_client.h"
#include "sys/drm.h"
#include "sys/files.h"
#include "sys/font_files.h"
#include "sys/helper_connection.h"
#include "sys/locations.h"
#include "sys/output.h"
#include "sys/process_client.h"
#include "sys/settle_signal.h"
#include "sys/stored_variant.h"
#include "sys/worker_channels.h"
#include "text/fonts.h"

namespace solibre::display {

namespace {

constexpr std::size_t kFileLimit = 65536;
// How long after it opened the config the core waits for the stored variant
// before it makes its model (system-settings R3).
constexpr std::chrono::seconds kFirstVariantWait{1};
constexpr std::string_view kCannotOpenResource = "cannot open resource";

// Which helper a line is about (R15, R16).
enum class HelperKind { kDevice, kProcess };

std::string_view NameOf(HelperKind kind) {
  return kind == HelperKind::kDevice ? "device" : "process";
}

std::string Reason(int error) { return std::strerror(error); }

// The line of a change a helper's client found, if it is one that ends the core
// (R16): the helper stopped, or sent what the core rejects.
std::optional<std::string> ChangeMessage(HelperKind kind,
                                         const HelperChange &change) {
  switch (change.kind) {
    case HelperChange::Kind::kNone:
      return std::nullopt;
    case HelperChange::Kind::kProtocolError:
      return HelperProblemMessage(NameOf(kind), change.problem);
    case HelperChange::Kind::kEnded:
    case HelperChange::Kind::kStopped:
      return LostHelperMessage(NameOf(kind));
  }
  return std::nullopt;
}

// The message of a helper that could not be reached at the start (R15): the
// protocol error it found, if it did, or the last try's reason.
template <typename Client>
std::string UnreachedMessage(HelperKind kind, Client &client, int error) {
  if (const auto found = ChangeMessage(kind, client.TakeChange())) {
    return *found;
  }
  return CannotReachHelperMessage(NameOf(kind), Reason(error));
}

// A settings file's text. A file that is there but can't be read is as
// invalid as one with bad contents: its message, and the defaults.
std::optional<std::string> ReadSettings(const std::string &path) {
  auto text = ReadSmallFile(path, kFileLimit);
  if (!text) {
    PrintError(FileProblemMessage(path, "invalid settings"));
    return std::nullopt;
  }
  return *std::move(text);
}

std::optional<std::string_view> View(const std::optional<std::string> &text) {
  return text ? std::optional<std::string_view>(*text) : std::nullopt;
}

KeyboardSettings LoadKeyboardSettings() {
  const std::string path = SettingsFile("keyboard.kdl");
  const auto text = ReadSettings(path);
  auto read = ReadKeyboardSettings(View(text));
  if (read.problem) {
    PrintError(FileProblemMessage(path, *read.problem));
  }
  return std::move(read.settings);
}

double LoadScale() {
  const std::string path = SettingsFile("display.kdl");
  const auto text = ReadSettings(path);
  const auto read = ReadDisplaySettings(View(text));
  if (read.problem) {
    PrintError(FileProblemMessage(path, *read.problem));
  }
  return read.scale;
}

// One screen device the helper opened, and what the kernel says of it. The
// `Screen` borrows the descriptor, so it must go first.
struct Candidate {
  DeviceHandle device;
  Screen screen;
};

// Ends a candidate's use of its descriptor, and gives it back to the helper.
void GiveBack(DeviceClient &client, Candidate candidate) {
  { const Screen done = std::move(candidate.screen); }
  client.Close(std::move(candidate.device));
}

// Opens each listed screen device through the helper and reads it. The ones
// that fail to open or to read are left out; the rest are given, with what the
// kernel says of each in `infos`, in the same order.
std::vector<Candidate> OpenCandidates(DeviceClient &client,
                                      const std::vector<ScreenDevice> &listed,
                                      std::vector<ScreenInfo> &infos) {
  std::vector<Candidate> candidates;
  for (const ScreenDevice &listing : listed) {
    auto device = client.Open(listing.devnode, kOpenReadWrite);
    if (!device) {
      continue;
    }
    auto screen = Screen::Read(device->fd.Get());
    if (!screen) {
      client.Close(std::move(*device));
      continue;
    }
    infos.push_back(screen->Info());
    candidates.push_back(
        {.device = std::move(*device), .screen = std::move(*screen)});
  }
  return candidates;
}

// Opens every screen device through the helper (R10), and keeps the one
// `ChooseScreen` takes, with its connector and mode in `choice`. The others go
// back to the helper. Gives the fatal message when there is none to keep.
std::expected<Candidate, std::string> TakeScreen(DeviceClient &client,
                                                 Choice &choice) {
  const auto listed = ListScreens();
  if (!listed) {
    return std::unexpected(FatalMessage("screens", listed.error()));
  }
  std::vector<ScreenInfo> infos;
  std::vector<Candidate> candidates = OpenCandidates(client, *listed, infos);
  // R16: the device helper's end before the core holds its screen is a stop,
  // whatever the opens found.
  client.OnReadable();
  if (const auto lost =
          ChangeMessage(HelperKind::kDevice, client.TakeChange())) {
    return std::unexpected(*lost);
  }
  const auto chosen = ChooseScreen(infos);
  const std::size_t wanted = chosen ? chosen->screen : candidates.size();
  std::optional<Candidate> kept;
  for (std::size_t i = 0; i < candidates.size(); ++i) {
    if (i == wanted) {
      kept.emplace(std::move(candidates[i]));
    } else {
      GiveBack(client, std::move(candidates[i]));
    }
  }
  if (!chosen || !kept) {
    return std::unexpected(NoScreenMessage());
  }
  choice = *chosen;
  return *std::move(kept);
}

// The screen device the core keeps, given back to the helper (with `Close`)
// when it goes out of scope, however the run ends.
class KeptScreen {
 public:
  KeptScreen(DeviceClient &client, Candidate candidate)
      : client_(client), candidate_(std::move(candidate)) {}
  ~KeptScreen() { GiveBack(client_, std::move(candidate_)); }
  KeptScreen(const KeptScreen &) = delete;
  KeptScreen &operator=(const KeptScreen &) = delete;
  KeptScreen(KeptScreen &&) = delete;
  KeptScreen &operator=(KeptScreen &&) = delete;

  Screen &Display() { return candidate_.screen; }
  [[nodiscard]] int Fd() const { return candidate_.device.fd.Get(); }

 private:
  DeviceClient &client_;
  Candidate candidate_;
};

// What runs: the loop's handlers and the frames they ask for.
class Core {
 public:
  Core(DeviceClient &devices, ProcessClient &processes, Screen &screen,
       int screen_fd, DisplayModel &model, FrameStats &stats,
       WorkerChannels &channels, StoredVariant &stored, int app_listener,
       Input &input, const SettleSignal &settle, kit::EventLoop &loop)
      : devices_(devices),
        processes_(processes),
        screen_(screen),
        screen_fd_(screen_fd),
        model_(model),
        channels_(channels),
        stored_(stored),
        app_listener_(app_listener),
        input_(input),
        settle_(settle),
        loop_(loop),
        stats_(stats),
        pump_(model, stats) {}

  /// Watches the descriptors, shows the first frame and starts the first test
  /// client (R20); the errno of a `Watch` that failed.
  std::expected<void, int> Start() {
    if (auto watching = Watch(screen_fd_, &Core::OnFlip); !watching) {
      return watching;
    }
    if (auto watching = Watch(input_.Fd(), &Core::OnInput); !watching) {
      return watching;
    }
    if (auto watching = Watch(settle_.Fd(), &Core::OnSettleRequest);
        !watching) {
      return watching;
    }
    if (auto watching = Watch(app_listener_, &Core::OnApps); !watching) {
      return watching;
    }
    // The config's descriptor, which has no value after a refused `Open`.
    if (stored_.EventFd() >= 0) {
      if (auto watching = Watch(stored_.EventFd(), &Core::OnStoredVariant);
          !watching) {
        return watching;
      }
    }
    if (auto watching = WatchHelpers(); !watching) {
      return watching;
    }
    loop_.OnTimer([this] { Apply(pump_.AfterTimer(Now())); });
    channels_.SetAfter([this] { Apply(pump_.AfterInput(Now())); });
    Apply(pump_.AfterInput(Now()));
    // The first test client is due now.
    Apply(pump_.AfterTimer(Now()));
    return {};
  }

  /// The fatal message the loop ended with, if it did.
  [[nodiscard]] const std::optional<std::string> &Failure() const {
    return failure_;
  }

 private:
  // Each helper's socket, and its timer, which times its undecided end and
  // its tries; the pidfd is watched while an end waits on it.
  std::expected<void, int> WatchHelpers() {
    if (auto watching = Watch(devices_.Fd(), &Core::OnDeviceSocket);
        !watching) {
      return watching;
    }
    if (auto watching = Watch(devices_.TimerFd(), &Core::OnDeviceTimer);
        !watching) {
      return watching;
    }
    if (auto watching = Watch(processes_.Fd(), &Core::OnProcessSocket);
        !watching) {
      return watching;
    }
    return Watch(processes_.TimerFd(), &Core::OnProcessTimer);
  }

  std::expected<void, int> Watch(int fd, void (Core::*handler)()) {
    return loop_.Watch(fd,
                       [this, handler](std::uint32_t) { (this->*handler)(); });
  }

  static FrameStats::Millis Now() {
    return static_cast<FrameStats::Millis>(kit::NowMs());
  }

  void Fail(std::string message) {
    failure_ = std::move(message);
    loop_.Stop(1);
  }

  // A helper may be gone behind another error: ask both first, so that the
  // message says so (R16).
  void FailOr(std::string message) {
    devices_.OnReadable();
    processes_.OnReadable();
    HandleChanges();
    if (!failure_) {
      Fail(std::move(message));
    }
  }

  // Gives the model what the process helper told: each answer with what it
  // was asked for, and each process that ended (R18, R20, R47).
  void TakeProcessEvents() {
    for (const ProcessEvent &event : processes_.TakeEvents()) {
      if (const auto *answer = std::get_if<ProcessAnswer>(&event)) {
        model_.OnProcessReply(answer->purpose, answer->reply, Now());
      } else {
        model_.OnEnded(std::get<protocol::processes::Ended>(event), Now());
      }
    }
  }

  // What a client found of its helper's connection (R16, R17): a stop or a
  // protocol error ends the core, and an end that may be a crash moves the
  // watch from the socket to the helper's process.
  template <typename Client>
  void HandleChange(HelperKind kind, Client &client, void (Core::*on_pidfd)()) {
    const HelperChange change = client.TakeChange();
    if (change.kind == HelperChange::Kind::kEnded) {
      loop_.Unwatch(client.Fd());
      client.SocketUnwatched();
      if (const auto watching = Watch(client.PidFd(), on_pidfd); !watching) {
        Fail(FatalMessage("event loop", Reason(watching.error())));
      }
    } else if (const auto message = ChangeMessage(kind, change)) {
      Fail(*message);
    }
  }

  void HandleChanges() {
    HandleChange(HelperKind::kDevice, devices_, &Core::OnDevicePidFd);
    if (!failure_) {
      HandleChange(HelperKind::kProcess, processes_, &Core::OnProcessPidFd);
    }
  }

  // What the judgement of an undecided end, or a try, came to (R15, R17).
  template <typename Client>
  void HandleReached(HelperKind kind, Client &client, const Reached &reached,
                     void (Core::*on_socket)()) {
    switch (reached.kind) {
      case Reached::Kind::kWaiting:
        return;
      case Reached::Kind::kCrashed:
        // The process ended: its pidfd is no longer watched, and the tries
        // are timed.
        loop_.Unwatch(client.PidFd());
        client.PidFdUnwatched();
        return;
      case Reached::Kind::kStopped:
        Fail(LostHelperMessage(NameOf(kind)));
        return;
      case Reached::Kind::kGaveUp:
        Fail(CannotReachHelperMessage(NameOf(kind), Reason(reached.error)));
        return;
      case Reached::Kind::kConnected:
        if (auto watching = Watch(client.Fd(), on_socket); !watching) {
          Fail(FatalMessage("event loop", Reason(watching.error())));
        }
        return;
    }
  }

  void OnDevicePidFd() {
    HandleReached(HelperKind::kDevice, devices_, devices_.OnPidFd(),
                  &Core::OnDeviceSocket);
  }

  void OnDeviceTimer() {
    const Reached reached = devices_.OnTimer();
    HandleReached(HelperKind::kDevice, devices_, reached,
                  &Core::OnDeviceSocket);
    if (!failure_ && reached.kind == Reached::Kind::kConnected) {
      // R18: every input device is opened again through the new helper. The
      // releases that follow for keys and buttons held are read as any are.
      if (const auto reopened = input_.Reopen(); !reopened) {
        FailOr(FatalMessage("input", reopened.error()));
        return;
      }
      OnInput();
    }
  }

  void OnProcessPidFd() {
    HandleReached(HelperKind::kProcess, processes_, processes_.OnPidFd(),
                  &Core::OnProcessSocket);
  }

  void OnProcessTimer() {
    const Reached reached = processes_.OnTimer();
    HandleReached(HelperKind::kProcess, processes_, reached,
                  &Core::OnProcessSocket);
    if (!failure_ && reached.kind == Reached::Kind::kConnected) {
      // R19: the first request on the new connection is the claim of what the
      // core holds.
      processes_.Claim(model_.HeldProcesses());
      HandleChanges();
    }
  }

  void OnDeviceSocket() {
    devices_.OnReadable();
    HandleChanges();
  }

  void OnProcessSocket() {
    processes_.OnReadable();
    HandleChanges();
    if (failure_) {
      return;
    }
    TakeProcessEvents();
    Apply(pump_.AfterInput(Now()));
  }

  // Takes a connection (R17); a worker is started for it (R18). One for each
  // readiness: the loop calls again while more wait.
  void OnApps() {
    auto accepted = AcceptApp(app_listener_, SOLIBRE_IDENTITY_APP_UID);
    if (!accepted) {
      FailOr(FatalMessage("app socket", Reason(accepted.error())));
      return;
    }
    std::optional<AppConnection> connection = *std::move(accepted);
    if (!connection) {
      return;
    }
    const auto app = model_.OnAppConnection(connection->pid);
    if (!app) {
      // Closed unread, as the connection goes out of scope.
      return;
    }
    channels_.Adopt(*app, std::move(connection->fd));
    model_.OnAppAdopted(*app, Now());
    HandleChanges();
    if (failure_) {
      return;
    }
    TakeProcessEvents();
    Apply(pump_.AfterInput(Now()));
  }

  // The config service's work: a change of the stored variant from elsewhere
  // switches the model to it (system-settings R6), and a write that was due
  // is sent (R5).
  void OnStoredVariant() {
    stored_.Dispatch(
        [this](Variant variant) { model_.OnStoredVariant(variant); });
    Apply(pump_.AfterInput(Now()));
  }

  void OnFlip() {
    for (int flips = screen_.ReadEvents(); flips > 0; --flips) {
      Apply(pump_.AfterFlip(Now()));
    }
  }

  void OnInput() {
    const auto events = input_.Read();
    if (!events) {
      FailOr(FatalMessage("input", Reason(events.error())));
      return;
    }
    for (const InputEvent &event : *events) {
      model_.OnInput(event, Now());
    }
    AfterInput();
  }

  // The settle request (steadier-speed-checks R19): takes it off the queue,
  // reads the input already waiting, and has the model handle that input and
  // then send each worker a `settle`.
  void OnSettleRequest() {
    settle_.Drain();
    const auto events = input_.Read();
    if (!events) {
      FailOr(FatalMessage("input", Reason(events.error())));
      return;
    }
    model_.OnSettleRequest(*events, Now());
    AfterInput();
  }

  // What follows input handled: its changes, the helpers' events, a frame.
  void AfterInput() {
    HandleChanges();
    if (failure_) {
      return;
    }
    TakeProcessEvents();
    Apply(pump_.AfterInput(Now()));
  }

  // Does what a step says: draws, writes, arms the timer.
  void Apply(PumpStep step) {
    if (step.draw && !Draw(*step.draw, step)) {
      return;
    }
    if (step.write_stats) {
      Write();
      step = pump_.AfterWrite(Now());
    }
    if (step.timer) {
      loop_.ArmTimer(static_cast<double>(*step.timer));
    }
  }

  // Draws a frame into `buffer` and presents it, timed from before the frame
  // is built to the return of `Present` (Q3). `step` becomes what the pump
  // says next. False when the core must stop.
  bool Draw(std::size_t buffer, PumpStep &step) {
    const double started = kit::NowMs();
    const Frame frame = model_.BuildFrame(buffer);
    PixelTarget target = screen_.Target(buffer);
    renderer_.Render(frame.list, frame.clip, target);
    const auto shown = screen_.Present(buffer, frame.kernel);
    const double elapsed = kit::NowMs() - started;
    if (!shown) {
      FailOr(FatalMessage("cannot show a frame", Reason(shown.error())));
      return false;
    }
    step = pump_.AfterPresent(buffer, frame.full, elapsed, Now());
    return true;
  }

  // Writes the frame times and tells the stats, which time the next try.
  void Write() {
    const FrameStats::Millis now = Now();
    bool written = false;
    const auto folder = OpenFolder(CoreFolder());
    if (folder) {
      written = ReplaceFile(folder->Get(), FrameTimesFile(), stats_.Text())
                    .has_value();
    }
    stats_.Attempted(now, written);
  }

  DeviceClient &devices_;
  ProcessClient &processes_;
  Screen &screen_;
  int screen_fd_;
  DisplayModel &model_;
  WorkerChannels &channels_;
  StoredVariant &stored_;
  int app_listener_;
  Input &input_;
  const SettleSignal &settle_;
  kit::EventLoop &loop_;
  CpuRenderer renderer_;
  FrameStats &stats_;
  FramePump pump_;
  std::optional<std::string> failure_;
};

// What the run needs of the theme file: its parsed theme and its text, which
// the workers are sent (R28).
struct ThemeFileText {
  Theme theme;
  std::string text;
};

// The theme file, loaded (R17). The fatal message when it cannot be.
std::expected<ThemeFileText, std::string> LoadThemeFile() {
  const std::string path = ThemeFile();
  const auto file = ReadSmallFile(path, kFileLimit);
  if (!file) {
    return std::unexpected(
        FileReadMessage(path, file.error(), Reason(file.error())));
  }
  const std::optional<std::string> &text = *file;
  if (!text) {
    return std::unexpected(FatalMessage(path, Reason(ENOENT)));
  }
  auto theme = LoadTheme(*text);
  if (!theme) {
    return std::unexpected(FileProblemMessage(path, theme.error().text));
  }
  return ThemeFileText{.theme = *std::move(theme), .text = *text};
}

// The text layer's view of the font files the core opened: the layer asks its
// source for the bytes of each file by its index in `FontFiles`.
class FontSetSource final : public FontSource {
 public:
  explicit FontSetSource(const FontFileSet &set) : set_(&set) {}

  [[nodiscard]] std::span<const std::uint8_t> Bytes(std::size_t file) override {
    return set_->Bytes(file);
  }
  [[nodiscard]] std::string Describe(std::size_t file) const override {
    return set_->Describe(file);
  }

 private:
  const FontFileSet *set_;
};

// The first font token of the theme that names the file, for the message.
std::string FirstTokenOf(const Theme &theme, const FontRef &ref) {
  for (const std::string &name : theme.font_order) {
    const FontRef &named = theme.fonts.at(name).ref;
    if (named.bundle == ref.bundle && named.file == ref.file) {
      return name;
    }
  }
  return {};
}

// The font files of the theme, opened (R28): the core maps them for its own
// text, and the workers are sent the same descriptors.
std::expected<std::unique_ptr<FontFileSet>, std::string> OpenFontFiles(
    const Theme &theme) {
  const std::vector<FontRef> files = FontFiles(theme);
  auto set = FontFileSet::Open(
      files, [](const FontRef &ref) { return FontFile(ref.bundle, ref.file); });
  if (!set) {
    const FontFileError &failed = set.error();
    // FreeType's words for a font file that can't be opened (R17).
    return std::unexpected(
        FontMessage(FirstTokenOf(theme, files.at(failed.index)), failed.path,
                    kCannotOpenResource));
  }
  return *std::move(set);
}

// The keymap of the settings, or of the defaults with a message when the
// settings' own cannot be compiled (R14).
std::expected<std::unique_ptr<Keymap>, std::string> OpenKeymap(
    const KeyboardSettings &settings) {
  auto keymap = Keymap::Compile(settings);
  if (!keymap) {
    PrintError(KeymapFallbackMessage());
    keymap = Keymap::Compile(KeyboardSettings{});
  }
  if (!keymap) {
    return std::unexpected(FatalMessage("keymap", keymap.error()));
  }
  return *std::move(keymap);
}

// The apps the startup file names (R20): none for a file that is missing, and,
// with its message printed, for one that is invalid.
std::vector<StartupEntry> ReadStartup() {
  const std::string path = StartupFile();
  const auto text = ReadSmallFile(path, kFileLimit);
  if (!text) {
    PrintError(FileProblemMessage(path, "invalid startup file"));
    return {};
  }
  auto entries = ReadStartupFile(View(*text));
  if (!entries) {
    PrintError(FileProblemMessage(path, entries.error()));
    return {};
  }
  return *std::move(entries);
}

// The apps in the two applications folders (R6): the lines it prints are the
// problems of the bundles it skips.
FoundApps FindInstalledApps() {
  const RootPaths roots{.edition = SOLIBRE_PATH_SYSTEM_CURRENT_APPLICATIONS,
                        .machine = SOLIBRE_PATH_APPLICATIONS};
  std::vector<BundleEntry> entries =
      ListBundles(roots.edition, BundleRoot::kEdition);
  std::vector<BundleEntry> machine =
      ListBundles(roots.machine, BundleRoot::kMachine);
  entries.insert(entries.end(), std::make_move_iterator(machine.begin()),
                 std::make_move_iterator(machine.end()));
  Found found = FindApps(std::move(entries), roots);
  for (const std::string &line : found.lines) {
    PrintError(line);
  }
  return std::move(found.apps);
}

// What the process helper's first claim lets the core do (R21): empty
// `workers/`, whose workers the helper has ended, and bind the app socket. The
// fatal message, or the socket.
std::expected<kit::UniqueFd, std::string> OpenAppSocket() {
  const auto workers = OpenFolder(WorkersFolder());
  if (!workers) {
    return std::unexpected(
        FatalMessage(WorkersFolder(), Reason(workers.error())));
  }
  if (const auto emptied = EmptyFolder(workers->Get()); !emptied) {
    return std::unexpected(
        FatalMessage(WorkersFolder(), Reason(emptied.error())));
  }
  auto listener = BindAppSocket(AppSocketPath());
  if (!listener) {
    return std::unexpected(
        FatalMessage(AppSocketPath(), Reason(listener.error())));
  }
  return *std::move(listener);
}

// What the run needs besides the helper and the screen it was given.
struct RunInputs {
  Choice choice;
  double scale = 1;
  KeyboardSettings keyboard;
  ThemeParcel parcel;
  std::vector<StartupEntry> startup;
  /// The apps found at the start (R6), before the startup file is read.
  FoundApps found;
};

// Sets the screen's mode, opens the keyboards and the loop, and runs the
// model until the loop ends. The fatal message, or nothing for a SIGTERM.
std::optional<std::string> RunOn(
    DeviceClient &devices, ProcessClient &processes, KeptScreen &kept,
    RunInputs &inputs, int app_listener, Theme theme, Fonts &fonts,
    StoredVariant &stored,
    std::chrono::steady_clock::time_point first_variant_deadline) {
  Screen &screen = kept.Display();
  if (const auto started =
          screen.Start(inputs.choice.connector, inputs.choice.mode);
      !started) {
    return CannotSetModeMessage(Reason(started.error()));
  }
  auto keymap = OpenKeymap(inputs.keyboard);
  if (!keymap) {
    return keymap.error();
  }
  auto input = Input::Open(devices, **keymap);
  if (!input) {
    return FatalMessage("input", input.error());
  }
  auto loop = kit::EventLoop::Create();
  if (!loop) {
    return FatalMessage("event loop", Reason(loop.error()));
  }
  const auto settle = SettleSignal::Open();
  if (!settle) {
    return FatalMessage("event loop", Reason(settle.error()));
  }
  const PixelTarget first = screen.Target(0);
  const ScreenGeometry geometry{
      .width = first.width, .height = first.height, .scale = inputs.scale};
  WorkerChannels channels(processes, **loop, std::move(inputs.parcel),
                          RuntimePlaces{.workers_folder = WorkersFolder(),
                                        .record_folder = CoreFolder(),
                                        .record_file = WindowsFile(),
                                        .apps_file = AppsRecordFile()});
  FrameStats stats;
  // Just before the model is made, so that its first frame and each `theme`
  // are in the stored variant (system-settings R3).
  stored.AwaitFirst(first_variant_deadline);
  DisplayModel model(geometry, std::move(theme), fonts, channels, channels,
                     stats, stored.Current(), stored);
  channels.SetEvents(model);
  model.SetApps(std::move(inputs.found));
  model.SetDesktopBundle(DesktopBundleFolder());
  model.SetStartup(std::move(inputs.startup), StartupFile());
  Core core(devices, processes, screen, kept.Fd(), model, stats, channels,
            stored, app_listener, **input, *settle, **loop);
  if (const auto started = core.Start(); !started) {
    return FatalMessage("event loop", Reason(started.error()));
  }
  (*loop)->Run();
  return core.Failure();
}

// R15 and R21: both helpers, tried for 10 seconds from `started_at`; the
// message of the one that cannot be reached.
std::optional<std::string> ConnectHelpers(DeviceClient &devices,
                                          ProcessClient &processes,
                                          double started_at) {
  if (const auto reached = devices.ConnectAtStart(started_at); !reached) {
    return UnreachedMessage(HelperKind::kDevice, devices, reached.error());
  }
  if (const auto reached = processes.StartAtStart(started_at); !reached) {
    return UnreachedMessage(HelperKind::kProcess, processes, reached.error());
  }
  // A process helper that ends is survived from its first claim's reply on.
  processes.Survive();
  return std::nullopt;
}

}  // namespace

std::optional<std::string> RunDisplay() {
  // R15: both helpers are tried for 10 seconds from here.
  const double started_at = kit::NowMs();
  // The config is opened first, so that the library's reconnects overlap the
  // start of the helpers; its values are awaited for 1 second from here, the
  // open included (R3).
  const auto first_variant_deadline =
      std::chrono::steady_clock::now() + kFirstVariantWait;
  StoredVariant stored = StoredVariant::Open();
  RunInputs inputs;
  inputs.scale = RoundedScale(LoadScale());
  inputs.keyboard = LoadKeyboardSettings();
  auto theme = LoadThemeFile();
  if (!theme) {
    return theme.error();
  }
  auto font_files = OpenFontFiles(theme->theme);
  if (!font_files) {
    return font_files.error();
  }
  FontSetSource font_source(**font_files);
  auto fonts = Fonts::Load(theme->theme, inputs.scale, font_source);
  if (!fonts) {
    return FontMessage(fonts.error().token, fonts.error().path,
                       fonts.error().reason);
  }
  auto parcel = MakeThemeParcel(theme->text, ScaleUnits(inputs.scale),
                                (*font_files)->TakeDescriptors());
  if (!parcel) {
    return FatalMessage("theme", Reason(parcel.error()));
  }
  inputs.parcel = *std::move(parcel);
  auto devices = DeviceClient::Create(DeviceSocket());
  if (!devices) {
    return FatalMessage("timer", Reason(devices.error()));
  }
  auto processes = ProcessClient::Create(ProcessSocket());
  if (!processes) {
    return FatalMessage("timer", Reason(processes.error()));
  }
  if (auto unreached = ConnectHelpers(**devices, **processes, started_at)) {
    return unreached;
  }
  // The first claim's reply has arrived (R21).
  const auto listener = OpenAppSocket();
  if (!listener) {
    return listener.error();
  }
  inputs.found = FindInstalledApps();
  inputs.startup = ReadStartup();
  auto taken = TakeScreen(**devices, inputs.choice);
  if (!taken) {
    return taken.error();
  }
  KeptScreen kept(**devices, *std::move(taken));
  // R16: from now a crash of the device helper is survived.
  (*devices)->Survive();
  return RunOn(**devices, **processes, kept, inputs, listener->Get(),
               std::move(theme->theme), *fonts, stored, first_variant_deadline);
}

}  // namespace solibre::display
