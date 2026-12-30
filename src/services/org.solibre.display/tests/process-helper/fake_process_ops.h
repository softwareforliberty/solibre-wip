// A fake process port for the helper's tests: it answers the descriptor check
// as the test says, gives pids from 100, and records what it was asked.
#ifndef SOLIBRE_DISPLAY_TESTS_FAKE_PROCESS_OPS_H_
#define SOLIBRE_DISPLAY_TESTS_FAKE_PROCESS_OPS_H_

#include <fcntl.h>

#include <cstdint>
#include <expected>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/processes.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"

namespace solibre::display {

/// One start the fake was asked for; `image` says whether it was given the
/// descriptor of a program.
struct StartCall {
  Program program = Program::kWorker;
  bool image = false;
  std::vector<int> fds;
  std::string argument;
  friend bool operator==(const StartCall &, const StartCall &) = default;
};

/// One entry the fake was asked to open.
struct OpenCall {
  protocol::processes::BundleRoot root =
      protocol::processes::BundleRoot::kEdition;
  std::string folder;
  std::string entry;
  friend bool operator==(const OpenCall &, const OpenCall &) = default;
};

class FakeProcessOps : public ProcessOps {
 public:
  [[nodiscard]] bool IsConnectedSeqpacket(int fd) override {
    return fd != not_a_socket_;
  }

  [[nodiscard]] std::expected<kit::UniqueFd, int> OpenEntry(
      protocol::processes::BundleRoot root, std::string_view folder,
      std::string_view entry) override {
    opens_.push_back(OpenCall{.root = root,
                              .folder = std::string(folder),
                              .entry = std::string(entry)});
    if (open_error_ != 0) {
      return std::unexpected(open_error_);
    }
    // open is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    return kit::UniqueFd(::open("/dev/null", O_PATH | O_CLOEXEC));
  }

  [[nodiscard]] std::expected<std::int32_t, int> Start(
      Program program, const kit::UniqueFd &image, std::span<const int> fds,
      std::string_view argument) override {
    starts_.push_back(StartCall{.program = program,
                                .image = image.Valid(),
                                .fds = std::vector<int>(fds.begin(), fds.end()),
                                .argument = std::string(argument)});
    if (start_error_ != 0) {
      return std::unexpected(start_error_);
    }
    return next_pid_++;
  }

  [[nodiscard]] std::expected<void, int> Signal(std::int32_t pid,
                                                int signal) override {
    signals_.emplace_back(pid, signal);
    if (signal_error_ != 0) {
      return std::unexpected(signal_error_);
    }
    return {};
  }

  [[nodiscard]] bool Claim(std::int32_t pid, Program program) override {
    claims_.emplace_back(pid, program);
    return alive_.contains(pid);
  }

  void Release(std::int32_t pid) override { released_.push_back(pid); }
  void Abandon(std::int32_t pid) override { abandoned_.push_back(pid); }

  [[nodiscard]] std::vector<std::int32_t> Gone() override {
    return std::exchange(gone_, {});
  }

  [[nodiscard]] bool EndDisplayProcesses() override {
    ++sweeps_;
    return some_remain_;
  }

  /// The session reports reaps it is told of: the fake reaps nothing.
  [[nodiscard]] std::vector<ReapedProcess> Reap() override { return {}; }

  /// The pids `Claim` finds alive; any other is gone.
  void KeepAlive(std::int32_t pid) { alive_.insert(pid); }
  /// What the next `Gone` gives.
  void QueueGone(std::int32_t pid) { gone_.push_back(pid); }
  [[nodiscard]] const std::vector<std::pair<std::int32_t, Program>> &Claims()
      const {
    return claims_;
  }
  [[nodiscard]] const std::vector<std::int32_t> &Released() const {
    return released_;
  }
  [[nodiscard]] const std::vector<std::int32_t> &Abandoned() const {
    return abandoned_;
  }

  void RejectAsASocket(int fd) { not_a_socket_ = fd; }
  void FailStartsWith(int error) { start_error_ = error; }
  void FailOpensWith(int error) { open_error_ = error; }
  [[nodiscard]] const std::vector<OpenCall> &Opens() const { return opens_; }
  void FailSignalsWith(int error) { signal_error_ = error; }
  /// Makes each sweep report that some processes remain.
  void LeaveSomeRemaining() { some_remain_ = true; }
  [[nodiscard]] const std::vector<StartCall> &Starts() const { return starts_; }
  [[nodiscard]] const std::vector<std::pair<std::int32_t, int>> &Signals()
      const {
    return signals_;
  }
  /// How many times the display's processes were swept.
  [[nodiscard]] int Sweeps() const { return sweeps_; }

 private:
  int not_a_socket_ = -2;
  int start_error_ = 0;
  int open_error_ = 0;
  std::vector<OpenCall> opens_;
  int signal_error_ = 0;
  bool some_remain_ = false;
  int sweeps_ = 0;
  std::set<std::int32_t> alive_;
  std::vector<std::int32_t> gone_;
  std::vector<std::pair<std::int32_t, Program>> claims_;
  std::vector<std::int32_t> released_;
  std::vector<std::int32_t> abandoned_;
  std::int32_t next_pid_ = 100;
  std::vector<StartCall> starts_;
  std::vector<std::pair<std::int32_t, int>> signals_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_FAKE_PROCESS_OPS_H_
