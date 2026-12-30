// Covers: config-service R4 to R48, R50, R52, R60, R74 to R76
//
// The service and the library together: a forked service that runs `Service`
// without the sandbox as an unused uid, against a temporary scope root and
// socket, with library clients in this process and in children set to other
// uids.
#include <fcntl.h>
#include <poll.h>  // NOLINT(misc-include-cleaner)
// kill, setgid and setuid are POSIX.
#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../service/core/fakes.h"
#include "../service/sys/files.h"
#include "config.h"
#include "core/protocol.h"
#include "core/schema.h"
#include "core/types.h"
#include "kit/clock.h"
#include "kit/event_loop.h"
#include "kit/seqpacket.h"
#include "kit/unique_fd.h"
#include "probe/core/commands.h"
#include "probe/sys/opener.h"
#include "service/core/access.h"
#include "service/core/configs.h"
#include "service/core/hub.h"
#include "service/core/layout.h"
#include "service/core/ports.h"
#include "service/core/repair.h"
#include "service/sys/config_files.h"
#include "service/sys/log.h"
#include "service/sys/service.h"
#include "service/sys/socket.h"
#include "service/sys/tree.h"
#include "service/sys/watcher.h"

// The ids, times and counts below are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// A scenario is a run of checks, each a branch to the linter.
// NOLINTBEGIN(readability-function-cognitive-complexity)
namespace {

namespace fs = std::filesystem;

using namespace solibre::config;  // NOLINT(google-build-using-namespace)

using solibre::config::testing::Chmod;
using solibre::config::testing::Chown;
using solibre::config::testing::Exists;
using solibre::config::testing::Slurp;
using solibre::kit::NowMs;

// The uid the service runs as in these tests: no test file is its own but those
// it makes, and it holds no capability.
constexpr uid_t kServiceUid = 4242;
constexpr uid_t kDisplayUid = 100;
constexpr uid_t kAppUid = 102;
constexpr uid_t kPinnedUid = 106;
constexpr uid_t kOtherUid = 4999;
constexpr const char *kApp = "org.solibre.config-test";
// R21's debounce, and how far under it a check still counts as early.
constexpr double kDebounceMs = 1000;
constexpr double kDebounceLeewayMs = 100;
// Long enough to be past the debounce, for a held service.
constexpr useconds_t kPastDebounceUs = 1300000;
// More than R6's 50 ms spacing of a Config's sends.
constexpr double kPastMergeSpacingMs = 70;
constexpr int kMostUnsentRounds = 200;
constexpr const char *kDisplay = "org.solibre.display";
constexpr const char *kAccounts = "org.solibre.accounts";
constexpr const char *kPinned = "org.solibre.pinned-places";

enum class Tool { kBrush, kPen };

// The service's files, but for a read that fails with an I/O error while
// `marker` exists: no test can make a real file fail one (R41).
class FaultyReads final : public Files {
 public:
  FaultyReads(Files &real, fs::path marker)
      : real_(real), marker_(std::move(marker)) {}

  std::expected<Prepared, FileFailure> Prepare(
      const Address &address) override {
    return real_.Prepare(address);
  }
  std::expected<FileText, FileFailure> Read(const Address &address) override {
    if (Exists(marker_)) {
      return std::unexpected(FileFailure{EIO});
    }
    return real_.Read(address);
  }
  std::expected<std::string, FileFailure> MoveAside(
      const Address &address) override {
    return real_.MoveAside(address);
  }
  std::optional<Source> FindSource(const Address &address) override {
    return real_.FindSource(address);
  }
  std::expected<Stamp, FileFailure> Write(const Address &address,
                                          std::string_view text) override {
    return real_.Write(address, text);
  }
  std::vector<std::expected<Stamp, FileFailure>> Flush(
      std::span<const PendingWrite> batch) override {
    return real_.Flush(batch);
  }
  std::optional<Stamp> StampOf(const Address &address) override {
    return real_.StampOf(address);
  }
  std::vector<std::string> StoredNames(const Address &address) override {
    return real_.StoredNames(address);
  }

 private:
  Files &real_;
  fs::path marker_;
};

struct SettingsV1 {
  struct Group {
    double zoom = 1.0;
  };
  std::int64_t count = 1;
  std::string title = "probe";
  Tool tool = Tool::kBrush;
  Group group;
  std::vector<std::string> tags{"a"};
  bool unbound = true;
};

struct SettingsV2 {
  struct Group {
    double zoom = 1.0;
    Tool tool = Tool::kBrush;
  };
  std::int64_t count = 1;
  std::string title = "probe";
  Group group;
  std::vector<std::string> tags{"a"};
};

const OneOf<Tool> kTools{{Tool::kBrush, "brush"}, {Tool::kPen, "pen"}};

// Version 1, whose `count` runs to `top`, so that a second schema can differ
// from it (R38).
Schema<SettingsV1> SchemaV1(std::int64_t top = 100) {
  auto built = Schema<SettingsV1>::Builder(1)
                   .Key("count", &SettingsV1::count,
                        Range<std::int64_t>{.min = 0, .max = top})
                   .Key("title", &SettingsV1::title, MaxLength{32})
                   .Key("tool", &SettingsV1::tool, kTools)
                   .Group("group", &SettingsV1::group,
                          [](auto &group) {
                            group.Key("zoom", &SettingsV1::Group::zoom,
                                      Range<double>{.min = 0.5, .max = 8.0});
                          })
                   .Key("tags", &SettingsV1::tags, MaxCount{4})
                   .Build();
  CHECK(built.has_value());
  return *built;
}

// The keys the second and third versions of the settings share, added to a
// builder.
template <typename Builder>
Builder &AddSettingsV2Keys(Builder &builder) {
  return builder
      .Key("count", &SettingsV2::count, Range<int>{.min = 0, .max = 100})
      .Key("title", &SettingsV2::title, MaxLength{32})
      .Group("group", &SettingsV2::group,
             [](auto &group) {
               group.Key("zoom", &SettingsV2::Group::zoom,
                         Range<double>{.min = 0.5, .max = 8.0});
               group.Key("tool", &SettingsV2::Group::tool, kTools);
             })
      .Key("tags", &SettingsV2::tags, MaxCount{4});
}

Schema<SettingsV2> SchemaV2(int version = 2, bool migrate = true) {
  auto builder = Schema<SettingsV2>::Builder(version);
  AddSettingsV2Keys(builder);
  if (migrate) {
    builder.MigrateFrom(1, {Rename("tool", "group/tool")});
  }
  auto built = builder.Build();
  CHECK(built.has_value());
  return *built;
}

bool Contains(const std::string &text, const std::string &part) {
  return text.contains(part);
}

// How many entries of `folder` start with `prefix`.
int CountStarting(const fs::path &folder, const std::string &prefix) {
  int count = 0;
  for (const auto &entry : fs::directory_iterator(folder)) {
    count += entry.path().filename().string().starts_with(prefix) ? 1 : 0;
  }
  return count;
}

// Whether a socket is at `path`.
bool IsSocket(const fs::path &path) {
  struct stat info {};
  return ::stat(path.c_str(), &info) == 0 && S_ISSOCK(info.st_mode);
}

// A number for each harness, so that no two share a folder.
int NextNumber() {
  static int counter = 0;
  return ++counter;
}

// The temporary scope roots and socket, and the forked service over them.
class Harness {
 public:
  explicit Harness(const std::string &testdir)
      : base_(fs::path(testdir) / ("config-it-" + std::to_string(::getpid()) +
                                   "-" + std::to_string(NextNumber()))),
        edition_(base_ / "editions-dev"),
        machine_(base_ / "machine"),
        socket_(base_ / "run/socket") {
    fs::create_directories(base_);
    for (const fs::path &folder : {base_, edition_, machine_, base_ / "run"}) {
      fs::create_directories(folder);
      Chown(folder, kServiceUid, kServiceUid);
    }
  }

  Harness(const Harness &) = delete;
  Harness &operator=(const Harness &) = delete;
  Harness(Harness &&) = delete;
  Harness &operator=(Harness &&) = delete;

  // R41: from now on the service's reads fail with an I/O error, or work again.
  void FailReads(bool fail) const {
    if (fail) {
      std::ofstream(base_ / "read-fails") << "x";
    } else {
      std::error_code ignored;
      fs::remove(base_ / "read-fails", ignored);
    }
  }

  // Reaps the service whatever the test did, and removes the tree.
  ~Harness() {
    if (service_ > 0) {
      static_cast<void>(Stop());
    }
    // A failed check is easier to read with the service's side of it.
    if (check_failures > 0) {
      std::fputs(Log().c_str(), stderr);
    }
    std::error_code ignored;
    fs::remove_all(base_, ignored);
  }

  [[nodiscard]] const std::string &Socket() const { return socket_string_; }
  [[nodiscard]] const fs::path &Edition() const { return edition_; }
  [[nodiscard]] fs::path SocketPath() const { return socket_; }
  [[nodiscard]] fs::path AppDir(const std::string &app = kApp) const {
    return edition_ / app;
  }
  [[nodiscard]] fs::path File(int version, const std::string &app = kApp,
                              const std::string &name = "settings") const {
    return AppDir(app) / std::to_string(version) / (name + ".kdl");
  }
  [[nodiscard]] pid_t Pid() const { return service_; }
  // A file of the harness's own, which no scope holds.
  [[nodiscard]] fs::path Scratch(const std::string &name) const {
    return base_ / name;
  }
  // What the service has logged, from its stderr.
  [[nodiscard]] std::string Log() const { return Slurp(base_ / "service.log"); }

  // Forks the service, and waits for its socket.
  void Start() {
    service_ = ::fork();
    if (service_ != 0) {
      for (int i = 0; i < 250 && !IsSocket(socket_); ++i) {
        ::usleep(20000);
      }
      return;
    }
    RunService();
  }

  // SIGTERM, and the service's exit status.
  int Stop() {
    // A service a failed check left held would not act on SIGTERM.
    ::kill(service_, SIGCONT);
    ::kill(service_, SIGTERM);
    return Reap();
  }

  // The service's exit status, once it has ended.
  int Reap() {
    int status = 0;
    ::waitpid(service_, &status, 0);
    service_ = 0;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  }

 private:
  // The child: the service as an unused user, without the sandbox, as `main`
  // runs it but for that.
  [[noreturn]] void RunService() const {
    CHECK(::setgid(kServiceUid) == 0);
    CHECK(::setuid(kServiceUid) == 0);
    // R52: SIGHUP, which console-shell sends straight after SIGTERM, is
    // ignored.
    ::signal(SIGHUP, SIG_IGN);
    // The log goes to a file, which the scenarios read.
    // open is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    const int log_fd = ::open((base_ / "service.log").c_str(),
                              O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (log_fd >= 0) {
      ::dup2(log_fd, STDERR_FILENO);
      ::close(log_fd);
    }
    StderrLog log;
    const Layout layout(
        ScopeRoots{.edition = edition_.string(), .machine = machine_.string()});
    AccessPolicy policy;
    policy.app_uid = kAppUid;
    policy.systems = {{.uid = kDisplayUid, .bundle = kDisplay},
                      {.uid = kPinnedUid, .bundle = kPinned}};
    policy.reserved = {kDisplay, kAccounts, kPinned};
    const Tree tree(
        layout, Owner{.uid = ::geteuid(), .gid = ::getegid()},
        [&policy](std::string_view app) {
          return std::ranges::find(policy.reserved, app) !=
                 policy.reserved.end();
        },
        log);
    ConfigFiles real(layout, tree);
    FaultyReads files(real, base_ / "read-fails");
    auto watcher = Watcher::Create(layout);
    auto loop = solibre::kit::EventLoop::Create();
    if (!watcher.has_value() || !loop.has_value()) {
      ::_exit(3);
    }
    Configs configs(files, **watcher, log, layout);
    Hub hub(configs, policy, log);
    auto listener = OpenSocket(socket_.string(), log);
    if (!listener.has_value()) {
      ::_exit(4);
    }
    Service running(**loop, std::move(*listener), hub, configs, **watcher, log,
                    socket_.string());
    ::_exit(running.Run());
  }

  fs::path base_;
  fs::path edition_;
  fs::path machine_;
  fs::path socket_;
  std::string socket_string_ = socket_.string();
  pid_t service_ = 0;
};

// Dispatches the configs until `done` or `limit_ms` passes.
bool PumpUntil(double limit_ms, const std::function<bool()> &done,
               const std::function<void()> &dispatch) {
  const double deadline = NowMs() + limit_ms;
  while (true) {
    dispatch();
    if (done()) {
      return true;
    }
    if (NowMs() > deadline) {
      return false;
    }
    ::usleep(5000);
  }
}

template <class T>
std::optional<Config<T>> TryOpen(const Harness &h, const Schema<T> &schema,
                                 const char *app = kApp,
                                 const char *name = "settings",
                                 bool autosave = true) {
  auto opened = Config<T>::Open(Options{.app = app,
                                        .name = name,
                                        .autosave = autosave,
                                        .socket_path = h.Socket()},
                                schema);
  if (!opened.has_value()) {
    return std::nullopt;
  }
  return std::move(*opened);
}

template <class T>
Config<T> OpenOrDie(const Harness &h, const Schema<T> &schema,
                    const char *app = kApp, const char *name = "settings",
                    bool autosave = true) {
  auto opened = TryOpen(h, schema, app, name, autosave);
  CHECK(opened.has_value());
  if (!opened.has_value()) {
    std::exit(2);
  }
  return std::move(*opened);
}

// Waits until the file holds `part`.
bool FileHolds(
    const fs::path &file, const std::string &part, double limit_ms,
    const std::function<void()> &dispatch = [] {}) {
  return PumpUntil(
      limit_ms, [&] { return Contains(Slurp(file), part); }, dispatch);
}

void TestAFreshConfigGetsDefaultsAndAFile() {
  Harness h("/tmp/solibre-test");
  h.Start();
  const auto schema = SchemaV1();
  {
    const Config<SettingsV1> config = OpenOrDie(h, schema);
    CHECK(config.Synced());
    CHECK(config.Get().count == 1);
    CHECK(config.Get().title == "probe");
    CHECK(config.Get().tags.size() == 1);
    CHECK(config.Get().group.zoom == 1.0);
  }
  struct stat info {};
  CHECK(::stat(h.File(1).c_str(), &info) == 0);
  CHECK(info.st_uid == kServiceUid);
  CHECK((info.st_mode & 07777) == 0644);
  const std::string text = Slurp(h.File(1));
  CHECK(text.starts_with("// Written by the config service: "));
  CHECK(Contains(text, "config schema=1 {"));
  CHECK(Contains(text, "    count 1\n"));
  CHECK(Contains(text, "    tool \"brush\"\n"));
  CHECK(Contains(text, "        zoom 1.0\n"));
  // R19: nothing the service made has a name beginning with a dot, and the
  // folders hold only the version and the config.
  CHECK(CountStarting(h.AppDir(), ".") == 0);
  CHECK(CountStarting(h.File(1).parent_path(), ".") == 0);
  CHECK(CountStarting(h.File(1).parent_path(), "settings.kdl") == 1);
  CHECK(h.Stop() == 0);
}

// The first of some names, or a name that is none.
std::string FirstOf(const std::vector<std::string> &names) {
  return names.empty() ? std::string("?") : names.front();
}

// Whether a child ended with `code`.
bool ExitedWith(int status, int code) {
  return WIFEXITED(status) && WEXITSTATUS(status) == code;
}

// Notes the keys of each change event, in order.
struct Seen {
  std::vector<std::string> keys;

  template <class T>
  void Listen(Config<T> &config) {
    config.OnChange([this](const T &, const ChangedKeys &changed) {
      for (const std::string &path : changed) {
        keys.push_back(path);
      }
    });
  }
};

void TestAValueSurvivesARestartAndAnotherClientSeesTheEdit() {
  Harness h("/tmp/solibre-test");
  h.Start();
  const auto schema = SchemaV1();
  Config<SettingsV1> a = OpenOrDie(h, schema);
  Config<SettingsV1> b = OpenOrDie(h, schema);
  Seen seen;
  seen.Listen(b);
  const auto rejected = a.Edit([](SettingsV1 &values) {
    values.count = 7;
    values.tool = Tool::kPen;
    values.group.zoom = 2.5;
    values.title = std::string(40, 'x');  // longer than MaxLength
    values.unbound = false;               // not a key
  });
  CHECK(rejected.size() == 1);
  CHECK(FirstOf(rejected) == "title");
  CHECK(a.Get().count == 7);
  CHECK(a.Get().title == "probe");
  CHECK(a.Get().unbound);
  CHECK(PumpUntil(
      2000, [&] { return a.Synced() && seen.keys.size() == 3; },
      [&] {
        a.Dispatch();
        b.Dispatch();
      }));
  CHECK(b.Get().count == 7);
  CHECK(b.Get().tool == Tool::kPen);
  CHECK(b.Get().group.zoom == 2.5);
  CHECK((seen.keys == std::vector<std::string>{"count", "tool", "group/zoom"}));
  { const Config<SettingsV1> gone = std::move(a); }
  CHECK(h.Stop() == 0);
  h.Start();
  const Config<SettingsV1> again = OpenOrDie(h, schema);
  CHECK(again.Get().count == 7);
  CHECK(again.Get().tool == Tool::kPen);
  CHECK(again.Get().group.zoom == 2.5);
  CHECK(h.Stop() == 0);
}

// R52: the service writes what is unwritten on SIGTERM, ignores the SIGHUP that
// follows at once, removes the socket and exits 0.
void TestSigtermThenSighupWritesEverythingAndExitsCleanly() {
  Harness h("/tmp/solibre-test");
  h.Start();
  Config<SettingsV1> config = OpenOrDie(h, SchemaV1());
  const double edited = NowMs();
  config.Edit([](SettingsV1 &values) { values.count = 42; });
  CHECK(PumpUntil(
      2000, [&] { return config.Synced(); }, [&] { config.Dispatch(); }));
  // Still inside the debounce, so only the flush on SIGTERM can write it; a
  // slow turn may pass the second first, and then there is nothing to tell.
  if (NowMs() - edited < kDebounceMs - kDebounceLeewayMs) {
    CHECK(!Contains(Slurp(h.File(1)), "count 42"));
  }
  ::kill(h.Pid(), SIGTERM);
  ::kill(h.Pid(), SIGHUP);
  CHECK(h.Reap() == 0);
  CHECK(Contains(Slurp(h.File(1)), "count 42"));
  CHECK(!Exists(h.SocketPath()));
}

// R50: whatever is at the socket's path is cleared before the service listens.
void TestAStaleSocketOrAFolderAtItsPathIsCleared() {
  Harness h("/tmp/solibre-test");
  { std::ofstream(h.SocketPath()) << "stale"; }
  Chown(h.SocketPath(), kServiceUid, kServiceUid);
  h.Start();
  struct stat info {};
  CHECK(::stat(h.SocketPath().c_str(), &info) == 0);
  CHECK(S_ISSOCK(info.st_mode));
  CHECK(h.Stop() == 0);
  fs::create_directories(h.SocketPath() / "inside");
  Chown(h.SocketPath(), kServiceUid, kServiceUid);
  h.Start();
  CHECK(::stat(h.SocketPath().c_str(), &info) == 0);
  CHECK(S_ISSOCK(info.st_mode));
  std::size_t asides = 0;
  for (const auto &entry :
       fs::directory_iterator(h.SocketPath().parent_path())) {
    if (entry.path().filename().string().starts_with("socket.broken-")) {
      ++asides;
    }
  }
  CHECK(asides == 1);
  CHECK(h.Stop() == 0);
}

// R30: a hand edit in place, by a rename and by deletions.
void TestAHandEditMakesAChangeEventAndIsRepaired() {
  Harness h("/tmp/solibre-test");
  h.Start();
  Config<SettingsV1> config = OpenOrDie(h, SchemaV1());
  const auto settle = [&] { config.Dispatch(); };
  config.Edit([](SettingsV1 &values) { values.count = 5; });
  // Written, so that the hand edit is not mistaken for the service's own.
  CHECK(FileHolds(h.File(1), "count 5", 3000, settle));
  // The service is done with its own write, folder sync included.
  ::usleep(500000);
  settle();
  Seen seen;
  seen.Listen(config);
  // A change in place.
  std::string text = Slurp(h.File(1));
  text.replace(text.find("count 5"), 7, "count 9");
  std::ofstream(h.File(1), std::ios::trunc) << text;
  CHECK(PumpUntil(3000, [&] { return !seen.keys.empty(); }, settle));
  CHECK((seen.keys == std::vector<std::string>{"count"}));
  CHECK(config.Get().count == 9);
  // A replacement by rename, as `sed -i` does, by root: the service's own copy
  // replaces it, so the entry is the service's again.
  seen.keys.clear();
  text.replace(text.find("count 9"), 7, "count 3");
  std::ofstream(h.File(1).string() + ".sed") << text;
  CHECK(::rename((h.File(1).string() + ".sed").c_str(), h.File(1).c_str()) ==
        0);
  CHECK(PumpUntil(3000, [&] { return !seen.keys.empty(); }, settle));
  CHECK(config.Get().count == 3);
  struct stat info {};
  CHECK(::stat(h.File(1).c_str(), &info) == 0);
  CHECK(info.st_uid == kServiceUid);
  // A deleted file, a deleted version folder and a deleted app folder each
  // make the defaults again, and the file again.
  const std::vector<fs::path> removals = {h.File(1), h.AppDir() / "1",
                                          h.AppDir()};
  for (const fs::path &removal : removals) {
    config.Edit([](SettingsV1 &values) { values.count = 5; });
    CHECK(FileHolds(h.File(1), "count 5", 3000, settle));
    seen.keys.clear();
    fs::remove_all(removal);
    CHECK(PumpUntil(2500, [&] { return !seen.keys.empty(); }, settle));
    CHECK(config.Get().count == 1);
    CHECK(PumpUntil(2500, [&] { return Exists(h.File(1)); }, settle));
  }
  CHECK(h.Stop() == 0);
}

// R32, R33: the version asked for migrates from the newest below it, whatever
// is stored above, and leaves every other version's file as it was.
void TestAVersionTwoConfigMigratesFromVersionOneNotFromVersionThree() {
  // `h` is started and stopped in the body, which the const check misses.
  // NOLINTNEXTLINE(misc-const-correctness)
  Harness h("/tmp/solibre-test");
  h.Start();
  {
    // Used through a lambda, which the check doesn't see.
    // NOLINTNEXTLINE(misc-const-correctness)
    Config<SettingsV1> one = OpenOrDie(h, SchemaV1());
    one.Edit([](SettingsV1 &values) {
      values.tool = Tool::kPen;
      values.count = 4;
    });
    CHECK(
        PumpUntil(2000, [&] { return one.Synced(); }, [&] { one.Dispatch(); }));
  }
  {
    // Used through a lambda, which the check doesn't see.
    // NOLINTNEXTLINE(misc-const-correctness)
    Config<SettingsV2> three = OpenOrDie(h, SchemaV2(3, false));
    three.Edit([](SettingsV2 &values) { values.count = 9; });
    CHECK(PumpUntil(
        2000, [&] { return three.Synced(); }, [&] { three.Dispatch(); }));
  }
  CHECK(FileHolds(h.File(1), "count 4", 3000));
  CHECK(FileHolds(h.File(3), "count 9", 3000));
  const std::string one_before = Slurp(h.File(1));
  const std::string three_before = Slurp(h.File(3));
  CHECK(Contains(one_before, "count 4"));
  CHECK(Contains(three_before, "count 9"));
  const Config<SettingsV2> two = OpenOrDie(h, SchemaV2());
  CHECK(two.Get().count == 4);
  CHECK(two.Get().group.tool == Tool::kPen);
  CHECK(Slurp(h.File(1)) == one_before);
  CHECK(Slurp(h.File(3)) == three_before);
  CHECK(Contains(Slurp(h.File(2)), "tool \"pen\""));
  CHECK(h.Stop() == 0);
}

// R17, R74: with no service the library serves the defaults, then sends the
// edit made meanwhile once the service is there.
void TestAMissingServiceGivesDefaultsAndAReconnect() {
  Harness h("/tmp/solibre-test");
  const auto schema = SchemaV1();
  const double started = NowMs();
  Config<SettingsV1> config = OpenOrDie(h, schema);
  CHECK(NowMs() - started < 500);
  CHECK(!config.Synced());
  CHECK(config.Get().count == 1);
  config.Edit([](SettingsV1 &values) { values.count = 8; });
  CHECK(config.Get().count == 8);
  h.Start();
  CHECK(PumpUntil(
      5000, [&] { return config.Synced(); }, [&] { config.Dispatch(); }));
  CHECK(config.Get().count == 8);
  CHECK(h.Stop() == 0);
}

// R75: while a key has an Edit the service hasn't answered, a change to it from
// elsewhere doesn't change Get; once the Edit is saved, the service holds it.
void TestAnUnsavedEditIsNotOverwrittenByAnotherClient() {
  Harness h("/tmp/solibre-test");
  h.Start();
  const auto schema = SchemaV1();
  Config<SettingsV1> mine = OpenOrDie(h, schema, kApp, "settings", false);
  Config<SettingsV1> other = OpenOrDie(h, schema);
  const auto pump = [&] {
    mine.Dispatch();
    other.Dispatch();
  };
  mine.Edit([](SettingsV1 &values) { values.count = 11; });
  other.Edit([](SettingsV1 &values) { values.count = 22; });
  CHECK(PumpUntil(2000, [&] { return other.Synced(); }, pump));
  // The service holds 22 and has told `mine`, which keeps its own unsaved 11.
  ::usleep(200000);
  pump();
  CHECK(mine.Get().count == 11);
  mine.Save();
  CHECK(PumpUntil(2000, [&] { return mine.Synced(); }, pump));
  CHECK(PumpUntil(2000, [&] { return other.Get().count == 11; }, pump));
  CHECK(mine.Get().count == 11);
  CHECK(h.Stop() == 0);
}

// R38: a client whose schema differs gets its own defaults, and its writes are
// neither stored nor sent on.
void TestAClientInConflictKeepsToItsOwnValues() {
  Harness h("/tmp/solibre-test");
  h.Start();
  Config<SettingsV1> first = OpenOrDie(h, SchemaV1(100));
  Config<SettingsV1> second = OpenOrDie(h, SchemaV1(50));
  Seen seen;
  seen.Listen(second);
  first.Edit([](SettingsV1 &values) { values.count = 7; });
  second.Edit([](SettingsV1 &values) { values.count = 3; });
  const auto pump = [&] {
    first.Dispatch();
    second.Dispatch();
  };
  CHECK(
      PumpUntil(2000, [&] { return first.Synced() && second.Synced(); }, pump));
  ::usleep(300000);
  pump();
  CHECK(first.Get().count == 7);
  CHECK(second.Get().count == 3);
  CHECK(seen.keys.empty());
  { const Config<SettingsV1> closing = std::move(first); }
  CHECK(h.Stop() == 0);
  h.Start();
  const Config<SettingsV1> again = OpenOrDie(h, SchemaV1(100));
  CHECK(again.Get().count == 7);
  CHECK(h.Stop() == 0);
}

// Opens `app` as `uid` in a child, and gives how it went.
enum class Opened { kYes, kNotPermitted, kOtherwise };

Opened OpenAs(const Harness &h, uid_t uid, const char *app) {
  const pid_t child = ::fork();
  if (child == 0) {
    CHECK(::setgid(uid) == 0);
    CHECK(::setuid(uid) == 0);
    auto opened = Config<SettingsV1>::Open(
        Options{.app = app, .name = "access", .socket_path = h.Socket()},
        SchemaV1());
    if (opened.has_value()) {
      ::_exit(0);
    }
    ::_exit(opened.error().refusal == Refusal::kNotPermitted ? 10 : 11);
  }
  int status = 0;
  ::waitpid(child, &status, 0);
  const int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  if (code == 0) {
    return Opened::kYes;
  }
  return code == 10 ? Opened::kNotPermitted : Opened::kOtherwise;
}

// R42, R43, R76: each uid may use only its own app ids.
void TestEachUidMayUseOnlyTheAppIdsAccessGivesIt() {
  Harness h("/tmp/solibre-test");
  h.Start();
  CHECK(OpenAs(h, 0, "org.example.any") == Opened::kYes);
  CHECK(OpenAs(h, 0, kDisplay) == Opened::kYes);
  CHECK(OpenAs(h, kDisplayUid, kDisplay) == Opened::kYes);
  CHECK(OpenAs(h, kDisplayUid, "org.example.any") == Opened::kNotPermitted);
  CHECK(OpenAs(h, kAppUid, "org.example.any") == Opened::kYes);
  CHECK(OpenAs(h, kAppUid, kDisplay) == Opened::kNotPermitted);
  CHECK(OpenAs(h, kAppUid, kAccounts) == Opened::kNotPermitted);
  CHECK(OpenAs(h, kOtherUid, "org.example.any") == Opened::kNotPermitted);
  CHECK(OpenAs(h, kOtherUid, kDisplay) == Opened::kNotPermitted);
  // pinned-folders R40: the pinned-places service may use its own app id
  // alone, and `app` may not use it.
  CHECK(OpenAs(h, kPinnedUid, kPinned) == Opened::kYes);
  CHECK(OpenAs(h, kPinnedUid, "org.example.any") == Opened::kNotPermitted);
  CHECK(OpenAs(h, kPinnedUid, kDisplay) == Opened::kNotPermitted);
  CHECK(OpenAs(h, kAppUid, kPinned) == Opened::kNotPermitted);
  CHECK(h.Stop() == 0);
}

// R76, R24: a reserved app folder another owns is left as it is, and a write
// that needs it fails as R40 says, with nothing wrong for the client.
void TestAReservedAppFolderAnotherUidOwnsIsLeftAlone() {
  Harness h("/tmp/solibre-test");
  fs::create_directories(h.AppDir(kDisplay));
  Chown(h.AppDir(kDisplay), 0, 0);
  Chmod(h.AppDir(kDisplay), 0755);
  h.Start();
  Config<SettingsV1> config = OpenOrDie(h, SchemaV1(), kDisplay);
  CHECK(config.Get().count == 1);
  config.Edit([](SettingsV1 &values) { values.count = 6; });
  CHECK(PumpUntil(
      2000, [&] { return config.Synced(); }, [&] { config.Dispatch(); }));
  ::usleep(1500000);
  struct stat info {};
  CHECK(::stat(h.AppDir(kDisplay).c_str(), &info) == 0);
  CHECK(info.st_uid == 0);
  CHECK(fs::is_empty(h.AppDir(kDisplay)));
  CHECK(config.Get().count == 6);
  CHECK(h.Stop() == 0);
}

// Makes the version folder of `h`'s app as the service's own, and the config
// file `name` in it with `text`.
void PrepareFile(const Harness &h, int version, const std::string &text,
                 const std::string &name = "settings") {
  const fs::path file = h.File(version, kApp, name);
  fs::create_directories(file.parent_path());
  for (const fs::path &folder : {h.AppDir(), file.parent_path()}) {
    Chown(folder, kServiceUid, kServiceUid);
    Chmod(folder, 0755);
  }
  std::ofstream(file) << text;
  Chown(file, kServiceUid, kServiceUid);
  Chmod(file, 0644);
}

// R27: a file that isn't KDL is moved aside and the config built again from
// the defaults.
void TestAFileThatIsNotKdlIsMovedAsideAndRebuilt() {
  Harness h("/tmp/solibre-test");
  PrepareFile(h, 1, "not { kdl [");
  h.Start();
  const Config<SettingsV1> config = OpenOrDie(h, SchemaV1());
  CHECK(config.Get().count == 1);
  CHECK(config.Get().title == "probe");
  CHECK(CountStarting(h.File(1).parent_path(), "settings.kdl.broken-") == 1);
  CHECK(Contains(Slurp(h.File(1)), "config schema=1"));
  CHECK(h.Stop() == 0);
}

// R25, R26: a key the file lacks is served its default and added to it, and an
// invalid value is served as the default and left as it is written.
void TestAMissingKeyIsAddedAndAnInvalidValueIsKept() {
  Harness h("/tmp/solibre-test");
  PrepareFile(h, 1,
              "config schema=1 {\n    count \"lots\"\n    tool \"pen\"\n}\n");
  h.Start();
  Config<SettingsV1> config = OpenOrDie(h, SchemaV1());
  CHECK(config.Get().count == 1);
  CHECK(config.Get().tool == Tool::kPen);
  CHECK(config.Get().title == "probe");
  CHECK(FileHolds(h.File(1), "title \"probe\"", 3000,
                  [&] { config.Dispatch(); }));
  CHECK(Contains(Slurp(h.File(1)), "count \"lots\""));
  CHECK(h.Stop() == 0);
}

// R28: a link where the config file should be is moved aside, not followed.
void TestALinkAtTheConfigFileIsMovedAsideAndRebuilt() {
  Harness h("/tmp/solibre-test");
  PrepareFile(h, 1, "unused");
  fs::remove(h.File(1));
  fs::create_symlink("/etc/hostname", h.File(1));
  Chown(h.File(1), kServiceUid, kServiceUid);
  h.Start();
  const Config<SettingsV1> config = OpenOrDie(h, SchemaV1());
  CHECK(config.Get().count == 1);
  CHECK(CountStarting(h.File(1).parent_path(), "settings.kdl.broken-") == 1);
  CHECK(!fs::is_symlink(h.File(1)));
  CHECK(Contains(Slurp(h.File(1)), "config schema=1"));
  CHECK(h.Stop() == 0);
}

// R20: a leftover staging file, whatever its kind, goes when the config is
// opened.
void TestALeftoverStagingFolderIsRemovedWhenTheConfigIsOpened() {
  Harness h("/tmp/solibre-test");
  PrepareFile(h, 1, "config schema=1 {\n}\n");
  const fs::path staging = h.File(1).string() + ".new";
  fs::create_directories(staging / "inner");
  Chown(staging, kServiceUid, kServiceUid);
  Chown(staging / "inner", kServiceUid, kServiceUid);
  h.Start();
  const Config<SettingsV1> config = OpenOrDie(h, SchemaV1());
  CHECK(config.Get().count == 1);
  CHECK(!Exists(staging));
  CHECK(h.Stop() == 0);
}

// R47: a connection that sends no hello is ended after 5 seconds.
void TestAConnectionWithNoHelloIsEnded() {
  Harness h("/tmp/solibre-test");
  h.Start();
  auto connected = solibre::kit::Connect(h.Socket());
  CHECK(connected.has_value());
  if (!connected.has_value()) {
    return;
  }
  const double started = NowMs();
  bool ended = false;
  while (!ended && NowMs() - started < 7000) {
    auto got = solibre::kit::Receive(connected->Get(), 65536);
    ended = got.has_value() && got->closed;
    ::usleep(50000);
  }
  CHECK(ended);
  CHECK(NowMs() - started >= 4900);
  CHECK(h.Stop() == 0);
}

// R48: the 129th connection is closed at once.
void TestThe129thConnectionIsClosedAtOnce() {
  Harness h("/tmp/solibre-test");
  h.Start();
  std::vector<solibre::kit::UniqueFd> sockets;
  for (int i = 0; i < 128; ++i) {
    auto connected = solibre::kit::Connect(h.Socket());
    // The listener's backlog may be full for a moment: the service takes one
    // connection a turn.
    for (int tries = 0; !connected.has_value() && tries < 100; ++tries) {
      ::usleep(10000);
      connected = solibre::kit::Connect(h.Socket());
    }
    CHECK(connected.has_value());
    if (!connected.has_value()) {
      return;
    }
    // A hello at once, so that no connection is ended for its silence (R47)
    // however long the others take.
    CHECK(solibre::kit::Send(connected->Get(),
                             Encode(ClientMessage(Hello{
                                 .lowest = 1, .highest = 1, .app = kApp})),
                             std::nullopt)
              .has_value());
    sockets.push_back(std::move(*connected));
  }
  // All 128 are accepted before the next one comes.
  ::usleep(500000);
  auto extra = solibre::kit::Connect(h.Socket());
  CHECK(extra.has_value());
  bool closed = false;
  for (int i = 0; i < 40 && !closed && extra.has_value(); ++i) {
    auto got = solibre::kit::Receive(extra->Get(), 65536);
    closed = got.has_value() && got->closed;
    ::usleep(50000);
  }
  CHECK(closed);
  sockets.clear();
  CHECK(h.Stop() == 0);
}

// R40: a scope root that is no folder fails every write; the values are kept
// and served, and the file is written once the root is back.
void TestAFailingRootKeepsTheValuesAndWritesThemWhenItIsBack() {
  Harness h("/tmp/solibre-test");
  h.Start();
  Config<SettingsV1> config = OpenOrDie(h, SchemaV1());
  const auto settle = [&] { config.Dispatch(); };
  CHECK(FileHolds(h.File(1), "count 1", 3000, settle));
  fs::remove_all(h.Edition());
  { std::ofstream(h.Edition()) << "not a folder"; }
  // The deletion is a hand edit, so the service reads again, and keeps what it
  // holds (R40).
  ::usleep(1500000);
  settle();
  config.Edit([](SettingsV1 &values) { values.count = 12; });
  CHECK(PumpUntil(2000, [&] { return config.Synced(); }, settle));
  CHECK(config.Get().count == 12);
  ::usleep(1500000);
  settle();
  CHECK(config.Get().count == 12);
  CHECK(config.Synced());
  // The root comes back.
  fs::remove(h.Edition());
  fs::create_directories(h.Edition());
  Chown(h.Edition(), kServiceUid, kServiceUid);
  CHECK(FileHolds(h.File(1), "count 12", 8000, settle));
  CHECK(h.Stop() == 0);
}

// Q4, R52: SIGTERM then SIGHUP with 64 configs unwritten, each of another app
// id, and real fsyncs: the service exits within 2000 ms with every file
// written. The time it took is printed with the load average.
void TestSigtermWith64ConfigsUnwrittenExitsWithinTwoSeconds() {
  Harness h("/tmp/solibre-test");
  h.Start();
  const auto schema = SchemaV1();
  std::vector<Config<SettingsV1>> configs;
  configs.reserve(64);
  for (int index = 0; index < 64; ++index) {
    const std::string app = "org.example.q4-" + std::to_string(index);
    configs.push_back(OpenOrDie(h, schema, app.c_str()));
  }
  for (Config<SettingsV1> &config : configs) {
    config.Edit([](SettingsV1 &values) { values.count = 21; });
  }
  const auto pump = [&] {
    for (Config<SettingsV1> &config : configs) {
      config.Dispatch();
    }
  };
  CHECK(PumpUntil(
      2000,
      [&] {
        return std::ranges::all_of(
            configs, [](const Config<SettingsV1> &c) { return c.Synced(); });
      },
      pump));
  const double started = NowMs();
  ::kill(h.Pid(), SIGTERM);
  ::kill(h.Pid(), SIGHUP);
  CHECK(h.Reap() == 0);
  const double took = NowMs() - started;
  std::string load;
  std::ifstream("/proc/loadavg") >> load;
  const std::string line =
      "q4: exit after SIGTERM in " + std::to_string(static_cast<int>(took)) +
      " ms with 64 configs unwritten (load average " + load + ")";
  std::puts(line.c_str());
  CHECK(took < 2000);
  for (int index = 0; index < 64; ++index) {
    const std::string app = "org.example.q4-" + std::to_string(index);
    CHECK(Contains(Slurp(h.File(1, app)), "count 21"));
  }
}

// How many times `part` occurs in `text`.
int CountOf(const std::string &text, const std::string &part) {
  int count = 0;
  for (std::size_t at = text.find(part); at != std::string::npos;
       at = text.find(part, at + part.size())) {
    ++count;
  }
  return count;
}

// Notes each change event's keys, one list for each event, and the order its
// listeners ran in.
struct EventLog {
  std::vector<std::vector<std::string>> events;
  std::vector<std::string> order;

  template <class T>
  void Listen(Config<T> &config) {
    config.OnChange([this](const T &, const ChangedKeys &changed) {
      events.emplace_back(changed.begin(), changed.end());
      order.emplace_back("first");
    });
    config.OnChange([this](const T &, const ChangedKeys &) {
      order.emplace_back("second");
    });
  }
};

// poll.h is the header musl and glibc both have; the check wants glibc's
// <sys/poll.h>.
// NOLINTBEGIN(misc-include-cleaner)
// Whether `fd` is readable now, or within `limit_ms`.
bool Readable(int fd, int limit_ms) {
  struct pollfd entry = {};
  entry.fd = fd;
  entry.events = POLLIN;
  return ::poll(&entry, 1, limit_ms) == 1 && (entry.revents & POLLIN) != 0;
}

// Waits up to `limit_ms` for `fd` to take a send, and says whether its peer is
// still there.
bool StillConnected(int fd, int limit_ms) {
  struct pollfd entry = {};
  entry.fd = fd;
  entry.events = POLLOUT;
  ::poll(&entry, 1, limit_ms);
  return (entry.revents & (POLLERR | POLLHUP | POLLNVAL)) == 0;
}
// NOLINTEND(misc-include-cleaner)

// R6, R7, R9 to R14, R37: an Edit reaches the other clients merged, and an
// own Edit, Save and Reset make no event for their own Config.
void TestEditsAreMergedSavedResetAndHeardByTheOthers() {
  Harness h("/tmp/solibre-test");
  h.Start();
  const auto schema = SchemaV1();
  Config<SettingsV1> mine = OpenOrDie(h, schema);
  Config<SettingsV1> other = OpenOrDie(h, schema);
  Config<SettingsV1> manual = OpenOrDie(h, schema, kApp, "settings", false);
  EventLog theirs;
  theirs.Listen(other);
  EventLog own;
  own.Listen(mine);
  const auto pump = [&] {
    mine.Dispatch();
    other.Dispatch();
    manual.Dispatch();
  };
  // R14: one descriptor for the Config's life, readable while there is work.
  const int event_fd = other.EventFd();
  CHECK(!Readable(event_fd, 0));
  // R9: the first Edit goes at once, and the two within 50 ms after it are
  // sent once, each key with its last value. R13: the keys come in schema
  // order.
  mine.Edit([](SettingsV1 &values) { values.count = 2; });
  mine.Edit([](SettingsV1 &values) { values.title = "x"; });
  mine.Edit([](SettingsV1 &values) { values.count = 3; });
  CHECK(Readable(event_fd, 2000));
  CHECK(PumpUntil(
      3000, [&] { return other.Get().count == 3 && other.Get().title == "x"; },
      pump));
  CHECK(!Readable(event_fd, 0));
  CHECK(other.EventFd() == event_fd);
  // R13: its own Edits made no event for `mine`, once it has heard the
  // answers to them.
  CHECK(PumpUntil(3000, [&] { return mine.Synced(); }, pump));
  CHECK(own.events.empty());
  CHECK(theirs.events.size() <= 2);
  CHECK((theirs.events.back() == std::vector<std::string>{"count", "title"}));
  // R13: the listeners run in the order added, once per event.
  CHECK(theirs.order.size() == theirs.events.size() * 2);
  CHECK(theirs.order.front() == "first");
  CHECK(theirs.order[1] == "second");
  // R7: a key set to what it holds is no change, and sends nothing.
  CHECK(mine.Edit([](SettingsV1 &values) { values.count = 3; }).empty());
  // Nothing is due or unanswered, so nothing was sent.
  CHECK(mine.Synced());
  const std::size_t heard = theirs.events.size();
  PumpUntil(150, [] { return false; }, pump);
  CHECK(theirs.events.size() == heard);
  // R10: with autosave off an Edit changes Get at once and sends nothing until
  // Save, which sends the Edits merged, and nothing when there are none.
  manual.Edit([](SettingsV1 &values) { values.count = 4; });
  manual.Edit([](SettingsV1 &values) { values.group.zoom = 2.0; });
  CHECK(manual.Get().count == 4);
  CHECK(manual.Synced());
  PumpUntil(150, [] { return false; }, pump);
  CHECK(other.Get().count == 3);
  manual.Save();
  CHECK(PumpUntil(
      3000, [&] { return other.Get().count == 4 && manual.Synced(); }, pump));
  CHECK(other.Get().group.zoom == 2.0);
  const std::size_t saved = theirs.events.size();
  manual.Save();
  CHECK(manual.Synced());
  PumpUntil(150, [] { return false; }, pump);
  CHECK(theirs.events.size() == saved);
  // R11: Reset is an Edit that sets every bound key to its default.
  // The other Configs' Edits above did reach `mine`.
  const std::size_t own_before = own.events.size();
  mine.Reset();
  CHECK(mine.Get().count == 1);
  CHECK(mine.Get().title == "probe");
  CHECK(PumpUntil(
      3000,
      [&] { return other.Get().count == 1 && other.Get().title == "probe"; },
      pump));
  // R13: a Reset makes no event for its own Config either.
  CHECK(PumpUntil(3000, [&] { return mine.Synced(); }, pump));
  CHECK(own.events.size() == own_before);
  // R12: a destroyed Config sends its merged Edits at once, and closes.
  {
    Config<SettingsV1> leaving = OpenOrDie(h, schema, kApp, "bye");
    leaving.Edit([](SettingsV1 &values) { values.count = 70; });
    leaving.Edit([](SettingsV1 &values) { values.title = "z"; });
  }
  CHECK(FileHolds(h.File(1, kApp, "bye"), "title \"z\"", 2000, pump));
  CHECK(Contains(Slurp(h.File(1, kApp, "bye")), "count 70"));
  CHECK(h.Stop() == 0);
}

// A config of nine strings that together can pass the values limit.
struct Wide {
  std::string a;
  std::string b;
  std::string c;
  std::string d;
  std::string e;
  std::string f;
  std::string g;
  std::string h;
  std::string i;
};

// The schema of nine strings of up to 4096 bytes: nine of the large ones pass
// R8's values limit, seven do not.
Schema<Wide> WideSchema() {
  auto built = Schema<Wide>::Builder(1)
                   .Key("a", &Wide::a, MaxLength{4096})
                   .Key("b", &Wide::b, MaxLength{4096})
                   .Key("c", &Wide::c, MaxLength{4096})
                   .Key("d", &Wide::d, MaxLength{4096})
                   .Key("e", &Wide::e, MaxLength{4096})
                   .Key("f", &Wide::f, MaxLength{4096})
                   .Key("g", &Wide::g, MaxLength{4096})
                   .Key("h", &Wide::h, MaxLength{4096})
                   .Key("i", &Wide::i, MaxLength{4096})
                   .Build();
  CHECK(built.has_value());
  if (!built.has_value()) {
    std::exit(2);
  }
  return *built;
}

// R8: an Edit that would pass the values limit applies none of its keys.
void TestAnEditPastTheValuesLimitAppliesNoneOfItsKeys() {
  Harness h("/tmp/solibre-test");
  h.Start();
  Config<Wide> config = OpenOrDie(h, WideSchema(), kApp, "wide");
  const std::string big(4000, 'x');
  const auto kept = config.Edit([&big](Wide &values) {
    values.a = values.b = values.c = values.d = values.e = values.f = big;
    values.g = values.h = values.i = big;
  });
  CHECK(kept.size() == 9);
  CHECK(config.Get().a.empty());
  CHECK(config.Get().i.empty());
  // Seven of them are under the limit.
  CHECK(config
            .Edit([&big](Wide &values) {
              values.a = values.b = values.c = values.d = values.e = big;
              values.f = values.g = big;
            })
            .empty());
  CHECK(config.Get().g == big);
  // The service took them as well: the file holds the last of them.
  CHECK(FileHolds(h.File(1, kApp, "wide"), "g \"" + big + "\"", 5000,
                  [&] { config.Dispatch(); }));
  CHECK(h.Stop() == 0);
}

// The inodes of the sockets this process holds.
std::set<std::string> OwnSockets() {
  std::set<std::string> found;
  std::error_code ignored;
  for (const auto &entry : fs::directory_iterator("/proc/self/fd", ignored)) {
    const fs::path target = fs::read_symlink(entry.path(), ignored);
    if (target.string().starts_with("socket:")) {
      found.insert(target.string());
    }
  }
  return found;
}

// R16: past 256 KiB unsent to a service that isn't reading, the library drops
// the connection, makes a new one, and sends its Edits merged on it.
void TestAConfigPastTheUnsentLimitDropsItsConnectionAndSendsItsEditsAgain() {
  Harness h("/tmp/solibre-test");
  h.Start();
  Config<Wide> config = OpenOrDie(h, WideSchema(), kApp, "wide");
  const auto pump = [&] { config.Dispatch(); };
  CHECK(PumpUntil(2000, [&] { return config.Synced(); }, pump));
  const std::set<std::string> before = OwnSockets();
  CHECK(!before.empty());
  CHECK(::kill(h.Pid(), SIGSTOP) == 0);
  // Each round's Edit, sent after R6's 50 ms, is about 28 KB the held service
  // doesn't read: the socket fills, then the library keeps the rest, until it
  // passes 256 KiB.
  std::string last;
  int rounds = 0;
  for (; rounds < kMostUnsentRounds && OwnSockets() == before; ++rounds) {
    last.assign(4000, static_cast<char>('a' + (rounds % 26)));
    config.Edit([&last](Wide &values) {
      values.a = values.b = values.c = values.d = last;
      values.e = values.f = values.g = last;
    });
    PumpUntil(kPastMergeSpacingMs, [] { return false; }, pump);
  }
  const std::set<std::string> after = OwnSockets();
  // The Config's own socket is released. Each round adds under 28 KB past
  // what the socket took, so 256 KiB is not passed sooner.
  CHECK(rounds >= 10);
  for (const std::string &socket : before) {
    CHECK(!after.contains(socket));
  }
  CHECK(!last.empty());
  CHECK(::kill(h.Pid(), SIGCONT) == 0);
  CHECK(FileHolds(h.File(1, kApp, "wide"), "g \"" + last + "\"", 8000, pump));
  CHECK(PumpUntil(8000, [&] { return config.Synced(); }, pump));
  CHECK(config.Get().g == last);
  CHECK(h.Stop() == 0);
}

// R15, R16, R17: a Config whose service restarts serves what it has, takes its
// Edits meanwhile, reconnects by itself and sends them.
void TestAConfigReconnectsWhenTheServiceRestartsAndKeepsItsEdits() {
  Harness h("/tmp/solibre-test");
  h.Start();
  Config<SettingsV1> config = OpenOrDie(h, SchemaV1());
  const auto pump = [&] { config.Dispatch(); };
  config.Edit([](SettingsV1 &values) { values.count = 5; });
  CHECK(PumpUntil(2000, [&] { return config.Synced(); }, pump));
  CHECK(h.Stop() == 0);
  CHECK(PumpUntil(2000, [&] { return !config.Synced(); }, pump));
  CHECK(config.Get().count == 5);
  config.Edit([](SettingsV1 &values) { values.count = 6; });
  CHECK(config.Get().count == 6);
  h.Start();
  CHECK(PumpUntil(8000, [&] { return config.Synced(); }, pump));
  CHECK(config.Get().count == 6);
  CHECK(FileHolds(h.File(1), "count 6", 3000, pump));
  CHECK(h.Stop() == 0);
}

// Takes what is written to this process's stderr, until `Text` gives it back.
class StderrCapture {
 public:
  explicit StderrCapture(const fs::path &file)
      : file_(file), saved_(::dup(STDERR_FILENO)) {
    // open is variadic in its C declaration.
    const int made =
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
        ::open(file.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    ::dup2(made, STDERR_FILENO);
    ::close(made);
  }

  StderrCapture(const StderrCapture &) = delete;
  StderrCapture &operator=(const StderrCapture &) = delete;
  StderrCapture(StderrCapture &&) = delete;
  StderrCapture &operator=(StderrCapture &&) = delete;

  ~StderrCapture() { Restore(); }

  std::string Text() {
    Restore();
    return Slurp(file_);
  }

 private:
  void Restore() {
    if (saved_ >= 0) {
      ::dup2(saved_, STDERR_FILENO);
      ::close(saved_);
      saved_ = -1;
    }
  }

  fs::path file_;
  int saved_;
};

// A client that speaks the protocol by hand, as the library never would.
class Raw {
 public:
  explicit Raw(const Harness &h) {
    for (int tries = 0; tries < 100; ++tries) {
      auto connected = solibre::kit::Connect(h.Socket());
      if (connected.has_value()) {
        fd_ = std::move(*connected);
        return;
      }
      ::usleep(10000);
    }
    CHECK(false);
  }

  [[nodiscard]] bool Send(const ClientMessage &message,
                          std::optional<int> descriptor = std::nullopt) const {
    return solibre::kit::Send(fd_.Get(), Encode(message), descriptor)
        .has_value();
  }

  // Sends `message`, waiting for room while the socket is full: false when
  // the connection is gone or `limit_ms` passes.
  [[nodiscard]] bool SendWaiting(const ClientMessage &message,
                                 double limit_ms = 10000) const {
    const double deadline = NowMs() + limit_ms;
    while (NowMs() < deadline) {
      if (Send(message)) {
        return true;
      }
      if (!StillConnected(fd_.Get(), 50)) {
        return false;
      }
    }
    return false;
  }

  [[nodiscard]] bool SendBytes(const std::vector<std::byte> &bytes) const {
    return solibre::kit::Send(fd_.Get(), bytes, std::nullopt).has_value();
  }

  // The next message within `limit_ms`, or none: nothing came, or the service
  // ended the connection, which `Ended` then says.
  std::optional<ServiceMessage> Next(double limit_ms = 2000) {
    std::optional<ServiceMessage> message;
    PumpUntil(
        limit_ms,
        [&] {
          if (ended_) {
            return true;
          }
          auto got = solibre::kit::Receive(fd_.Get(), 65536);
          if (!got.has_value()) {
            return false;
          }
          if (got->closed) {
            ended_ = true;
            return true;
          }
          auto decoded = DecodeService(got->bytes);
          CHECK(decoded.has_value());
          if (decoded.has_value()) {
            message = std::move(*decoded);
          }
          return true;
        },
        [] {});
    return message;
  }

  // Whether the service ended the connection, within `limit_ms`, with no
  // message first.
  bool EndedWithNoReply(double limit_ms = 2000) {
    const std::optional<ServiceMessage> message = Next(limit_ms);
    return !message.has_value() && ended_;
  }

  [[nodiscard]] bool Ended() const { return ended_; }
  [[nodiscard]] int Fd() const { return fd_.Get(); }

  // A hello as `kApp`, and the version that is welcome.
  bool SayHello(std::uint16_t lowest = 1, std::uint16_t highest = 1) {
    if (!Send(ClientMessage(solibre::config::Hello{
            .lowest = lowest, .highest = highest, .app = kApp}))) {
      return false;
    }
    const auto answer = Next();
    return answer.has_value() && std::holds_alternative<Welcome>(*answer);
  }

  // Opens the settings tree of the fakes as `name`, and gives the handle, or
  // none.
  std::optional<std::uint32_t> OpenConfig(const std::string &name) {
    if (!Send(ClientMessage(solibre::config::Open{
            .scope = WireScope::kEdition,
            .name = name,
            .schema = solibre::config::testing::SettingsTree()}))) {
      return std::nullopt;
    }
    const auto answer = Next();
    if (!answer.has_value() ||
        !std::holds_alternative<solibre::config::Opened>(*answer)) {
      return std::nullopt;
    }
    return std::get<solibre::config::Opened>(*answer).handle;
  }

  // Writes `keys` and gives the reply.
  std::optional<Written> WriteKeys(std::uint32_t handle,
                                   const std::vector<KeyValue> &keys) {
    if (!Send(ClientMessage(
            solibre::config::Write{.handle = handle, .keys = keys}))) {
      return std::nullopt;
    }
    // Another client's change events may come before the reply.
    auto answer = Next();
    while (answer.has_value() && std::holds_alternative<Changed>(*answer)) {
      answer = Next();
    }
    if (!answer.has_value() || !std::holds_alternative<Written>(*answer)) {
      return std::nullopt;
    }
    return std::get<Written>(*answer);
  }

 private:
  solibre::kit::UniqueFd fd_;
  bool ended_ = false;
};

KeyValue NumberKey(std::int64_t number) {
  return KeyValue{.path = "n", .value = Value::Int(number)};
}

// The change events of `raw` that come, until none does within `quiet_ms`; the
// first has `first_ms` to come when it is one the caller is sure of.
std::vector<Changed> ChangesOf(Raw &raw, double quiet_ms, double first_ms = 0) {
  std::vector<Changed> changes;
  double wait = first_ms > 0 ? first_ms : quiet_ms;
  while (true) {
    const auto message = raw.Next(wait);
    wait = quiet_ms;
    if (!message.has_value()) {
      return changes;
    }
    if (std::holds_alternative<Changed>(*message)) {
      changes.push_back(std::get<Changed>(*message));
    }
  }
}

// R18: a refusal the library isn't waiting for stops that Config, with one
// line, and it goes on serving and editing locally.
void TestARefusedReconnectPrintsOneLineAndStopsTheConfig() {
  Harness h("/tmp/solibre-test");
  h.Start();
  Config<SettingsV1> config = OpenOrDie(h, SchemaV1());
  const auto pump = [&] { config.Dispatch(); };
  CHECK(PumpUntil(2000, [&] { return config.Synced(); }, pump));
  CHECK(h.Stop() == 0);
  CHECK(PumpUntil(2000, [&] { return !config.Synced(); }, pump));
  h.Start();
  // The app id's 64 open configs are taken before the Config comes back, so
  // its open is refused `limit`.
  std::vector<Raw> fillers;
  fillers.reserve(4);
  for (int connection = 0; connection < 4; ++connection) {
    fillers.emplace_back(h);
    CHECK(fillers.back().SayHello());
    for (int index = 0; index < 16; ++index) {
      CHECK(fillers.back()
                .OpenConfig("fill" + std::to_string((connection * 16) + index))
                .has_value());
    }
  }
  StderrCapture capture(h.Scratch("stderr"));
  CHECK(PumpUntil(
      10000,
      [&] { return Contains(Slurp(h.Scratch("stderr")), "refused: limit"); },
      pump));
  PumpUntil(300, [] { return false; }, pump);
  const std::string line = capture.Text();
  CHECK(line == "config: org.solibre.config-test settings: refused: limit\n");
  fillers.clear();
  // It stays stopped: its Edit is served and sent nowhere.
  config.Edit([](SettingsV1 &values) { values.count = 9; });
  // Longer than the backoff's cap: a Config that tried again would be
  // connected by now.
  PumpUntil(2600, [] { return false; }, pump);
  CHECK(!config.Synced());
  CHECK(config.Get().count == 9);
  CHECK(h.Stop() == 0);
}

// R18: a `write` the service refuses `limit`, for more than 1000 in a second,
// prints one line and stops the Config, which goes on serving its values.
void TestAWriteRefusedForTheRateLimitPrintsOneLineAndStopsTheConfig() {
  Harness h("/tmp/solibre-test");
  h.Start();
  // A manual-save Config's Save sends at once, with no 50 ms between sends.
  Config<SettingsV1> config = OpenOrDie(h, SchemaV1(), kApp, "settings", false);
  const auto pump = [&] { config.Dispatch(); };
  CHECK(PumpUntil(2000, [&] { return config.Synced(); }, pump));
  StderrCapture capture(h.Scratch("stderr"));
  const auto refused = [&] {
    return Contains(Slurp(h.Scratch("stderr")), "refused: limit");
  };
  constexpr int kMostBatches = 400;
  constexpr int kBatchSaves = 50;
  for (int batch = 0; batch < kMostBatches && !refused(); ++batch) {
    // Replies are read as they come, so none is held long enough to end the
    // connection (R46) before the limit is passed.
    for (int save = 0; save < kBatchSaves; ++save) {
      const int count = ((batch + save) % 9) + 2;
      config.Edit([count](SettingsV1 &values) { values.count = count; });
      config.Save();
      config.Dispatch();
    }
  }
  CHECK(PumpUntil(5000, refused, pump));
  PumpUntil(300, [] { return false; }, pump);
  const std::string line = capture.Text();
  CHECK(line == "config: org.solibre.config-test settings: refused: limit\n");
  // It has stopped: its Edit is served and sent nowhere.
  CHECK(!config.Synced());
  config.Edit([](SettingsV1 &values) { values.count = 99; });
  config.Save();
  PumpUntil(300, [] { return false; }, pump);
  CHECK(config.Get().count == 99);
  CHECK(h.Stop() == 0);
}

// R21: a change is written a second after it, and at once when its config is
// closed, however recently the file was written.
void TestAChangeIsWrittenAfterASecondAndAtOnceOnClose() {
  // `h` is started and stopped in the body, which the const check misses.
  // NOLINTNEXTLINE(misc-const-correctness)
  Harness h("/tmp/solibre-test");
  h.Start();
  const auto schema = SchemaV1();
  // Used through a lambda, which the check doesn't see.
  // NOLINTNEXTLINE(misc-const-correctness)
  Config<SettingsV1> config = OpenOrDie(h, schema);
  const auto pump = [&] { config.Dispatch(); };
  CHECK(FileHolds(h.File(1), "count 1", 3000, pump));
  const double edited = NowMs();
  config.Edit([](SettingsV1 &values) { values.count = 2; });
  const bool early = PumpUntil(
      500, [&] { return Contains(Slurp(h.File(1)), "count 2"); }, pump);
  // A slow turn may pass the second before the look: only a prompt look
  // counts.
  if (early) {
    CHECK(NowMs() - edited > kDebounceMs - kDebounceLeewayMs);
  }
  CHECK(FileHolds(h.File(1), "count 2", 2500, pump));
  CHECK(NowMs() - edited >= kDebounceMs - kDebounceLeewayMs);
  // Just written, and the close still writes the next change at once.
  const double edited_again = NowMs();
  config.Edit([](SettingsV1 &values) { values.count = 3; });
  { const Config<SettingsV1> gone = std::move(config); }
  CHECK(FileHolds(h.File(1), "count 3", 5000));
  // The debounce would write it a second after the Edit, not before.
  CHECK(NowMs() - edited_again < kDebounceMs);
  CHECK(h.Stop() == 0);
}

// R22, R28: an app folder that is a link is moved aside, never followed.
void TestALinkAtTheAppFolderIsNotFollowed() {
  Harness h("/tmp/solibre-test");
  const fs::path target = h.Edition().parent_path() / "target";
  fs::create_directories(target / "1");
  for (const fs::path &folder : {target, target / "1"}) {
    Chown(folder, kServiceUid, kServiceUid);
    Chmod(folder, 0755);
  }
  std::ofstream(target / "1" / "settings.kdl")
      << "config schema=1 {\n    count 55\n}\n";
  Chown(target / "1" / "settings.kdl", kServiceUid, kServiceUid);
  fs::create_symlink(target, h.AppDir());
  Chown(h.AppDir(), kServiceUid, kServiceUid);
  h.Start();
  const Config<SettingsV1> config = OpenOrDie(h, SchemaV1());
  CHECK(config.Get().count == 1);
  CHECK(!fs::is_symlink(h.AppDir()));
  CHECK(fs::is_directory(h.AppDir()));
  CHECK(CountStarting(h.Edition(), std::string(kApp) + ".broken-") == 1);
  CHECK(Slurp(target / "1" / "settings.kdl") ==
        "config schema=1 {\n    count 55\n}\n");
  CHECK(CountStarting(target / "1", "settings.kdl.") == 0);
  CHECK(h.Stop() == 0);
}

// R23, R29: nodes the schema doesn't have, and the earlier of several nodes of
// a name, are ignored when read and are still in the file after a write.
void TestUnknownNodesAreIgnoredWhenReadAndKeptWhenWritten() {
  Harness h("/tmp/solibre-test");
  PrepareFile(h, 1,
              "config schema=1 {\n    count 3\n    count 4\n    mystery 9\n"
              "    other {\n        x 1\n    }\n    group {\n"
              "        zoom 2.0\n        wild \"q\"\n    }\n}\n");
  h.Start();
  Config<SettingsV1> config = OpenOrDie(h, SchemaV1());
  CHECK(config.Get().count == 4);
  CHECK(config.Get().group.zoom == 2.0);
  config.Edit([](SettingsV1 &values) { values.title = "kept"; });
  CHECK(
      FileHolds(h.File(1), "title \"kept\"", 3000, [&] { config.Dispatch(); }));
  const std::string text = Slurp(h.File(1));
  CHECK(Contains(text, "mystery 9"));
  CHECK(Contains(text, "other {"));
  CHECK(Contains(text, "wild \"q\""));
  CHECK(Contains(text, "count 3"));
  CHECK(Contains(text, "count 4"));
  CHECK(h.Stop() == 0);
}

// R31: a hand edit made as a write falls due is read in, and the client's
// keys are written over it, so neither is lost.
void TestAHandEditBesideAPendingWriteKeepsBothChanges() {
  Harness h("/tmp/solibre-test");
  h.Start();
  Config<SettingsV1> config = OpenOrDie(h, SchemaV1());
  const auto pump = [&] { config.Dispatch(); };
  CHECK(FileHolds(h.File(1), "count 1", 3000, pump));
  // Let the service finish with its own write, folder sync included.
  PumpUntil(300, [] { return false; }, pump);
  config.Edit([](SettingsV1 &values) { values.count = 7; });
  CHECK(PumpUntil(2000, [&] { return config.Synced(); }, pump));
  // The service is held past the debounce, so its write is overdue when it
  // runs again, while the reload of the hand edit is not due for 200 ms: the
  // write meets the changed file first, as R31 says.
  CHECK(::kill(h.Pid(), SIGSTOP) == 0);
  ::usleep(kPastDebounceUs);
  std::string text = Slurp(h.File(1));
  // The write was still pending when the service was held.
  CHECK(!Contains(text, "count 7"));
  const std::size_t at = text.find("title \"probe\"");
  CHECK(at != std::string::npos);
  text.replace(at, 13, "title \"hand\"");
  { std::ofstream(h.File(1), std::ios::trunc) << text; }
  CHECK(::kill(h.Pid(), SIGCONT) == 0);
  CHECK(PumpUntil(
      4000,
      [&] {
        const std::string now = Slurp(h.File(1));
        return Contains(now, "count 7") && Contains(now, "title \"hand\"") &&
               config.Get().title == "hand";
      },
      pump));
  CHECK(config.Get().count == 7);
  PumpUntil(300, [] { return false; }, pump);
  CHECK(Contains(Slurp(h.File(1)), "title \"hand\""));
  CHECK(h.Stop() == 0);
}

// A schema of version 3 with steps from 1 and from 2.
Schema<SettingsV2> SchemaStepped() {
  auto builder = Schema<SettingsV2>::Builder(3);
  AddSettingsV2Keys(builder)
      .MigrateFrom(1, {Rename("tool", "group/tool")})
      .MigrateFrom(2, {Convert("count", Conversion::kStringToInt),
                       Convert("title", Conversion::kToString)});
  auto built = builder.Build();
  CHECK(built.has_value());
  return *built;
}

// R34, R35, R36: the steps run from the stored version upwards, a failed
// operation leaves its key to its default and is logged, and what the schema
// doesn't have stays; with no step for the stored version it starts from the
// defaults and logs that.
void TestMigrationStepsRunFromTheStoredVersionAndFailuresAreLogged() {
  Harness h("/tmp/solibre-test");
  PrepareFile(h, 1,
              "config schema=1 flag=\"keep\" {\n    count \"lots\"\n"
              "    tool \"pen\"\n    title 5\n    mystery 7\n}\n"
              "other 1\n");
  h.Start();
  {
    Config<SettingsV2> config = OpenOrDie(h, SchemaStepped());
    // R34: both steps ran; R35: the failed Convert left count to its default
    // and the other operations still ran.
    CHECK(config.Get().count == 1);
    CHECK(config.Get().title == "5");
    CHECK(config.Get().group.tool == Tool::kPen);
    CHECK(FileHolds(h.File(3), "mystery 7", 3000, [&] { config.Dispatch(); }));
  }
  // R36: the node, the config node's property and the other top-level node
  // are kept.
  const std::string text = Slurp(h.File(3));
  CHECK(Contains(text, "flag=\"keep\""));
  CHECK(Contains(text, "other 1"));
  CHECK(Contains(h.Log(), "migrated from version 1"));
  CHECK(Contains(h.Log(), "migration from version 1: Convert failed at count"));
  // R34: no step for version 1 in a schema of version 3 without any.
  PrepareFile(h, 1, "config schema=1 {\n    count 4\n}\n", "bare");
  {
    const Config<SettingsV2> bare =
        OpenOrDie(h, SchemaV2(3, false), kApp, "bare");
    CHECK(bare.Get().count == 1);
  }
  CHECK(Contains(h.Log(), "no migration from version 1; using the defaults"));
  CHECK(h.Stop() == 0);
}

// R44: the service answers the highest version both speak, or refuses.
void TestTheServiceAnswersTheHighestSharedVersionOrRefuses() {
  Harness h("/tmp/solibre-test");
  h.Start();
  Raw wide(h);
  CHECK(wide.Send(ClientMessage(
      solibre::config::Hello{.lowest = 1, .highest = 5, .app = kApp})));
  const auto welcome = wide.Next();
  CHECK(welcome.has_value());
  if (welcome.has_value() && std::holds_alternative<Welcome>(*welcome)) {
    CHECK(std::get<Welcome>(*welcome).version == 1);
  } else {
    CHECK(false);
  }
  Raw future(h);
  CHECK(future.Send(ClientMessage(
      solibre::config::Hello{.lowest = 2, .highest = 3, .app = kApp})));
  const auto refused = future.Next();
  CHECK(refused.has_value());
  if (refused.has_value() && std::holds_alternative<Refused>(*refused)) {
    CHECK(std::get<Refused>(*refused).refusal ==
          WireRefusal::kUnsupportedVersion);
  } else {
    CHECK(false);
  }
  CHECK(future.EndedWithNoReply());
  CHECK(h.Stop() == 0);
}

// R45: each kind of message the service can't accept ends the connection with
// no reply, and logs it.
void TestWhatTheServiceCannotAcceptEndsTheConnectionWithNoReply() {
  Harness h("/tmp/solibre-test");
  h.Start();
  // A message before hello.
  {
    Raw raw(h);
    CHECK(raw.Send(ClientMessage(solibre::config::Open{
        .scope = WireScope::kEdition,
        .name = "settings",
        .schema = solibre::config::testing::SettingsTree()})));
    CHECK(raw.EndedWithNoReply());
  }
  // A second hello.
  {
    Raw raw(h);
    CHECK(raw.SayHello());
    CHECK(raw.Send(ClientMessage(
        solibre::config::Hello{.lowest = 1, .highest = 1, .app = kApp})));
    CHECK(raw.EndedWithNoReply());
  }
  // A handle the connection doesn't hold.
  {
    Raw raw(h);
    CHECK(raw.SayHello());
    CHECK(raw.Send(ClientMessage(
        solibre::config::Write{.handle = 99, .keys = {NumberKey(3)}})));
    CHECK(raw.EndedWithNoReply());
  }
  // Bytes that are no message.
  {
    Raw raw(h);
    CHECK(raw.SayHello());
    CHECK(raw.SendBytes({std::byte{0xff}, std::byte{0xff}, std::byte{0x01}}));
    CHECK(raw.EndedWithNoReply());
  }
  // A write naming a key path the schema lacks (R39).
  {
    Raw raw(h);
    CHECK(raw.SayHello());
    const auto handle = raw.OpenConfig("settings");
    CHECK(handle.has_value());
    CHECK(raw.Send(ClientMessage(solibre::config::Write{
        .handle = handle.value_or(0),
        .keys = {KeyValue{.path = "nokey", .value = Value::Int(1)}}})));
    CHECK(raw.EndedWithNoReply());
  }
  // A message that carries a descriptor.
  {
    Raw raw(h);
    CHECK(raw.SayHello());
    // open is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    const solibre::kit::UniqueFd null(::open("/dev/null", O_RDONLY));
    CHECK(raw.Send(ClientMessage(solibre::config::Open{
                       .scope = WireScope::kEdition,
                       .name = "settings",
                       .schema = solibre::config::testing::SettingsTree()}),
                   null.Get()));
    CHECK(raw.EndedWithNoReply());
  }
  // Each ended for its own reason.
  for (const char *reason : {"a message before hello", "a second hello",
                             "a handle the connection doesn't hold",
                             "a write naming a key path its schema lacks",
                             "a message carrying descriptors"}) {
    CHECK(PumpUntil(5000, [&] { return Contains(h.Log(), reason); }, [] {}));
  }
  CHECK(PumpUntil(
      5000, [&] { return CountOf(h.Log(), "ended the connection") >= 6; },
      [] {}));
  CHECK(h.Stop() == 0);
}

// R37, R39: writes apply in order, a key named twice counts once with its last
// value, other clients get one event for each write that changed, and a key
// the service rejects is named once with the value it holds.
void TestSeveralClientsWritesApplyInOrderAndEachOtherClientHearsOnce() {
  Harness h("/tmp/solibre-test");
  h.Start();
  Raw a(h);
  Raw b(h);
  CHECK(a.SayHello());
  CHECK(b.SayHello());
  const auto ha = a.OpenConfig("settings");
  const auto hb = b.OpenConfig("settings");
  CHECK(ha.has_value());
  CHECK(hb.has_value());
  if (!ha.has_value() || !hb.has_value()) {
    return;
  }
  const auto first = a.WriteKeys(*ha, {NumberKey(3)});
  if (first.has_value()) {
    CHECK(first->rejected.empty());
  } else {
    CHECK(false);
  }
  const auto heard = ChangesOf(b, 200, 5000);
  CHECK(heard.size() == 1);
  if (heard.size() == 1) {
    CHECK(heard.front().changed == std::vector{NumberKey(3)});
  }
  // One key twice: it counts once, with the last value.
  const auto twice = a.WriteKeys(*ha, {NumberKey(4), NumberKey(5)});
  if (twice.has_value()) {
    CHECK(twice->rejected.empty());
  } else {
    CHECK(false);
  }
  const auto twice_heard = ChangesOf(b, 200, 5000);
  CHECK(twice_heard.size() == 1);
  if (twice_heard.size() == 1) {
    CHECK(twice_heard.front().changed == std::vector{NumberKey(5)});
  }
  // A value the service rejects twice is named once, with the value it holds,
  // and no one hears of it.
  const auto rejected = a.WriteKeys(*ha, {NumberKey(50), NumberKey(60)});
  CHECK(rejected.has_value());
  if (rejected.has_value()) {
    CHECK(rejected->rejected == std::vector{NumberKey(5)});
  }
  CHECK(ChangesOf(b, 150).empty());
  // The last write of a key wins.
  CHECK(b.WriteKeys(*hb, {NumberKey(7)}).has_value());
  CHECK(a.WriteKeys(*ha, {NumberKey(8)}).has_value());
  Raw c(h);
  CHECK(c.SayHello());
  CHECK(c.Send(ClientMessage(solibre::config::Open{
      .scope = WireScope::kEdition,
      .name = "settings",
      .schema = solibre::config::testing::SettingsTree()})));
  const auto opened = c.Next();
  if (opened.has_value() &&
      std::holds_alternative<solibre::config::Opened>(*opened)) {
    const auto &values = std::get<solibre::config::Opened>(*opened).values;
    const KeyId at = KeyIndex(solibre::config::testing::SettingsTree(), "n");
    CHECK(values.size() > at);
    if (values.size() > at) {
      CHECK(values[at] == Value::Int(8));
    }
  } else {
    CHECK(false);
  }
  CHECK(h.Stop() == 0);
}

// The default size of a socket's send buffer, in bytes.
std::size_t SendBufferBytes() {
  std::size_t bytes = 0;
  std::ifstream("/proc/sys/net/core/wmem_default") >> bytes;
  return bytes;
}

// R46: a connection that never reads is ended once more than 64 replies are
// held, the service answering the others meanwhile; change events merge and
// never end one.
void TestAClientThatNeverReadsIsEndedAndItsChangeEventsMerge() {
  Harness h("/tmp/solibre-test");
  h.Start();
  {
    Raw deaf(h);
    CHECK(deaf.SayHello());
    const auto handle = deaf.OpenConfig("deaf");
    CHECK(handle.has_value());
    // Replies pile up unread, past what the socket holds and then 64 more.
    for (int index = 0; index < 5000; ++index) {
      if (!deaf.SendWaiting(ClientMessage(
              solibre::config::Write{.handle = handle.value_or(0),
                                     .keys = {NumberKey((index % 9) + 1)}}))) {
        break;
      }
    }
    // The service is not stalled by it.
    const Config<SettingsV1> alive = OpenOrDie(h, SchemaV1());
    CHECK(alive.Synced());
    bool ended = false;
    for (int turn = 0; turn < 5000 && !ended; ++turn) {
      auto got = solibre::kit::Receive(deaf.Fd(), 65536);
      ended = got.has_value() && got->closed;
      if (!got.has_value()) {
        ::usleep(2000);
      }
    }
    CHECK(ended);
  }
  CHECK(PumpUntil(
      2000, [&] { return Contains(h.Log(), "ended the connection"); }, [] {}));
  // Change events: the reader's never end it, however many come.
  Raw idle(h);
  Raw writer(h);
  CHECK(idle.SayHello());
  CHECK(writer.SayHello());
  const auto hi = idle.OpenConfig("merge");
  const auto hw = writer.OpenConfig("merge");
  CHECK(hi.has_value());
  CHECK(hw.has_value());
  if (!hi.has_value() || !hw.has_value()) {
    return;
  }
  // More change events than the service's send buffer can take (each takes
  // well over 512 bytes of it), so some are held.
  const int writes = static_cast<int>(SendBufferBytes() / 512) + 100;
  const std::uint32_t writer_handle = *hw;
  for (int index = 0; index < writes; ++index) {
    // The last value is one no earlier write has.
    CHECK(
        writer
            .WriteKeys(writer_handle,
                       {NumberKey(index == writes - 1 ? 10 : (index % 9) + 1)})
            .has_value());
  }
  // Until the last write's value is heard, then what is left.
  std::vector<Changed> changes;
  const std::vector<KeyValue> last{NumberKey(10)};
  for (const double deadline = NowMs() + 10000;
       NowMs() < deadline &&
       (changes.empty() || changes.back().changed != last);) {
    std::ranges::move(ChangesOf(idle, 300, 2000), std::back_inserter(changes));
  }
  CHECK(!idle.Ended());
  CHECK(!changes.empty());
  CHECK(changes.size() < static_cast<std::size_t>(writes));
  // What is held is merged, so the last event carries the last value.
  if (!changes.empty()) {
    CHECK(changes.back().changed == last);
  }
  CHECK(h.Stop() == 0);
}

// R12, R21: a client that has sent its last write and its close, and shut its
// reading side, has the write kept though the service's next send to it fails:
// the service goes on reading what is left of the connection.
void TestAClosingClientsLastWriteIsKeptWhenTheServiceSendsToItFirst() {
  // The check macros hide the calls that change these from the const check.
  // NOLINTBEGIN(misc-const-correctness)
  Harness h("/tmp/solibre-test");
  h.Start();
  Raw closing(h);
  Raw other(h);
  // NOLINTEND(misc-const-correctness)
  CHECK(closing.SayHello());
  CHECK(other.SayHello());
  const auto mine = closing.OpenConfig("settings");
  const auto theirs = other.OpenConfig("settings");
  CHECK(mine.has_value());
  CHECK(theirs.has_value());
  if (!mine.has_value() || !theirs.has_value()) {
    return;
  }
  // The service is held while both write, the other one first, so the change
  // event for the closing client is sent before its own write is read.
  CHECK(::kill(h.Pid(), SIGSTOP) == 0);
  CHECK(other.Send(ClientMessage(
      solibre::config::Write{.handle = *theirs, .keys = {NumberKey(3)}})));
  CHECK(::shutdown(closing.Fd(), SHUT_RD) == 0);
  CHECK(closing.Send(ClientMessage(
      solibre::config::Write{.handle = *mine, .keys = {NumberKey(4)}})));
  CHECK(closing.Send(ClientMessage(solibre::config::Close{.handle = *mine})));
  CHECK(::kill(h.Pid(), SIGCONT) == 0);
  CHECK(FileHolds(h.File(2), "n 4", 5000));
  CHECK(h.Stop() == 0);
}

// R41: a file that can't be read is served as the defaults with the clients'
// writes, nothing is written over it, and once it reads the writes are merged
// and the keys that differ are heard.
void TestAFileThatCantBeReadIsNotWrittenOverAndIsMergedOnceItReads() {
  Harness h("/tmp/solibre-test");
  h.Start();
  const auto schema = SchemaV1();
  {
    Config<SettingsV1> first = OpenOrDie(h, schema);
    first.Edit([](SettingsV1 &values) { values.count = 5; });
    CHECK(FileHolds(h.File(1), "count 5", 5000, [&] { first.Dispatch(); }));
  }
  // The stored file also holds a title the defaults lack.
  std::string text = Slurp(h.File(1));
  const std::size_t at = text.find("title \"probe\"");
  CHECK(at != std::string::npos);
  text.replace(at, 13, "title \"stored\"");
  { std::ofstream(h.File(1), std::ios::trunc) << text; }
  h.FailReads(true);
  Config<SettingsV1> config = OpenOrDie(h, schema);
  EventLog heard;
  heard.Listen(config);
  const auto pump = [&] { config.Dispatch(); };
  CHECK(config.Get().count == 1);
  CHECK(config.Get().title == "probe");
  config.Edit([](SettingsV1 &values) { values.count = 9; });
  CHECK(PumpUntil(3000, [&] { return config.Synced(); }, pump));
  CHECK(PumpUntil(
      5000, [&] { return Contains(h.Log(), "Input/output error"); }, pump));
  // The third failed read, about 3 s after the open, is past the debounce, so
  // the write has fallen due and the file is still as it was.
  CHECK(PumpUntil(
      8000, [&] { return Contains(h.Log(), "retrying in 4 s"); }, pump));
  CHECK(Contains(Slurp(h.File(1)), "count 5"));
  CHECK(!Contains(Slurp(h.File(1)), "count 9"));
  CHECK(config.Get().title == "probe");
  h.FailReads(false);
  CHECK(PumpUntil(15000, [&] { return config.Get().title == "stored"; }, pump));
  CHECK(PumpUntil(
      5000, [&] { return Contains(Slurp(h.File(1)), "count 9"); }, pump));
  CHECK(Contains(Slurp(h.File(1)), "title \"stored\""));
  CHECK(config.Get().count == 9);
  CHECK(heard.events == std::vector<std::vector<std::string>>{{"title"}});
  CHECK(h.Stop() == 0);
}

// Collects the probe's lines.
class RecordedOutput final : public probe::Output {
 public:
  void Line(const std::string &text) override { lines.push_back(text); }

  [[nodiscard]] bool Has(const std::string &line) const {
    return std::ranges::find(lines, line) != lines.end();
  }

  // The lines are the tests' to read.
  // NOLINTNEXTLINE(misc-non-private-member-variables-in-classes)
  std::vector<std::string> lines;
};

// Runs the probe with `args` against the service of `h`.
int RunProbeOn(const Harness &h, const std::vector<std::string_view> &args,
               RecordedOutput &output) {
  probe::LibraryOpener opener(h.Socket());
  return probe::RunProbe(args, opener, output);
}

// R60: show, set and watch, against the service.
void TestTheProbeShowsSetsAndWatches() {
  Harness h("/tmp/solibre-test");
  h.Start();
  RecordedOutput shown;
  CHECK(RunProbeOn(h, {"show", "1"}, shown) == 0);
  CHECK(shown.Has("count 1"));
  CHECK(shown.Has("title \"probe\""));
  CHECK(shown.Has("tool \"brush\""));
  CHECK(shown.Has("view/zoom 1.0"));
  RecordedOutput set;
  CHECK(RunProbeOn(h, {"set", "1", "count=7", "title=\"x\""}, set) == 0);
  CHECK(set.lines.empty());
  RecordedOutput again;
  CHECK(RunProbeOn(h, {"show", "1"}, again) == 0);
  CHECK(again.Has("count 7"));
  RecordedOutput bad;
  // A value of the type that fails the key's range is rejected, not a usage
  // error: the line names the key and the value stays.
  CHECK(RunProbeOn(h, {"set", "1", "count=700"}, bad) == 0);
  CHECK(bad.Has("rejected count"));
  // R39: the service's value stays.
  RecordedOutput kept;
  CHECK(RunProbeOn(h, {"show", "1"}, kept) == 0);
  CHECK(kept.Has("count 7"));
  RecordedOutput not_a_number;
  CHECK(RunProbeOn(h, {"set", "1", "count=\"seven\""}, not_a_number) == 2);
  // A watch ends at its first change event: a second client makes one.
  const pid_t editor = ::fork();
  if (editor == 0) {
    ::usleep(700000);
    RecordedOutput quiet;
    ::_exit(RunProbeOn(h, {"set", "1", "count=9"}, quiet));
  }
  RecordedOutput watched;
  CHECK(RunProbeOn(h, {"watch", "1", "10"}, watched) == 0);
  int status = 0;
  ::waitpid(editor, &status, 0);
  CHECK(ExitedWith(status, 0));
  CHECK(watched.Has("watching"));
  CHECK(watched.Has("changed count"));
  CHECK(watched.Has("count 9"));
  // Nothing changes: the watch runs out (exit 1).
  RecordedOutput idle;
  CHECK(RunProbeOn(h, {"watch", "1", "1"}, idle) == 1);
  CHECK(h.Stop() == 0);
}

// R60: with nobody listening, Open fails and the probe says so.
void TestTheProbeSaysWhenNoServiceAnswers() {
  const Harness h("/tmp/solibre-test");
  RecordedOutput output;
  CHECK(RunProbeOn(h, {"show", "1"}, output) == 3);
  CHECK(output.Has("config-probe: no service"));
}

}  // namespace
// NOLINTEND(readability-function-cognitive-complexity)
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char *const *argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  static_cast<void>(argc);
  static_cast<void>(argv);
  const std::vector<std::pair<const char *, void (*)()>> cases = {
      {"TestAFreshConfigGetsDefaultsAndAFile",
       TestAFreshConfigGetsDefaultsAndAFile},
      {"TestAValueSurvivesARestartAndAnotherClientSeesTheEdit",
       TestAValueSurvivesARestartAndAnotherClientSeesTheEdit},
      {"TestSigtermThenSighupWritesEverythingAndExitsCleanly",
       TestSigtermThenSighupWritesEverythingAndExitsCleanly},
      {"TestAStaleSocketOrAFolderAtItsPathIsCleared",
       TestAStaleSocketOrAFolderAtItsPathIsCleared},
      {"TestAHandEditMakesAChangeEventAndIsRepaired",
       TestAHandEditMakesAChangeEventAndIsRepaired},
      {"TestAVersionTwoConfigMigratesFromVersionOneNotFromVersionThree",
       TestAVersionTwoConfigMigratesFromVersionOneNotFromVersionThree},
      {"TestAMissingServiceGivesDefaultsAndAReconnect",
       TestAMissingServiceGivesDefaultsAndAReconnect},
      {"TestAnUnsavedEditIsNotOverwrittenByAnotherClient",
       TestAnUnsavedEditIsNotOverwrittenByAnotherClient},
      {"TestAClientInConflictKeepsToItsOwnValues",
       TestAClientInConflictKeepsToItsOwnValues},
      {"TestEachUidMayUseOnlyTheAppIdsAccessGivesIt",
       TestEachUidMayUseOnlyTheAppIdsAccessGivesIt},
      {"TestAReservedAppFolderAnotherUidOwnsIsLeftAlone",
       TestAReservedAppFolderAnotherUidOwnsIsLeftAlone},
      {"TestAFailingRootKeepsTheValuesAndWritesThemWhenItIsBack",
       TestAFailingRootKeepsTheValuesAndWritesThemWhenItIsBack},
      {"TestThe129thConnectionIsClosedAtOnce",
       TestThe129thConnectionIsClosedAtOnce},
      {"TestSigtermWith64ConfigsUnwrittenExitsWithinTwoSeconds",
       TestSigtermWith64ConfigsUnwrittenExitsWithinTwoSeconds},
      {"TestTheProbeShowsSetsAndWatches", TestTheProbeShowsSetsAndWatches},
      {"TestTheProbeSaysWhenNoServiceAnswers",
       TestTheProbeSaysWhenNoServiceAnswers},
      {"TestAConnectionWithNoHelloIsEnded", TestAConnectionWithNoHelloIsEnded},
      {"TestAFileThatIsNotKdlIsMovedAsideAndRebuilt",
       TestAFileThatIsNotKdlIsMovedAsideAndRebuilt},
      {"TestAMissingKeyIsAddedAndAnInvalidValueIsKept",
       TestAMissingKeyIsAddedAndAnInvalidValueIsKept},
      {"TestALinkAtTheConfigFileIsMovedAsideAndRebuilt",
       TestALinkAtTheConfigFileIsMovedAsideAndRebuilt},
      {"TestALeftoverStagingFolderIsRemovedWhenTheConfigIsOpened",
       TestALeftoverStagingFolderIsRemovedWhenTheConfigIsOpened},
      {"TestEditsAreMergedSavedResetAndHeardByTheOthers",
       TestEditsAreMergedSavedResetAndHeardByTheOthers},
      {"TestAConfigPastTheUnsentLimitDropsItsConnectionAndSendsItsEditsAgain",
       TestAConfigPastTheUnsentLimitDropsItsConnectionAndSendsItsEditsAgain},
      {"TestAnEditPastTheValuesLimitAppliesNoneOfItsKeys",
       TestAnEditPastTheValuesLimitAppliesNoneOfItsKeys},
      {"TestAConfigReconnectsWhenTheServiceRestartsAndKeepsItsEdits",
       TestAConfigReconnectsWhenTheServiceRestartsAndKeepsItsEdits},
      {"TestARefusedReconnectPrintsOneLineAndStopsTheConfig",
       TestARefusedReconnectPrintsOneLineAndStopsTheConfig},
      {"TestAWriteRefusedForTheRateLimitPrintsOneLineAndStopsTheConfig",
       TestAWriteRefusedForTheRateLimitPrintsOneLineAndStopsTheConfig},
      {"TestAChangeIsWrittenAfterASecondAndAtOnceOnClose",
       TestAChangeIsWrittenAfterASecondAndAtOnceOnClose},
      {"TestALinkAtTheAppFolderIsNotFollowed",
       TestALinkAtTheAppFolderIsNotFollowed},
      {"TestUnknownNodesAreIgnoredWhenReadAndKeptWhenWritten",
       TestUnknownNodesAreIgnoredWhenReadAndKeptWhenWritten},
      {"TestAHandEditBesideAPendingWriteKeepsBothChanges",
       TestAHandEditBesideAPendingWriteKeepsBothChanges},
      {"TestMigrationStepsRunFromTheStoredVersionAndFailuresAreLogged",
       TestMigrationStepsRunFromTheStoredVersionAndFailuresAreLogged},
      {"TestTheServiceAnswersTheHighestSharedVersionOrRefuses",
       TestTheServiceAnswersTheHighestSharedVersionOrRefuses},
      {"TestWhatTheServiceCannotAcceptEndsTheConnectionWithNoReply",
       TestWhatTheServiceCannotAcceptEndsTheConnectionWithNoReply},
      {"TestSeveralClientsWritesApplyInOrderAndEachOtherClientHearsOnce",
       TestSeveralClientsWritesApplyInOrderAndEachOtherClientHearsOnce},
      {"TestAClientThatNeverReadsIsEndedAndItsChangeEventsMerge",
       TestAClientThatNeverReadsIsEndedAndItsChangeEventsMerge},
      {"TestAClosingClientsLastWriteIsKeptWhenTheServiceSendsToItFirst",
       TestAClosingClientsLastWriteIsKeptWhenTheServiceSendsToItFirst},
      {"TestAFileThatCantBeReadIsNotWrittenOverAndIsMergedOnceItReads",
       TestAFileThatCantBeReadIsNotWrittenOverAndIsMergedOnceItReads},
  };
  for (const auto &[name, run] : cases) {
    std::puts(name);
    run();
  }
  return check_status();
}
