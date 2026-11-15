// A fake process port for the helper's tests: it answers the descriptor check
// as the test says, gives pids from 100, and records what it was asked.
#ifndef SOLIBRE_DISPLAY_TESTS_FAKE_PROCESS_OPS_H_
#define SOLIBRE_DISPLAY_TESTS_FAKE_PROCESS_OPS_H_

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/processes.h"

namespace solibre::display {

/// One start the fake was asked for.
struct StartCall {
  Program program = Program::kWorker;
  std::vector<int> fds;
  std::string argument;
};

class FakeProcessOps : public ProcessOps {
 public:
  [[nodiscard]] bool IsConnectedSeqpacket(int fd) override {
    return fd != not_a_socket_;
  }

  [[nodiscard]] std::expected<std::int32_t, int> Start(
      Program program, std::span<const int> fds,
      std::string_view argument) override {
    starts_.push_back(StartCall{program,
                                std::vector<int>(fds.begin(), fds.end()),
                                std::string(argument)});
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

  [[nodiscard]] bool EndDisplayProcesses() override {
    ++sweeps_;
    return some_remain_;
  }

  [[nodiscard]] std::vector<ReapedProcess> Reap() override {
    ++reaps_;
    return std::exchange(reaped_, {});
  }

  /// What the next `Reap` gives.
  void QueueReaped(const ReapedProcess &process) { reaped_.push_back(process); }
  /// How many times children were reaped.
  [[nodiscard]] int Reaps() const { return reaps_; }

  void RejectAsASocket(int fd) { not_a_socket_ = fd; }
  void FailStartsWith(int error) { start_error_ = error; }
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
  int signal_error_ = 0;
  bool some_remain_ = false;
  int sweeps_ = 0;
  int reaps_ = 0;
  std::vector<ReapedProcess> reaped_;
  std::int32_t next_pid_ = 100;
  std::vector<StartCall> starts_;
  std::vector<std::pair<std::int32_t, int>> signals_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_FAKE_PROCESS_OPS_H_
