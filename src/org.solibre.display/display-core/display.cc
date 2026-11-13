// The display core's composition.
#include "display.h"

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/draw_list.h"
#include "core/frame_pump.h"
#include "core/frame_stats.h"
#include "core/input_events.h"
#include "core/messages.h"
#include "core/output.h"
#include "core/session.h"
#include "core/settings.h"
#include "core/theme.h"
#include "devices/input.h"
#include "devices/keymap.h"
#include "devices/screens.h"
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
constexpr const char *kFrameTimes = "frame-times";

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

// Opens every screen device through the helper (R10), and keeps the one
// `ChooseScreen` takes, with its connector and mode in `choice`. The others
// go back to the helper.
std::optional<Candidate> TakeScreen(SeatClient &client, Choice &choice) {
  const auto listed = ListScreens();
  std::vector<Candidate> candidates;
  std::vector<ScreenInfo> infos;
  if (listed) {
    for (const ScreenDevice &listing : *listed) {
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
  }
  const auto chosen = ChooseScreen(infos);
  std::optional<Candidate> kept;
  for (std::size_t i = 0; i < candidates.size(); ++i) {
    if (chosen && i == chosen->screen) {
      kept.emplace(std::move(candidates[i]));
    } else {
      GiveBack(client, std::move(candidates[i]));
    }
  }
  if (chosen) {
    choice = *chosen;
  }
  return kept;
}

// What runs: the loop's handlers and the frames they ask for.
class Core {
 public:
  Core(SeatClient &client, Screen &screen, int screen_fd, Session &session,
       Input &input, EventLoop &loop)
      : client_(client),
        screen_(screen),
        screen_fd_(screen_fd),
        session_(session),
        input_(input),
        loop_(loop),
        pump_(session, stats_) {}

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
    Apply(pump_.AfterInput());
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
    Apply(pump_.AfterInput());
  }

  // Does what a step says: draws, writes, arms the timer.
  void Apply(PumpStep step) {
    if (step.draw && !Draw(*step.draw, step)) {
      return;
    }
    if (step.write_stats) {
      step.timer = Write();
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
    const Frame frame = session_.BuildFrame(buffer);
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
  std::optional<FrameStats::Millis> Write() {
    const FrameStats::Millis now = Now();
    bool written = false;
    const auto folder = OpenFolder(CoreFolder());
    if (folder) {
      written =
          ReplaceFile(folder->Get(), kFrameTimes, stats_.Text()).has_value();
    }
    stats_.Attempted(now, written);
    return stats_.NextWrite(now);
  }

  SeatClient &client_;
  Screen &screen_;
  int screen_fd_;
  Session &session_;
  Input &input_;
  EventLoop &loop_;
  CpuRenderer renderer_;
  FrameStats stats_;
  FramePump pump_;
  std::optional<std::string> failure_;
};

}  // namespace

std::optional<std::string> RunDisplay() {
  const double scale = LoadScale();
  const KeyboardSettings keyboard_settings = LoadKeyboardSettings();

  const std::string theme_path = ThemeFile();
  const auto theme_file = ReadSmallFile(theme_path, kFileLimit);
  if (!theme_file) {
    return FatalMessage(theme_path, Reason(theme_file.error()));
  }
  const std::optional<std::string> &theme_text = *theme_file;
  if (!theme_text) {
    return FatalMessage(theme_path, Reason(ENOENT));
  }
  auto theme = LoadTheme(*theme_text);
  if (!theme) {
    return FileProblemMessage(theme_path, theme.error().text);
  }

  auto client = SeatClient::Connect(HelperSocket(), kRetry);
  if (!client) {
    return CannotReachHelperMessage(Reason(client.error()));
  }
  Choice choice;
  auto taken = TakeScreen(**client, choice);
  if (!taken) {
    return (*client)->Lost() ? LostHelperMessage() : NoScreenMessage();
  }
  Screen &screen = taken->screen;
  if (const auto started = screen.Start(choice.connector, choice.mode);
      !started) {
    return CannotSetModeMessage(Reason(started.error()));
  }

  auto fonts = Fonts::Load(
      Resolve(*theme, Variant::kLight).fonts, scale,
      [](const FontRef &ref) { return FontFile(ref.bundle, ref.file); });
  if (!fonts) {
    return FontMessage(fonts.error().token, fonts.error().path,
                       fonts.error().reason);
  }

  auto keymap = Keymap::Compile(keyboard_settings);
  if (!keymap) {
    PrintError(KeymapFallbackMessage());
    keymap = Keymap::Compile(KeyboardSettings{});
  }
  if (!keymap) {
    return FatalMessage("keymap", keymap.error());
  }
  auto input = Input::Open(**client, **keymap);
  if (!input) {
    return FatalMessage("input", input.error());
  }
  auto loop = EventLoop::Create();
  if (!loop) {
    return FatalMessage("event loop", Reason(loop.error()));
  }

  std::optional<std::string> failure;
  {
    const PixelTarget first = screen.Target(0);
    Session session({first.width, first.height, scale}, *std::move(theme),
                    *fonts);
    Core core(**client, screen, taken->device.fd.Get(), session, **input,
              **loop);
    if (const auto started = core.Start(); !started) {
      return FatalMessage("event loop", Reason(started.error()));
    }
    (*loop)->Run();
    failure = core.Failure();
  }
  GiveBack(**client, *std::move(taken));
  return failure;
}

}  // namespace solibre::display
