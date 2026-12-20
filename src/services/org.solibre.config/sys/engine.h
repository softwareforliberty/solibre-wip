// The engine: the library's socket, timer and event descriptor around a
// `ClientSession` (R4, R5, R12, R14, R16, R18). The one thread that uses a
// Config runs it, and it never blocks but in Open.
#ifndef SOLIBRE_CONFIG_SYS_ENGINE_H_
#define SOLIBRE_CONFIG_SYS_ENGINE_H_

#include <chrono>
#include <cstddef>
#include <deque>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "config.h"
#include "core/client.h"
#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"
#include "kit/unique_fd.h"

namespace solibre::config {

/// The options of the session that serves `options`.
SessionOptions SessionOptionsOf(const Options &options);

class Engine {
 public:
  /// Checks the names (`invalid-name`, with no contact), makes its descriptors
  /// (`limit` when it can't) and connects without waiting. With a service it
  /// then waits up to 1 second for the config's values, and without one,
  /// or when the socket can't be made, it returns at once (R4, R5).
  static std::expected<std::unique_ptr<Engine>, Error> Open(
      const SchemaTree &tree, const Options &options,
      const std::string &socket_path);

  /// Sends the merged autosaved Edits without waiting, and closes (R12).
  ~Engine();
  Engine(const Engine &) = delete;
  Engine &operator=(const Engine &) = delete;
  Engine(Engine &&) = delete;
  Engine &operator=(Engine &&) = delete;

  /// R7: applies `changes`, and gives the paths that kept their value.
  std::vector<std::string> Edit(std::span<const KeyChange> changes);

  /// R10.
  void Save();

  /// Does the work that is due without blocking (R14), and gives the change
  /// events it brought, in order.
  std::vector<ChangeEvent> Dispatch();

  /// An event's values with the Edits pending now laid over them.
  [[nodiscard]] Values Overlay(const ChangeEvent &event) const {
    return session_.Overlay(event);
  }

  /// Blocks until the descriptor is readable or `deadline` has passed, on one
  /// `poll` that a signal doesn't end early (R1); false when the deadline
  /// had passed already.
  bool Block(std::chrono::steady_clock::time_point deadline);

  /// The descriptor that is readable while `Dispatch` has work (R14).
  [[nodiscard]] int EventFd() const { return epoll_.Get(); }

  [[nodiscard]] const Values &Current() const { return session_.Current(); }
  [[nodiscard]] bool Synced() const { return session_.Synced(); }

 private:
  Engine(SchemaTree tree, SessionOptions options, std::string socket_path);

  bool MakeDescriptors();
  void Connect(double now_ms);
  void Drop(double now_ms);
  void QueueSends();
  /// Reads away what the service sent that nobody read, before the close.
  void DiscardUnread();
  void Flush(double now_ms);
  [[nodiscard]] std::size_t Unsent() const;
  void WatchWritable(bool wanted);
  bool ReadMessages(double now_ms, bool until_open_ends);
  bool Take(const std::vector<std::byte> &bytes, double now_ms);
  void Arm();
  void Pump(double now_ms);
  void PrintStopLine();
  void WaitForOpen();

  ClientSession session_;
  std::string path_;
  kit::UniqueFd socket_;
  kit::UniqueFd timer_;
  kit::UniqueFd epoll_;
  /// Messages the socket didn't take yet.
  std::deque<std::vector<std::byte>> out_;
  bool writable_watched_ = false;
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SYS_ENGINE_H_
