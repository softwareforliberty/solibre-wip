#include "turn_log.h"
#include <solibre/file-operations/ports.h>

#include <cstdint>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>

namespace solibre::files {

namespace {

// The shortest turn that is said, in milliseconds (Q2's cap is 500).
constexpr std::uint64_t kSlowTurnMs = 100;

}  // namespace

TurnLog::TurnLog(toolkit::Application &application,
                 fileoperations::Clock &clock, Say say)
    : application_(&application), clock_(&clock), say_(std::move(say)) {}

void TurnLog::Mark() {
  if (started_) {
    return;
  }
  started_ = true;
  start_ms_ = clock_->Steady();
  application_->Post([this] { End(); });
}

void TurnLog::End() {
  started_ = false;
  const std::uint64_t took = clock_->Steady() - start_ms_;
  if (took >= kSlowTurnMs && say_) {
    say_("files: turn " + std::to_string(took) + " ms");
  }
}

}  // namespace solibre::files
