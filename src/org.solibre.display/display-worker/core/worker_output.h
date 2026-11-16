// The port the worker's pure layers have their effects through: what they
// cannot do themselves because it maps memory or sends on a socket. The edge
// implements it; the tests fake it. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WORKER_OUTPUT_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WORKER_OUTPUT_H_

#include <expected>
#include <string>

#include "protocol/worker.h"

namespace solibre::display {

class WorkerOutput {
 public:
  WorkerOutput() = default;
  WorkerOutput(const WorkerOutput &) = delete;
  WorkerOutput &operator=(const WorkerOutput &) = delete;
  WorkerOutput(WorkerOutput &&) = delete;
  WorkerOutput &operator=(WorkerOutput &&) = delete;
  virtual ~WorkerOutput() = default;

  /// The text of the core's `theme` buffer: R6's checks through `MapSealed`,
  /// the write seal required (R28), then the bytes copied out. The problem
  /// when the memfd isn't one the core may send.
  [[nodiscard]] virtual std::expected<std::string, std::string> MapText(
      protocol::worker::Memfd &&text) = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WORKER_OUTPUT_H_
