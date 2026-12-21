// Q2's timer log (files-app Q2): how long each turn of Files' event loop takes,
// from the first Files handler of the turn to the end of the turn's messages.
#ifndef SOLIBRE_FILES_TURN_LOG_H_
#define SOLIBRE_FILES_TURN_LOG_H_

#include <cstdint>
#include <functional>
#include <string>

#include <solibre/toolkit/application.h>

#include <solibre/file-operations/ports.h>
#include "browse/core/files_ports.h"

namespace solibre::files {

class TurnLog {
 public:
  /// Where the log says a slow turn: one line, with no newline.
  using Say = std::function<void(const std::string &)>;

  /// A turn of 100 ms or more is said as `files: turn <n> ms`. The three
  /// outlive it.
  TurnLog(toolkit::Application &application, fileoperations::Clock &clock,
          Say say);
  TurnLog(const TurnLog &) = delete;
  TurnLog &operator=(const TurnLog &) = delete;
  TurnLog(TurnLog &&) = delete;
  TurnLog &operator=(TurnLog &&) = delete;
  ~TurnLog() = default;

  /// Notes the steady time at the first call of a turn, and ends the turn
  /// after its messages; later calls in the turn do nothing.
  void Mark();

 private:
  void End();

  toolkit::Application *application_;
  fileoperations::Clock *clock_;
  Say say_;
  bool started_ = false;
  std::uint64_t start_ms_ = 0;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_TURN_LOG_H_
