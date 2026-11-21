// Covers: seat-helper-split R4, R5, R6, R35; Q1
//
// The device helper's sandbox, entered for real in a child process over a
// scratch tree that stands in for the machine's: the calls the list forbids
// kill the child with SIGSYS, `ioctl` runs with a take-back request and no
// other, the path rules refuse what they leave out with EACCES while the
// lookup still resolves through the tree's `kernel` stand-in, a node added to
// `input/` after the sandbox opens, an `input/` removed and made again ends
// `Serve` with `kFatal`, and a served helper opens, closes, accepts again and
// stops on `SIGTERM` with `stopping` and its socket removed, and the helper
// is not dumpable. This kind is built without the sanitizers, whose
// runtimes make calls the list does not hold, and bound at the start so that
// no symbol is resolved after the sandbox.
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <variant>

#include "../../../support/check.h"
#include "../../expect.h"
#include "../../helper_client.h"
#include "../../scratch_tree.h"
#include "../../socket_io.h"
#include "helper-common/sys/files.h"
#include "helper-common/sys/serve.h"
#include "helper-common/sys/signals.h"
#include "helper-common/sys/socket.h"
#include "protocol/devices.h"
#include "shared/runtime_layout.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"
#include "sys/device_ops.h"
#include "sys/lookup.h"
#include "sys/sandbox.h"
#include "sys/sandbox_folders.h"
#include "sys/service.h"

// The ids, flags and statuses are the cases' own, and `syscall` and `ioctl`
// are variadic in their C declarations: the calls are the allow-list's to
// judge.
// NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg,cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

namespace devices = solibre::display::protocol::devices;
using solibre::display::BindHelperSocket;
using solibre::display::ConnectWithLimit;
using solibre::display::DeviceService;
using solibre::display::DeviceTable;
using solibre::display::EnterSandbox;
using solibre::display::Listen;
using solibre::display::Lookup;
using solibre::display::MakePipe;
using solibre::display::OpenSandboxFolders;
using solibre::display::Pipe;
using solibre::display::RemoveFile;
using solibre::display::RunTreeCases;
using solibre::display::SandboxFolders;
using solibre::display::ScratchTree;
using solibre::display::Serve;
using solibre::display::ServeEnd;
using solibre::display::UniqueFd;
using solibre::display::WatchStop;
using solibre::display::testing::Expect;

// How a child ends when the kernel has no Landlock: its cases are skipped.
constexpr int kUnsupported = 99;
// How long a case waits for a child, in waits of kWaitMs.
constexpr int kWaits = 50;
constexpr int kWaitMs = 100;

constexpr const char *kDevices = "/devs";
constexpr const char *kKernel = "kernel";
// A device the container may open, whatever its name says: /dev/zero's numbers,
// which the stand-in kernel names an event device.
constexpr unsigned kEventMajor = 1;
constexpr unsigned kEventMinor = 5;

UniqueFd OpenFolderAt(const std::string &path) {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
}

// The stand-ins for what the path rules leave out: the file of the machine's
// `core_pattern`, a block node's, and one beneath `kernel`, each a file the
// test could write or read before. And the folders the rules name.
void MakeTheMachine(const ScratchTree &tree) {
  tree.File("proc/core_pattern");
  tree.File("blk/vda");
  tree.File("kernel/some/uevent_seqnum");
  tree.Link("kernel/dev/char/1:5", "../../devices/pci0/input/input3/event3");
  tree.File("kernel/devices/pci0/input/input3/event3/uevent");
  tree.Link("kernel/devices/pci0/input/input3/event3/subsystem",
            "../../../../class/input");
  tree.Dir("devs/dri");
  tree.Dir("devs/input");
  tree.File("devs/input/plain");
  tree.Dir(std::string("run/") + std::string(solibre::display::kSeatFolder));
}

// A child's way of saying a byte to its parent, and of waiting for one.
void Say(int fd) { static_cast<void>(::write(fd, "x", 1)); }

bool Hear(int fd) {
  for (int waited = 0; waited < kWaits; ++waited) {
    pollfd entry{.fd = fd, .events = POLLIN, .revents = 0};
    if (::poll(&entry, 1, kWaitMs) == 1) {
      char byte = 0;
      return ::read(fd, &byte, 1) == 1;
    }
  }
  return false;
}

// What a sandboxed child holds open: the root, the folders and the table.
struct Machine {
  UniqueFd root;
  UniqueFd machine;
  SandboxFolders folders;
};

// Opens what the helper opens and enters its sandbox, as `main.cc` does, in the
// child; false when it cannot, with the child's exit status in `status`.
bool Enter(const ScratchTree &tree, Machine &machine, int &status) {
  machine.root = OpenFolderAt(tree.Root());
  machine.machine = OpenFolderAt(tree.Root() + "/run");
  auto folders =
      OpenSandboxFolders(machine.root.Get(), machine.machine.Get(), kDevices);
  if (!folders) {
    status = 10;
    return false;
  }
  machine.folders = std::move(*folders);
  const auto entered = EnterSandbox(machine.folders);
  if (!entered) {
    status = entered.error() == EOPNOTSUPP ? kUnsupported : 11;
    return false;
  }
  return true;
}

// How a child ended: its exit status, or -signal. A child still running after
// the wait is killed, so that a failure is reported and never hangs.
int Wait(::pid_t child) {
  // A child that was never started is nobody's: waitpid(-1) and kill(-1) would
  // reap and signal every process there is.
  Expect(child > 0);
  if (child <= 0) {
    return -1;
  }
  int status = 0;
  ::pid_t done = 0;
  for (int waited = 0; waited < kWaits && done == 0; ++waited) {
    done = ::waitpid(child, &status, WNOHANG);
    if (done == 0) {
      ::usleep(kWaitMs * 1000);
    }
  }
  if (done == 0) {
    ::kill(child, SIGKILL);
    ::waitpid(child, &status, 0);
  }
  Expect(done == child);
  return WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status);
}

// Whether a case's outcome is the kernel having no Landlock, which fails the
// case and ends it, as `sys/test_paths.c` does: the allow-list's cases would
// otherwise stop running on such a host and pass.
bool Unsupported(int status) {
  Expect(status != kUnsupported);
  return status == kUnsupported;
}

// What a child does under the allow-list: the call with its arguments.
enum class Call { kKill, kChown, kOtherIoctl, kTakeBackIoctl };

int Run(const ScratchTree &tree, Call call) {
  MakeTheMachine(tree);
  const ::pid_t child = ::fork();
  Expect(child >= 0);
  if (child == 0) {
    Machine machine;
    int status = 0;
    const UniqueFd file(::open((tree.Root() + "/devs/input/plain").c_str(),
                               O_RDWR | O_CLOEXEC));
    if (!file.Valid()) {
      ::_exit(12);
    }
    if (!Enter(tree, machine, status)) {
      ::_exit(status);
    }
    switch (call) {
      case Call::kKill:
        ::syscall(SYS_kill, ::getpid(), 0);
        break;
      case Call::kChown:
        ::syscall(SYS_fchown, file.Get(), -1, -1);
        break;
      case Call::kOtherIoctl:
        ::ioctl(file.Get(), FIONREAD, 0);
        break;
      case Call::kTakeBackIoctl:
        // Allowed to run: a file is no input device, so it fails with its own
        // errno and the child lives.
        ::_exit(::ioctl(file.Get(), EVIOCREVOKE, 0) == -1 && errno == ENOTTY
                    ? 0
                    : 21);
    }
    ::_exit(22);
  }
  return Wait(child);
}

void TestCallsOfR6sClassesKillTheChildWithSigsys(const ScratchTree &tree) {
  const int killed = Run(tree, Call::kKill);
  if (Unsupported(killed)) {
    return;
  }
  Expect(killed == -SIGSYS);
  Expect(Run(tree, Call::kChown) == -SIGSYS);
}

void TestIoctlRunsWithATakeBackRequestAndNoOther(const ScratchTree &tree) {
  const int other = Run(tree, Call::kOtherIoctl);
  if (Unsupported(other)) {
    return;
  }
  Expect(other == -SIGSYS);
  Expect(Run(tree, Call::kTakeBackIoctl) == 0);
}

// The EACCES refusals and the lookup, in the child; its exit status says which
// check failed.
int RefusalsAndTheLookup(const ScratchTree &tree) {
  Machine machine;
  int status = 0;
  const auto opens = [&tree](const char *relative, int flags) {
    const int fd = ::open((tree.Root() + "/" + relative).c_str(), flags);
    if (fd >= 0) {
      ::close(fd);
    }
    return fd >= 0;
  };
  // Each is a file the child can open before the rules: only they refuse it.
  if (!opens("proc/core_pattern", O_WRONLY) || !opens("blk/vda", O_RDWR) ||
      !opens("kernel/some/uevent_seqnum", O_RDONLY)) {
    return 29;
  }
  if (!Enter(tree, machine, status)) {
    return status;
  }
  const auto refused = [&tree](const char *relative, int flags) {
    const int fd = ::open((tree.Root() + "/" + relative).c_str(), flags);
    const bool eacces = fd < 0 && errno == EACCES;
    if (fd >= 0) {
      ::close(fd);
    }
    return eacces;
  };
  if (!refused("proc/core_pattern", O_WRONLY)) {
    return 30;
  }
  if (!refused("blk/vda", O_RDWR)) {
    return 31;
  }
  if (!refused("kernel/some/uevent_seqnum", O_RDONLY)) {
    return 32;
  }
  // Removing beneath no rule fails the same way. (Making a folder is a call the
  // list has none of, which would kill the child.)
  if (::unlink((tree.Root() + "/proc/core_pattern").c_str()) == 0 ||
      errno != EACCES) {
    return 33;
  }
  // The lookup resolves through the stand-in of `kernel`, which has no rule:
  // Landlock checks neither a link's reading nor a file's status.
  const Lookup lookup(machine.root.Get(), kKernel);
  const auto link = lookup.ReadLink("/kernel/dev/char/1:5");
  if (!link || !*link) {
    return 34;
  }
  if (!lookup.Describe("/devs/input/plain")) {
    return 35;
  }
  // What the rules allow: the nodes beneath `input/`.
  const int allowed =
      ::open((tree.Root() + "/devs/input/plain").c_str(), O_RDWR | O_CLOEXEC);
  if (allowed < 0) {
    return 36;
  }
  ::close(allowed);
  return 0;
}

void TestThePathRulesRefuseWhatTheyLeaveOutWhileTheLookupResolves(
    const ScratchTree &tree) {
  MakeTheMachine(tree);
  const ::pid_t child = ::fork();
  Expect(child >= 0);
  if (child == 0) {
    ::_exit(RefusalsAndTheLookup(tree));
  }
  const int status = Wait(child);
  if (Unsupported(status)) {
    return;
  }
  Expect(status == 0);
}

void TestANodeAddedToInputAfterTheSandboxOpens(const ScratchTree &tree) {
  MakeTheMachine(tree);
  const Pipe ready = MakePipe();
  const Pipe go = MakePipe();
  const ::pid_t child = ::fork();
  Expect(child >= 0);
  if (child == 0) {
    Machine machine;
    int status = 0;
    if (!Enter(tree, machine, status)) {
      ::_exit(status);
    }
    Say(ready.write_end.Get());
    if (!Hear(go.read_end.Get())) {
      ::_exit(40);
    }
    const int input = ::open((tree.Root() + "/devs/input/event9").c_str(),
                             O_RDWR | O_CLOEXEC);
    const int screen =
        ::open((tree.Root() + "/devs/dri/card9").c_str(), O_RDWR | O_CLOEXEC);
    ::_exit(input >= 0 && screen >= 0 ? 0 : 41);
  }
  if (Hear(ready.read_end.Get())) {
    tree.File("devs/input/event9");
    tree.File("devs/dri/card9");
    Say(go.write_end.Get());
  }
  const int status = Wait(child);
  if (Unsupported(status)) {
    return;
  }
  Expect(status == 0);
}

// The helper's order in the child, over the tree: bound and listening before
// the sandbox, and served through the real service and table after it.
int ServeInTheSandbox(const ScratchTree &tree, int ready_fd, int log_fd) {
  Machine machine;
  const std::string socket =
      tree.Root() + "/run/" + std::string(solibre::display::kDeviceSocketPath);
  auto listener = BindHelperSocket(socket);
  auto stop = WatchStop();
  if (!listener || !stop || !Listen(listener->Get())) {
    return 50;
  }
  machine.root = OpenFolderAt(tree.Root());
  machine.machine = OpenFolderAt(tree.Root() + "/run");
  auto folders =
      OpenSandboxFolders(machine.root.Get(), machine.machine.Get(), kDevices);
  if (!folders) {
    return 51;
  }
  machine.folders = std::move(*folders);
  // The uid is read before the sandbox, which allows no call to ask for it.
  const uid_t display_uid = ::getuid();
  DeviceTable table(machine.root.Get(), kKernel, kDevices, machine.folders);
  DeviceService service(table, kDevices);
  const auto entered = EnterSandbox(machine.folders);
  if (!entered) {
    return entered.error() == EOPNOTSUPP ? kUnsupported : 52;
  }
  Say(ready_fd);
  const auto served =
      Serve(listener->Get(), stop->Get(), display_uid, service,
            [log_fd](const std::string &line) {
              const std::string text = line + "\n";
              static_cast<void>(::write(log_fd, text.data(), text.size()));
            });
  if (!served) {
    return served.error().kind == ServeEnd::Kind::kFatal ? 1 : 53;
  }
  // `main.cc`'s last step, under the rules: the socket's removal in `seat/`.
  return RemoveFile(socket).has_value() ? 0 : 54;
}

void TestAnInputMadeAgainAfterTheRulesEndsServeWithFatal(
    const ScratchTree &tree) {
  MakeTheMachine(tree);
  if (!tree.CharDevice("devs/input/event3", kEventMajor, kEventMinor)) {
    std::puts("skipped: this process may not make a device node");
    return;
  }
  const Pipe ready = MakePipe();
  const std::string log_path = tree.Root() + "/helper.log";
  const ::pid_t child = ::fork();
  Expect(child >= 0);
  if (child == 0) {
    const int log_fd = ::open(log_path.c_str(), O_WRONLY | O_CREAT, 0600);
    ::_exit(ServeInTheSandbox(tree, ready.write_end.Get(), log_fd));
  }
  if (Hear(ready.read_end.Get())) {
    // devtmpfs's way: the emptied folder goes, and the next node makes a new
    // one, which no rule names.
    std::error_code error;
    std::filesystem::remove_all(tree.Root() + "/devs/input", error);
    tree.Dir("devs/input");
    Expect(tree.CharDevice("devs/input/event3", kEventMajor, kEventMinor));
    const UniqueFd client =
        ConnectWithLimit(tree.Root() + "/run/" +
                         std::string(solibre::display::kDeviceSocketPath));
    Expect(client.Valid());
    static_cast<void>(
        solibre::display::ReceivePacket(client.Get(), devices::kMaxSize));
    for (const auto &packet :
         {devices::Encode(devices::Hello{1, 1}),
          devices::Encode(devices::Open{2, "/devs/input/event3"})}) {
      Expect(packet.has_value());
      if (packet) {
        Expect(solibre::display::Send(client.Get(), *packet).has_value());
      }
    }
    // The helper ends with no reply to the open.
    Expect(!solibre::display::ReceivePacket(client.Get(), devices::kMaxSize)
                .has_value());
  }
  const int status = Wait(child);
  if (Unsupported(status)) {
    return;
  }
  Expect(status == 1);
  std::ifstream log(log_path);
  const std::string text((std::istreambuf_iterator<char>(log)),
                         std::istreambuf_iterator<char>());
  Expect(text == "device-helper: /devs/input was made after its start\n");
}

// One packet from the helper, decoded; nothing when none comes.
std::optional<devices::FromHelper> Take(int fd) {
  auto packet = solibre::display::ReceivePacket(fd, devices::kMaxSize);
  if (!packet) {
    return std::nullopt;
  }
  auto message = devices::DecodeFromHelper(*std::move(packet));
  return message ? std::optional(*std::move(message)) : std::nullopt;
}

// Sends one packet to the helper.
void Give(int fd, const std::expected<solibre::display::Outgoing,
                                      solibre::display::EncodeError> &packet) {
  Expect(packet.has_value());
  if (packet) {
    Expect(solibre::display::Send(fd, *packet).has_value());
  }
}

// R4's stop path under the rules and the allow-list: a connection that greets,
// opens a node beneath `input/` and closes it, one that follows it, then
// `SIGTERM`: `stopping` is sent, the connection shut, the socket removed from
// `seat/`, and the child exits with status 0 and no `SIGSYS`.
void TestAServedHelperOpensClosesAcceptsAgainAndStopsOnSigterm(
    const ScratchTree &tree) {
  MakeTheMachine(tree);
  if (!tree.CharDevice("devs/input/event3", kEventMajor, kEventMinor)) {
    std::puts("skipped: this process may not make a device node");
    return;
  }
  const Pipe ready = MakePipe();
  const std::string log_path = tree.Root() + "/helper.log";
  const std::string socket =
      tree.Root() + "/run/" + std::string(solibre::display::kDeviceSocketPath);
  const ::pid_t child = ::fork();
  Expect(child >= 0);
  if (child == 0) {
    const int log_fd = ::open(log_path.c_str(), O_WRONLY | O_CREAT, 0600);
    ::_exit(ServeInTheSandbox(tree, ready.write_end.Get(), log_fd));
  }
  if (Hear(ready.read_end.Get())) {
    {
      const UniqueFd first = ConnectWithLimit(socket);
      Expect(first.Valid());
      Expect(Take(first.Get()).has_value());
      Give(first.Get(), devices::Encode(devices::Hello{1, 1}));
      Give(first.Get(),
           devices::Encode(devices::Open{2, "/devs/input/event3"}));
      const auto opened = Take(first.Get());
      const auto *node =
          opened ? std::get_if<devices::Opened>(&*opened) : nullptr;
      Expect(node != nullptr);
      if (node != nullptr) {
        Give(first.Get(), devices::Encode(devices::Close{node->handle}));
        const auto closed = Take(first.Get());
        const auto *reply =
            closed ? std::get_if<devices::Reply>(&*closed) : nullptr;
        Expect(reply != nullptr && reply->status == devices::ReplyStatus::kOk);
      }
    }
    const UniqueFd second = ConnectWithLimit(socket);
    Expect(second.Valid());
    // A helper that accepted again speaks first on the new connection.
    const auto hello = Take(second.Get());
    Expect(hello && std::holds_alternative<devices::Hello>(*hello));
    ::kill(child, SIGTERM);
    const auto stopping = Take(second.Get());
    Expect(stopping && std::holds_alternative<devices::Stopping>(*stopping));
    // The connection is shut after `stopping`.
    Expect(!Take(second.Get()).has_value());
  }
  const int status = Wait(child);
  if (Unsupported(status)) {
    return;
  }
  Expect(status == 0);
  struct stat gone {};
  Expect(::lstat(socket.c_str(), &gone) != 0 && errno == ENOENT);
}

// Whether this process holds `CAP_SYS_PTRACE` (capability 19), which lets it
// open any process's `environ`, dumpable or not.
bool HoldsPtraceCapability() {
  std::ifstream status("/proc/self/status");
  std::string line;
  while (std::getline(status, line)) {
    if (line.starts_with("CapEff:")) {
      constexpr int kCapSysPtrace = 19;
      const auto effective = std::stoull(line.substr(7), nullptr, 16);
      return ((effective >> kCapSysPtrace) & 1U) != 0;
    }
  }
  return false;
}

// R5: the helper is not dumpable once it is sandboxed, so the process helper
// cannot read it with `ptrace` or `pidfd_getfd`. The parent compares a child
// that is dumpable with one that entered the sandbox, by whether it can open
// the child's `environ`, which the kernel allows for a non-dumpable process
// only with `CAP_SYS_PTRACE`; with that power both open, so the case is
// skipped.
void TestTheHelperIsNotDumpableOnceItIsSandboxed(const ScratchTree &tree) {
  MakeTheMachine(tree);
  const Pipe plain_ready = MakePipe();
  const Pipe plain_go = MakePipe();
  const Pipe boxed_ready = MakePipe();
  const Pipe boxed_go = MakePipe();
  const ::pid_t plain = ::fork();
  Expect(plain >= 0);
  if (plain == 0) {
    ::prctl(PR_SET_DUMPABLE, 1, 0, 0, 0);
    Say(plain_ready.write_end.Get());
    ::_exit(Hear(plain_go.read_end.Get()) ? 0 : 60);
  }
  const ::pid_t boxed = ::fork();
  Expect(boxed >= 0);
  if (boxed == 0) {
    Machine machine;
    int status = 0;
    if (!Enter(tree, machine, status)) {
      ::_exit(status);
    }
    Say(boxed_ready.write_end.Get());
    ::_exit(Hear(boxed_go.read_end.Get()) ? 0 : 61);
  }
  const bool both =
      Hear(plain_ready.read_end.Get()) && Hear(boxed_ready.read_end.Get());
  Expect(both);
  const auto reads = [](::pid_t pid) {
    const int fd =
        ::open(("/proc/" + std::to_string(pid) + "/environ").c_str(), O_RDONLY);
    if (fd >= 0) {
      ::close(fd);
    }
    return fd >= 0;
  };
  const bool plain_read = both && reads(plain);
  const bool boxed_read = both && reads(boxed);
  Say(plain_go.write_end.Get());
  Say(boxed_go.write_end.Get());
  Wait(plain);
  const int status = Wait(boxed);
  if (Unsupported(status)) {
    return;
  }
  Expect(status == 0);
  if (HoldsPtraceCapability()) {
    std::puts("skipped: this process holds CAP_SYS_PTRACE");
    return;
  }
  if (!plain_read) {
    std::puts("skipped: this process cannot read a dumpable child's environ");
    return;
  }
  Expect(!boxed_read);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg,cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestCallsOfR6sClassesKillTheChildWithSigsys,
                TestIoctlRunsWithATakeBackRequestAndNoOther,
                TestThePathRulesRefuseWhatTheyLeaveOutWhileTheLookupResolves,
                TestANodeAddedToInputAfterTheSandboxOpens,
                TestAnInputMadeAgainAfterTheRulesEndsServeWithFatal,
                TestAServedHelperOpensClosesAcceptsAgainAndStopsOnSigterm,
                TestTheHelperIsNotDumpableOnceItIsSandboxed});
  return check_status();
}
