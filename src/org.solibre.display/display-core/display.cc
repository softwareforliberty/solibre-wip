// The display core's composition.
#include "display.h"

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
#include <vector>

#include "core/frame_pump.h"
#include "core/frame_stats.h"
#include "core/input_events.h"
#include "core/messages.h"
#include "core/output.h"
#include "core/session.h"
#include "core/settings.h"
#include "core/windows.h"
#include "devices/input.h"
#include "devices/keymap.h"
#include "devices/screens.h"
#include "drawing/draw_list.h"
#include "drawing/theme.h"
#include "render/cpu_renderer.h"
#include "shared/devices.h"
#include "sys/clock.h"
#include "sys/drm.h"
#include "sys/files.h"
#include "sys/locations.h"
#include "sys/loop.h"
#include "sys/output.h"
#include "sys/seat_client.h"
#include "text/fonts.h"

namespace solibre::display {

namespace {

constexpr RetryPolicy kRetry{100, 5000};  // R9
constexpr std::size_t kFileLimit = 65536;

std::string Reason(int error) { return std::strerror(error); }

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
    return std::unexpected(client.Lost() ? LostHelperMessage()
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

// What the pump pumps until the display model takes the session over: the
// session alone, with no windows and nothing to wait for.
class SessionSource final : public FrameSource {
 public:
  SessionSource(Session &session, int width, int height)
      : session_(&session), stack_(width, height) {}

  [[nodiscard]] bool WantsFrame() const override {
    return session_->WantsFrame();
  }
  [[nodiscard]] Frame BuildFrame(std::size_t buffer) override {
    return session_->BuildFrame(buffer, stack_);
  }
  void FrameShown(std::size_t buffer) override { session_->FrameShown(buffer); }
  void OnTime(FrameStats::Millis /*now*/) override {}
  [[nodiscard]] std::optional<FrameStats::Millis> NextDeadline()
      const override {
    return std::nullopt;
  }

 private:
  Session *session_;
  WindowStack stack_;
};

// What runs: the loop's handlers and the frames they ask for.
class Core {
 public:
  Core(SeatClient &client, Screen &screen, int screen_fd, Session &session,
       const ScreenGeometry &geometry, Input &input, EventLoop &loop)
      : client_(client),
        screen_(screen),
        screen_fd_(screen_fd),
        session_(session),
        input_(input),
        loop_(loop),
        source_(session, geometry.LogicalWidth(), geometry.LogicalHeight()),
        pump_(source_, stats_) {}

  /// Watches the descriptors and shows the first frame; the errno of a
  /// `Watch` that failed.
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
    loop_.OnTimer([this] { Apply(pump_.AfterTimer(Now())); });
    Apply(pump_.AfterInput(Now()));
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
    Fail(client_.OnReadable() ? LostHelperMessage() : std::move(message));
  }

  void OnHelper() {
    if (client_.OnReadable()) {
      Fail(LostHelperMessage());
    }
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
      session_.Handle(event);
    }
    if (client_.Lost()) {
      Fail(LostHelperMessage());
      return;
    }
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
    const Frame frame = source_.BuildFrame(buffer);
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
  Session &session_;
  Input &input_;
  EventLoop &loop_;
  CpuRenderer renderer_;
  FrameStats stats_;
  SessionSource source_;
  FramePump pump_;
  std::optional<std::string> failure_;
};

}  // namespace

namespace {

// The theme file, loaded (R17). The fatal message when it cannot be.
std::expected<Theme, std::string> LoadThemeFile() {
  const std::string path = ThemeFile();
  const auto file = ReadSmallFile(path, kFileLimit);
  if (!file) {
    return std::unexpected(FatalMessage(path, Reason(file.error())));
  }
  const std::optional<std::string> &text = *file;
  if (!text) {
    return std::unexpected(FatalMessage(path, Reason(ENOENT)));
  }
  auto theme = LoadTheme(*text);
  if (!theme) {
    return std::unexpected(FileProblemMessage(path, theme.error().text));
  }
  return *std::move(theme);
}

// The font files of a theme, read whole from their bundles' folders: what the
// text layer needs of them, until the core is given them by descriptor.
class FileFonts final : public FontSource {
 public:
  /// Reads each file of `FontFiles(theme)`; the message of the first that
  /// can't be read, with the reason FreeType gives a file that isn't there.
  static std::expected<std::unique_ptr<FileFonts>, std::string> Read(
      const Theme &theme) {
    auto fonts = std::make_unique<FileFonts>();
    for (const FontRef &ref : FontFiles(theme)) {
      std::string path = FontFile(ref.bundle, ref.file);
      auto text = ReadSmallFile(path, kFontLimit);
      if (!text || !*text) {
        return std::unexpected(
            FontMessage(FirstTokenOf(theme, ref), path, kCannotOpen));
      }
      fonts->paths_.push_back(std::move(path));
      fonts->files_.push_back(*std::move(*text));
    }
    return fonts;
  }

  std::span<const std::uint8_t> Bytes(std::size_t file) override {
    const std::string &text = files_.at(file);
    return {reinterpret_cast<const std::uint8_t *>(text.data()), text.size()};
  }

  [[nodiscard]] std::string Describe(std::size_t file) const override {
    return paths_.at(file);
  }

 private:
  static constexpr std::size_t kFontLimit = std::size_t{64} << 20;
  static constexpr std::string_view kCannotOpen = "cannot open resource";

  static std::string FirstTokenOf(const Theme &theme, const FontRef &ref) {
    for (const std::string &name : theme.font_order) {
      const FontRef &named = theme.fonts.at(name).ref;
      if (named.bundle == ref.bundle && named.file == ref.file) {
        return name;
      }
    }
    return {};
  }

  std::vector<std::string> paths_;
  std::vector<std::string> files_;
};

// The fonts of the theme, which every variant shares (R17), with the files
// they read, which they need as long as they live.
struct LoadedFonts {
  std::unique_ptr<FileFonts> files;
  Fonts fonts;
};

std::expected<LoadedFonts, std::string> LoadFonts(const Theme &theme,
                                                  double scale) {
  auto files = FileFonts::Read(theme);
  if (!files) {
    return std::unexpected(files.error());
  }
  auto fonts = Fonts::Load(theme, scale, **files);
  if (!fonts) {
    return std::unexpected(FontMessage(fonts.error().token, fonts.error().path,
                                       fonts.error().reason));
  }
  return LoadedFonts{*std::move(files), *std::move(fonts)};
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

// What the run needs besides the helper and the screen it was given.
struct RunInputs {
  Choice choice;
  double scale = 1;
  KeyboardSettings keyboard;
};

// Sets the screen's mode, opens the keyboards and the loop, and runs the
// session until the loop ends. The fatal message, or nothing for a SIGTERM.
std::optional<std::string> RunOn(SeatClient &client, KeptScreen &kept,
                                 const RunInputs &inputs, Theme theme,
                                 Fonts &fonts) {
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
  Session session(geometry, std::move(theme), fonts);
  Core core(client, screen, kept.Fd(), session, geometry, **input, **loop);
  if (const auto started = core.Start(); !started) {
    return FatalMessage("event loop", Reason(started.error()));
  }
  (*loop)->Run();
  return core.Failure();
}

}  // namespace

std::optional<std::string> RunDisplay() {
  RunInputs inputs;
  inputs.scale = LoadScale();
  inputs.keyboard = LoadKeyboardSettings();
  auto theme = LoadThemeFile();
  if (!theme) {
    return theme.error();
  }
  auto fonts = LoadFonts(*theme, inputs.scale);
  if (!fonts) {
    return fonts.error();
  }
  auto client = SeatClient::Connect(HelperSocket(), kRetry);
  if (!client) {
    return CannotReachHelperMessage(Reason(client.error()));
  }
  auto taken = TakeScreen(**client, inputs.choice);
  if (!taken) {
    return taken.error();
  }
  KeptScreen kept(**client, *std::move(taken));
  return RunOn(**client, kept, inputs, *std::move(theme), fonts->fonts);
}

}  // namespace solibre::display
