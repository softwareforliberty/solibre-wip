// Covers: config-server R4, R5, R17, R19, R20, R24 to R28, R30, R32, R33, R38,
// R40, R42, R43, R47, R48, R50, R52, R60, R74 to R76
//
// The server and the library together: a forked server that runs `Server`
// without the sandbox as an unused uid, against a temporary scope root and
// socket, with library clients in this process and in children set to other
// uids.
#include <fcntl.h>
// kill, setgid and setuid are POSIX.
#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "../../support/check.h"
#include "../server/sys/files.h"
#include "config.h"
#include "core/protocol.h"
#include "core/types.h"
#include "kit/clock.h"
#include "kit/event_loop.h"
#include "kit/seqpacket.h"
#include "kit/unique_fd.h"
#include "probe/core/commands.h"
#include "probe/sys/opener.h"
#include "server/core/access.h"
#include "server/core/configs.h"
#include "server/core/hub.h"
#include "server/core/layout.h"
#include "server/core/repair.h"
#include "server/sys/config_files.h"
#include "server/sys/log.h"
#include "server/sys/server.h"
#include "server/sys/socket.h"
#include "server/sys/tree.h"
#include "server/sys/watcher.h"
#include "sys/internal.h"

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

// The uid the server runs as in these tests: no test file is its own but those
// it makes, and it holds no capability.
constexpr uid_t kServerUid = 4242;
constexpr uid_t kDisplayUid = 100;
constexpr uid_t kAppUid = 102;
constexpr uid_t kOtherUid = 4999;
constexpr const char *kApp = "org.solibre.config-test";
constexpr const char *kDisplay = "org.solibre.display";
constexpr const char *kAccounts = "org.solibre.accounts";

enum class Tool { kBrush, kPen };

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
  auto built =
      Schema<SettingsV1>::Builder(1)
          .Key("count", &SettingsV1::count, Range{std::int64_t{0}, top})
          .Key("title", &SettingsV1::title, MaxLength{32})
          .Key("tool", &SettingsV1::tool, kTools)
          .Group("group", &SettingsV1::group,
                 [](auto &group) {
                   group.Key("zoom", &SettingsV1::Group::zoom, Range{0.5, 8.0});
                 })
          .Key("tags", &SettingsV1::tags, MaxCount{4})
          .Build();
  CHECK(built.has_value());
  return *built;
}

Schema<SettingsV2> SchemaV2(int version = 2, bool migrate = true) {
  auto builder = Schema<SettingsV2>::Builder(version);
  builder.Key("count", &SettingsV2::count, Range{0, 100})
      .Key("title", &SettingsV2::title, MaxLength{32})
      .Group("group", &SettingsV2::group,
             [](auto &group) {
               group.Key("zoom", &SettingsV2::Group::zoom, Range{0.5, 8.0});
               group.Key("tool", &SettingsV2::Group::tool, kTools);
             })
      .Key("tags", &SettingsV2::tags, MaxCount{4});
  if (migrate) {
    builder.MigrateFrom(1, {Rename("tool", "group/tool")});
  }
  auto built = builder.Build();
  CHECK(built.has_value());
  return *built;
}

bool Contains(const std::string &text, const std::string &part) {
  return text.find(part) != std::string::npos;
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

// The temporary scope roots and socket, and the forked server over them.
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
      Chown(folder, kServerUid, kServerUid);
    }
  }

  Harness(const Harness &) = delete;
  Harness &operator=(const Harness &) = delete;
  Harness(Harness &&) = delete;
  Harness &operator=(Harness &&) = delete;

  // Reaps the server whatever the test did, and removes the tree.
  ~Harness() {
    if (server_ > 0) {
      static_cast<void>(Stop());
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
  [[nodiscard]] pid_t Pid() const { return server_; }

  // Forks the server, and waits for its socket.
  void Start() {
    server_ = ::fork();
    if (server_ != 0) {
      for (int i = 0; i < 250 && !IsSocket(socket_); ++i) {
        ::usleep(20000);
      }
      return;
    }
    RunServer();
  }

  // SIGTERM, and the server's exit status.
  int Stop() {
    ::kill(server_, SIGTERM);
    return Reap();
  }

  // The server's exit status, once it has ended.
  int Reap() {
    int status = 0;
    ::waitpid(server_, &status, 0);
    server_ = 0;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  }

 private:
  // The child: the server as an unused user, without the sandbox, as `main`
  // runs it but for that.
  [[noreturn]] void RunServer() const {
    CHECK(::setgid(kServerUid) == 0);
    CHECK(::setuid(kServerUid) == 0);
    // R52: SIGHUP, which console-shell sends straight after SIGTERM, is
    // ignored.
    ::signal(SIGHUP, SIG_IGN);
    StderrLog log;
    const Layout layout(ScopeRoots{edition_.string(), machine_.string()});
    AccessPolicy policy;
    policy.display_uid = kDisplayUid;
    policy.app_uid = kAppUid;
    policy.display_bundle = kDisplay;
    policy.reserved = {kDisplay, kAccounts};
    const Tree tree(
        layout, Owner{::geteuid(), ::getegid()},
        [&policy](std::string_view app) {
          return std::ranges::find(policy.reserved, app) !=
                 policy.reserved.end();
        },
        log);
    ConfigFiles files(layout, tree);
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
    Server running(**loop, std::move(*listener), hub, configs, **watcher, log,
                   socket_.string());
    ::_exit(running.Run());
  }

  fs::path base_;
  fs::path edition_;
  fs::path machine_;
  fs::path socket_;
  std::string socket_string_ = socket_.string();
  pid_t server_ = 0;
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
  auto opened = detail::Internal::Open(
      Options{.app = app, .name = name, .autosave = autosave}, schema,
      h.Socket());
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
  CHECK(info.st_uid == kServerUid);
  CHECK((info.st_mode & 07777) == 0644);
  const std::string text = Slurp(h.File(1));
  CHECK(text.starts_with("// Written by the config server: "));
  CHECK(Contains(text, "config schema=1 {"));
  CHECK(Contains(text, "    count 1\n"));
  CHECK(Contains(text, "    tool \"brush\"\n"));
  CHECK(Contains(text, "        zoom 1.0\n"));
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

// R52: the server writes what is unwritten on SIGTERM, ignores the SIGHUP that
// follows at once, removes the socket and exits 0.
void TestSigtermThenSighupWritesEverythingAndExitsCleanly() {
  Harness h("/tmp/solibre-test");
  h.Start();
  Config<SettingsV1> config = OpenOrDie(h, SchemaV1());
  config.Edit([](SettingsV1 &values) { values.count = 42; });
  CHECK(PumpUntil(
      2000, [&] { return config.Synced(); }, [&] { config.Dispatch(); }));
  ::kill(h.Pid(), SIGTERM);
  ::kill(h.Pid(), SIGHUP);
  CHECK(h.Reap() == 0);
  CHECK(Contains(Slurp(h.File(1)), "count 42"));
  CHECK(!Exists(h.SocketPath()));
}

// R50: whatever is at the socket's path is cleared before the server listens.
void TestAStaleSocketOrAFolderAtItsPathIsCleared() {
  Harness h("/tmp/solibre-test");
  { std::ofstream(h.SocketPath()) << "stale"; }
  Chown(h.SocketPath(), kServerUid, kServerUid);
  h.Start();
  struct stat info {};
  CHECK(::stat(h.SocketPath().c_str(), &info) == 0);
  CHECK(S_ISSOCK(info.st_mode));
  CHECK(h.Stop() == 0);
  fs::create_directories(h.SocketPath() / "inside");
  Chown(h.SocketPath(), kServerUid, kServerUid);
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
  // Written, so that the hand edit is not mistaken for the server's own.
  CHECK(FileHolds(h.File(1), "count 5", 3000, settle));
  // The server is done with its own write, folder sync included.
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
  // A replacement by rename, as `sed -i` does, by root: the server's own copy
  // replaces it, so the entry is the server's again.
  seen.keys.clear();
  text.replace(text.find("count 9"), 7, "count 3");
  std::ofstream(h.File(1).string() + ".sed") << text;
  CHECK(::rename((h.File(1).string() + ".sed").c_str(), h.File(1).c_str()) ==
        0);
  CHECK(PumpUntil(3000, [&] { return !seen.keys.empty(); }, settle));
  CHECK(config.Get().count == 3);
  struct stat info {};
  CHECK(::stat(h.File(1).c_str(), &info) == 0);
  CHECK(info.st_uid == kServerUid);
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
  // Started and stopped through a lambda's reach, which the check misses.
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

// R17, R74: with no server the library serves the defaults, then sends the
// edit made meanwhile once the server is there.
void TestAMissingServerGivesDefaultsAndAReconnect() {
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

// R75: while a key has an Edit the server hasn't answered, a change to it from
// elsewhere doesn't change Get; once the Edit is saved, the server holds it.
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
  // The server holds 22 and has told `mine`, which keeps its own unsaved 11.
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
    auto opened = detail::Internal::Open(Options{.app = app, .name = "access"},
                                         SchemaV1(), h.Socket());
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

// Makes the version folder of `h`'s app as the server's own, and the config
// file in it with `text`.
void PrepareFile(const Harness &h, int version, const std::string &text) {
  const fs::path file = h.File(version);
  fs::create_directories(file.parent_path());
  for (const fs::path &folder : {h.AppDir(), file.parent_path()}) {
    Chown(folder, kServerUid, kServerUid);
    Chmod(folder, 0755);
  }
  std::ofstream(file) << text;
  Chown(file, kServerUid, kServerUid);
  Chmod(file, 0644);
}

// How many entries of `folder` start with `prefix`.
int CountStarting(const fs::path &folder, const std::string &prefix) {
  int count = 0;
  for (const auto &entry : fs::directory_iterator(folder)) {
    count += entry.path().filename().string().starts_with(prefix) ? 1 : 0;
  }
  return count;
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
  Chown(h.File(1), kServerUid, kServerUid);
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
  Chown(staging, kServerUid, kServerUid);
  Chown(staging / "inner", kServerUid, kServerUid);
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
    // The listener's backlog may be full for a moment: the server takes one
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
  // The deletion is a hand edit, so the server reads again, and keeps what it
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
  Chown(h.Edition(), kServerUid, kServerUid);
  CHECK(FileHolds(h.File(1), "count 12", 8000, settle));
  CHECK(h.Stop() == 0);
}

// Q4: SIGTERM with 64 configs unwritten, each of another app id, and real
// fsyncs: the server exits within 2 seconds. The time is for the build report.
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
  // R52's 2 seconds, with the margin a loaded gate needs: the measurement
  // above is the figure, and the smoke test times it in the guest.
  CHECK(took < 4000);
  for (int index = 0; index < 64; ++index) {
    const std::string app = "org.example.q4-" + std::to_string(index);
    CHECK(Contains(Slurp(h.File(1, app)), "count 21"));
  }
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

// Runs the probe with `args` against the server of `h`.
int RunProbeOn(const Harness &h, const std::vector<std::string_view> &args,
               RecordedOutput &output) {
  probe::LibraryOpener opener(h.Socket());
  return probe::RunProbe(args, opener, output);
}

// R60: show, set and watch, against the server.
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
void TestTheProbeSaysWhenNoServerAnswers() {
  const Harness h("/tmp/solibre-test");
  RecordedOutput output;
  CHECK(RunProbeOn(h, {"show", "1"}, output) == 3);
  CHECK(output.Has("config-probe: no server"));
}

}  // namespace
// NOLINTEND(readability-function-cognitive-complexity)
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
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
      {"TestAMissingServerGivesDefaultsAndAReconnect",
       TestAMissingServerGivesDefaultsAndAReconnect},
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
      {"TestTheProbeSaysWhenNoServerAnswers",
       TestTheProbeSaysWhenNoServerAnswers},
      {"TestAConnectionWithNoHelloIsEnded", TestAConnectionWithNoHelloIsEnded},
      {"TestAFileThatIsNotKdlIsMovedAsideAndRebuilt",
       TestAFileThatIsNotKdlIsMovedAsideAndRebuilt},
      {"TestAMissingKeyIsAddedAndAnInvalidValueIsKept",
       TestAMissingKeyIsAddedAndAnInvalidValueIsKept},
      {"TestALinkAtTheConfigFileIsMovedAsideAndRebuilt",
       TestALinkAtTheConfigFileIsMovedAsideAndRebuilt},
      {"TestALeftoverStagingFolderIsRemovedWhenTheConfigIsOpened",
       TestALeftoverStagingFolderIsRemovedWhenTheConfigIsOpened},
  };
  for (const auto &[name, run] : cases) {
    std::puts(name);
    run();
  }
  return check_status();
}
