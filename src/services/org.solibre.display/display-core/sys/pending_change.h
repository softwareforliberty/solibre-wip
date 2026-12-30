// The one change a client keeps for `display.cc` (R16, R17): the first it
// found of a stop, a crash's start or a protocol error, with a `stopping`
// message that arrived on the connection. Shared by the two clients.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_PENDING_CHANGE_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_PENDING_CHANGE_H_

#include <string>
#include <string_view>
#include <utility>

#include "sys/helper_connection.h"

namespace solibre::display {

/// The problem for any message after `stopping`, which is the last a helper
/// sends (R16).
inline constexpr std::string_view kAfterStopping = "a message after stopping";

/// Keeps the first problem of a read: `text` is set only when none is.
inline void Note(std::string &problem, std::string_view text) {
  if (problem.empty()) {
    problem = text;
  }
}

class PendingChange {
 public:
  /// A `stopping` message arrived, which makes the next end a stop.
  void SawStopping() { stopping_ = true; }

  /// Whether a `stopping` message arrived on this connection, after which
  /// only its end may.
  [[nodiscard]] bool Stopped() const { return stopping_; }

  /// What a read of the connection found, once it was drained: that it ended,
  /// which `connection` judges, and a problem with a message. The first
  /// change found is kept.
  void Found(HelperConnectionBase &connection, bool ended,
             std::string problem) {
    if (!problem.empty()) {
      Keep({.kind = HelperChange::Kind::kProtocolError,
            .problem = std::move(problem)});
    }
    // An end already found is not found again.
    if (ended && connection.Connected()) {
      Keep({.kind = connection.Ended(stopping_), .problem = {}});
      stopping_ = false;
    }
  }

  /// The change found first, and none after it.
  [[nodiscard]] HelperChange Take() { return std::exchange(change_, {}); }

 private:
  void Keep(HelperChange change) {
    if (change_.kind == HelperChange::Kind::kNone) {
      change_ = std::move(change);
    }
  }

  HelperChange change_;
  bool stopping_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_PENDING_CHANGE_H_
