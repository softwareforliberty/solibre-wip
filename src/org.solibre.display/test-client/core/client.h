// The test client's behaviour (R49, R50): the window it makes, and what it
// sends back for each message of its worker. No sockets: the loop in
// `main.cc` feeds it messages and sends what it gives. Pure.
#ifndef SOLIBRE_DISPLAY_TEST_CLIENT_CORE_CLIENT_H_
#define SOLIBRE_DISPLAY_TEST_CLIENT_CORE_CLIENT_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include "protocol/app.h"

namespace solibre::display {

/// What the client sends: the app interface's messages from the app, with
/// `set-surface`'s pixels borrowed from the descriptor the edge made.
using ClientMessage =
    std::variant<protocol::app::Hello, protocol::app::Join,
                 protocol::app::CreateWindow, protocol::app::DestroyWindow,
                 protocol::app::NodeAdd, protocol::app::SetBox,
                 protocol::app::SetText, protocol::app::SetSurfaceOut,
                 protocol::app::SetRegion, protocol::app::NodeRemove,
                 protocol::app::Commit, protocol::app::Pong>;

/// The swatch's pixels: 64 by 32, four columns of 16 pixels (R49's table).
inline constexpr int kSwatchWidth = 64;
inline constexpr int kSwatchHeight = 32;
inline constexpr std::size_t kSwatchBytes =
    static_cast<std::size_t>(kSwatchWidth) * kSwatchHeight *
    sizeof(std::uint32_t);
[[nodiscard]] std::vector<std::uint32_t> SwatchPixels();

/// The ids of the client's window and of its nodes.
inline constexpr std::uint32_t kWindow = 1;
inline constexpr std::uint32_t kHeading = 1;
inline constexpr std::uint32_t kButton = 2;
inline constexpr std::uint32_t kButtonText = 3;
inline constexpr std::uint32_t kButtonRegion = 4;
inline constexpr std::uint32_t kCount = 5;
inline constexpr std::uint32_t kField = 6;
inline constexpr std::uint32_t kFieldText = 7;
inline constexpr std::uint32_t kSwatch = 8;

/// The title the program's arguments give (R49): the one argument after the
/// program's name, of 1 to 64 bytes; nothing for any other arguments.
[[nodiscard]] std::optional<std::string> TitleOf(
    std::span<const char *const> arguments);

/// What the client does next: the messages to send, in order, and, when it is
/// time to end, the exit status with a problem to print for status 1.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the loop reads.
struct ClientStep {
  std::vector<ClientMessage> send;
  std::optional<int> exit;
  std::string problem;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class Client {
 public:
  /// `swatch_fd` is the descriptor of the sealed buffer that holds
  /// `SwatchPixels()`, which the swatch's `set-surface` borrows.
  Client(std::string title, int swatch_fd);

  /// The window as it is now, in one transaction, ending with `commit`:
  /// `create-window` and its nodes, with the count and the typed text.
  [[nodiscard]] std::vector<ClientMessage> Window() const;

  /// What to do for a message of the worker. The first must be its `hello`,
  /// and name a version this client speaks.
  [[nodiscard]] ClientStep Handle(const protocol::app::FromWorker &message);

  [[nodiscard]] std::uint32_t Clicks() const { return clicks_; }
  [[nodiscard]] const std::string &Typed() const { return typed_; }

 private:
  [[nodiscard]] ClientStep OnSession(
      const protocol::app::Session &session) const;
  ClientStep OnRegion(const protocol::app::Region &region);
  ClientStep OnKey(const protocol::app::Key &key);
  static ClientStep OnPing(const protocol::app::Ping &ping);
  static ClientStep OnHello(const protocol::app::Hello &hello);
  static ClientStep OnClose(const protocol::app::Close &close);

  std::string title_;
  int swatch_fd_;
  std::uint32_t clicks_ = 0;
  std::string typed_;
  bool heard_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TEST_CLIENT_CORE_CLIENT_H_
