// The pretend work the demo's progress dialogs show (basic-widgets R41): how
// far it has come, one step at a time, and what its caption says. Pure: the
// app's timer makes the steps.
#ifndef SOLIBRE_DEMO_CORE_DEMO_WORK_H_
#define SOLIBRE_DEMO_CORE_DEMO_WORK_H_

#include <chrono>
#include <string>
#include <utility>

namespace solibre::demo {

/// A piece of pretend work: how far it has come and what its caption says.
class DemoWork {
 public:
  /// How long one step of the work takes.
  static constexpr std::chrono::milliseconds kStep{100};

  /// Work that captions call `name` and that takes `length`, a whole number of
  /// steps, not yet started.
  DemoWork(std::string name, std::chrono::milliseconds length)
      : name_(std::move(name)), steps_(static_cast<int>(length / kStep)) {}

  /// Starts the work from nothing.
  void Start() {
    state_ = State::kRunning;
    done_ = 0;
    ++starts_;
  }
  /// Does one step of the work.
  void Tick();
  /// Stops the work where it is, if it runs.
  void Cancel() {
    if (state_ == State::kRunning) {
      state_ = State::kCanceled;
    }
  }
  /// Which start of the work this is, counted from 1; 0 before the first. A
  /// timer of an earlier start makes no step.
  [[nodiscard]] int Starts() const { return starts_; }
  /// Whether the work has started and neither finished nor been canceled.
  [[nodiscard]] bool Running() const { return state_ == State::kRunning; }
  /// How far the work has come, from 0 to 1.
  [[nodiscard]] double Share() const {
    return static_cast<double>(done_) / steps_;
  }
  /// `<name>: ` and `none`, the percentage done, `finished` or `canceled`.
  [[nodiscard]] std::string Caption() const;

 private:
  enum class State : unsigned char { kNone, kRunning, kFinished, kCanceled };

  std::string name_;
  int steps_;
  int done_ = 0;
  int starts_ = 0;
  State state_ = State::kNone;
};

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_CORE_DEMO_WORK_H_
