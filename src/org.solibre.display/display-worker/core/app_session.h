// What a worker has heard from its app of R23's handshake: which of its
// packets to decode before the app has joined, and the version it agreed.
// Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_SESSION_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_SESSION_H_

#include <cstdint>
#include <expected>
#include <optional>
#include <string>

#include "protocol/app.h"

namespace solibre::display {

class AppSession {
 public:
  /// What a message was: the session's own, or one for the scene.
  enum class Step { kConsumed, kScene };

  /// The session number the worker told its app, which the app's `join`
  /// must repeat.
  explicit AppSession(std::uint32_t session) : session_(session) {}

  /// Whether to decode a packet whose first byte is the message `id` (none
  /// for a byte that is no message). Until the app has joined only `hello`
  /// and `join` are decoded; any other packet is skipped undecoded, and
  /// skipping one ends "just after a hello". Once joined, every packet is.
  [[nodiscard]] bool Decodes(std::optional<protocol::app::MessageId> id);

  /// Takes a decoded message. A `hello` agrees the version; a `join` with the
  /// session's number, just after a `hello`, joins; one with another number
  /// is skipped. The problem for a `hello` with no common version and for a
  /// matching `join` not just after a `hello`. After the join every message
  /// is for the scene.
  [[nodiscard]] std::expected<Step, std::string> OnMessage(
      const protocol::app::FromApp &message);

  [[nodiscard]] bool Joined() const { return joined_; }
  /// The version the `hello` just before the matching `join` agreed.
  [[nodiscard]] std::uint16_t Version() const { return version_; }

 private:
  std::uint32_t session_;
  bool joined_ = false;
  bool just_after_hello_ = false;
  std::uint16_t version_ = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_SESSION_H_
