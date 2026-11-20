// The display core's composition.
#include "display.h"

#include <solibre/identities.h>

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/display_model.h"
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
#include "protocol/processes.h"
#include "protocol/seat.h"
#include "render/cpu_renderer.h"
#include "shared/devices.h"
#include "sys/app_socket.h"
#include "sys/clock.h"
#include "sys/drm.h"
#include "sys/files.h"
#include "sys/font_files.h"
#include "sys/locations.h"
#include "sys/loop.h"
#include "sys/output.h"
#include "sys/seat_client.h"
#include "sys/worker_channels.h"
#include "text/fonts.h"

namespace solibre::display {

namespace {

constexpr RetryPolicy kRetry{100, 5000};  // R9
constexpr std::size_t kFileLimit = 65536;
constexpr std::string_view kCannotOpenResource = "cannot open resource";

// The seat helper's name in the core's messages, until the two helpers
// replace it (seat-helper-split).
constexpr std::string_view kSeat = "seat";

std::string Reason(int error) { return std::strerror(error); }

// What the seat helper said, as the process helper's interface says it.
protocol::processes::Reply AsProcesses(const protocol::seat::Reply &reply) {
  return {static_cast<protocol::processes::ReplyStatus>(reply.status),
          reply.value};
}

protocol::processes::Ended AsProcesses(const protocol::seat::Ended &ended) {
  return {ended.pid, static_cast<protocol::processes::EndedHow>(ended.how),
          ended.value};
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
  SeatDevice device;
  Screen screen;
};

// Ends a candidate's use of its descriptor, and gives it back to the helper.
void GiveBack(SeatClient &client, Candidate candidate) {
  { const Screen done = std::move(candidate.screen); }
  client.Close(std::move(candidate.device));
}

// Opens each listed screen device through the helper and reads it. The ones
// that fail to open or to read are left out; the rest are given, with what the
// kernel says of each in `infos`, in the same order.
std::vector<Candidate> OpenCandidates(SeatClient &client,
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
    candidates.push_back({std::move(*device), std::move(*screen)});
  }
  return candidates;
}

// Opens every screen device through the helper (R10), and keeps the one
// `ChooseScreen` takes, with its connector and mode in `choice`. The others go
// back to the helper. Gives the fatal message when there is none to keep.
std::expected<Candidate, std::string> TakeScreen(SeatClient &client,
                                                 Choice &choice) {
  const auto listed = ListScreens();
  if (!listed) {
    return std::unexpected(FatalMessage("screens", listed.error()));
  }
  std::vector<ScreenInfo> infos;
  std::vector<Candidate> candidates = OpenCandidates(client, *listed, infos);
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
    return std::unexpected(client.Lost() ? LostHelperMessage(kSeat)
                                         : NoScreenMessage());
  }
  choice = *chosen;
  return *std::move(kept);
}

// The screen device the core keeps, given back to the helper (with `Close`)
// when it goes out of scope, however the run ends.
class KeptScreen {
 public:
  KeptScreen(SeatClient &client, Candidate candidate)
      : client_(client), candidate_(std::move(candidate)) {}
  ~KeptScreen() { GiveBack(client_, std::move(candidate_)); }
  KeptScreen(const KeptScreen &) = delete;
  KeptScreen &operator=(const KeptScreen &) = delete;
  KeptScreen(KeptScreen &&) = delete;
  KeptScreen &operator=(KeptScreen &&) = delete;

  Screen &Display() { return candidate_.screen; }
  [[nodiscard]] int Fd() const { return candidate_.device.fd.Get(); }

 private:
  SeatClient &client_;
  Candidate candidate_;
};

// What runs: the loop's handlers and the frames they ask for.
class Core {
 public:
  Core(SeatClient &client, Screen &screen, int screen_fd, DisplayModel &model,
       WorkerChannels &channels, int app_listener, Input &input,
       EventLoop &loop)
      : client_(client),
        screen_(screen),
        screen_fd_(screen_fd),
        model_(model),
        channels_(channels),
        app_listener_(app_listener),
        input_(input),
        loop_(loop),
        pump_(model, stats_) {}

  /// Watches the descriptors, shows the first frame and starts the first test
  /// client (R20); the errno of a `Watch` that failed.
  std::expected<void, int> Start() {
    if (auto watching = Watch(screen_fd_, &Core::OnFlip); !watching) {
      return watching;
    }
    if (auto watching = Watch(input_.Fd(), &Core::OnInput); !watching) {
      return watching;
    }
    if (auto watching = Watch(client_.Fd(), &Core::OnHelper); !watching) {
      return watching;
    }
    if (auto watching = Watch(app_listener_, &Core::OnApps); !watching) {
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
  std::expected<void, int> Watch(int fd, void (Core::*handler)()) {
    return loop_.Watch(fd,
                       [this, handler](std::uint32_t) { (this->*handler)(); });
  }

  static FrameStats::Millis Now() {
    return static_cast<FrameStats::Millis>(NowMs());
  }

  void Fail(std::string message) {
    failure_ = std::move(message);
    loop_.Stop(1);
  }

  // The helper may be gone behind another error: ask it first, so that the
  // message says so (R9).
  void FailOr(std::string message) {
    Fail(client_.OnReadable() ? LostHelperMessage(kSeat) : std::move(message));
  }

  // Gives the model what the helper told: each answer with what it was asked
  // for, and each process that ended (R18, R20, R47).
  void TakeSeatEvents() {
    for (const SeatEvent &event : client_.TakeEvents()) {
      if (const auto *answer = std::get_if<SeatAnswer>(&event)) {
        model_.OnProcessReply(answer->purpose, AsProcesses(answer->reply),
                              Now());
      } else {
        model_.OnEnded(AsProcesses(std::get<protocol::seat::Ended>(event)),
                       Now());
      }
    }
  }

  void OnHelper() {
    if (client_.OnReadable()) {
      Fail(LostHelperMessage(kSeat));
      return;
    }
    TakeSeatEvents();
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
    const auto app =
        model_.OnAppConnection(static_cast<std::int32_t>(connection->pid));
    if (!app) {
      // Closed unread, as the connection goes out of scope.
      return;
    }
    channels_.Adopt(*app, std::move(connection->fd));
    model_.OnAppAdopted(*app, Now());
    TakeSeatEvents();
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
    if (client_.Lost()) {
      Fail(LostHelperMessage(kSeat));
      return;
    }
    TakeSeatEvents();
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
    const double started = NowMs();
    const Frame frame = model_.BuildFrame(buffer);
    PixelTarget target = screen_.Target(buffer);
    renderer_.Render(frame.list, frame.clip, target);
    const auto shown = screen_.Present(buffer, frame.kernel);
    const double elapsed = NowMs() - started;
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

  SeatClient &client_;
  Screen &screen_;
  int screen_fd_;
  DisplayModel &model_;
  WorkerChannels &channels_;
  int app_listener_;
  Input &input_;
  EventLoop &loop_;
  CpuRenderer renderer_;
  FrameStats stats_;
  FramePump pump_;
  std::optional<std::string> failure_;
};

}  // namespace

namespace {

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
  return ThemeFileText{*std::move(theme), *text};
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

// The test clients the startup file names (R20): none for a file that is
// missing, and, with its message printed, for one that is invalid.
std::vector<std::string> ReadStartup() {
  const std::string path = StartupFile();
  const auto text = ReadSmallFile(path, kFileLimit);
  if (!text) {
    PrintError(FileProblemMessage(path, "invalid startup file"));
    return {};
  }
  auto titles = ReadStartupFile(View(*text));
  if (!titles) {
    PrintError(FileProblemMessage(path, titles.error()));
    return {};
  }
  return *std::move(titles);
}

// What the helper's `hello` lets the core do (R16): empty `workers/`, whose
// workers the helper has ended, and bind the app socket. The fatal message, or
// the socket.
std::expected<UniqueFd, std::string> OpenAppSocket() {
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
  std::vector<std::string> startup;
};

// Sets the screen's mode, opens the keyboards and the loop, and runs the
// model until the loop ends. The fatal message, or nothing for a SIGTERM.
std::optional<std::string> RunOn(SeatClient &client, KeptScreen &kept,
                                 RunInputs &inputs, int app_listener,
                                 Theme theme, Fonts &fonts) {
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
  auto input = Input::Open(client, **keymap);
  if (!input) {
    return FatalMessage("input", input.error());
  }
  auto loop = EventLoop::Create();
  if (!loop) {
    return FatalMessage("event loop", Reason(loop.error()));
  }
  const PixelTarget first = screen.Target(0);
  const ScreenGeometry geometry{first.width, first.height, inputs.scale};
  WorkerChannels channels(
      client, **loop, std::move(inputs.parcel),
      RuntimePlaces{WorkersFolder(), CoreFolder(), WindowsFile()});
  DisplayModel model(geometry, std::move(theme), fonts, channels, channels);
  channels.SetEvents(model);
  model.SetStartup(std::move(inputs.startup));
  Core core(client, screen, kept.Fd(), model, channels, app_listener, **input,
            **loop);
  if (const auto started = core.Start(); !started) {
    return FatalMessage("event loop", Reason(started.error()));
  }
  (*loop)->Run();
  return core.Failure();
}

}  // namespace

std::optional<std::string> RunDisplay() {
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
  auto client = SeatClient::Connect(HelperSocket(), kRetry);
  if (!client) {
    return CannotReachHelperMessage(kSeat, Reason(client.error()));
  }
  // The helper's `hello` has arrived (R16).
  const auto listener = OpenAppSocket();
  if (!listener) {
    return listener.error();
  }
  inputs.startup = ReadStartup();
  auto taken = TakeScreen(**client, inputs.choice);
  if (!taken) {
    return taken.error();
  }
  KeptScreen kept(**client, *std::move(taken));
  return RunOn(**client, kept, inputs, listener->Get(), std::move(theme->theme),
               *fonts);
}

}  // namespace solibre::display
