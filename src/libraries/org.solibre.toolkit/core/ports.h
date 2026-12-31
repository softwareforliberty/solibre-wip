// What `sys/` provides and tests fake: the connection, the clock, the wake,
// the pixel sealer and the wait (toolkit-demo R52 to R55). `core/` drives them
// and names no system call.
#ifndef SOLIBRE_TOOLKIT_CORE_PORTS_H_
#define SOLIBRE_TOOLKIT_CORE_PORTS_H_

#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <solibre/toolkit/error.h>

#include "protocol/app.h"
#include "text_layouts.h"

namespace solibre::toolkit::detail {

/// What the toolkit sends the worker, after `hello` and `join`: a message of
/// the `app` interface. A surface's descriptor is the one of its sealed
/// pixels, and a text area's set text the one of its sealed text, which travel
/// beside the message.
using Message = std::variant<
    display::protocol::app::Hello, display::protocol::app::Join,
    display::protocol::app::CreateWindow, display::protocol::app::DestroyWindow,
    display::protocol::app::NodeAdd, display::protocol::app::SetBox,
    display::protocol::app::SetText, display::protocol::app::SetSurfaceOut,
    display::protocol::app::SetRegion, display::protocol::app::NodeRemove,
    display::protocol::app::Commit, display::protocol::app::SetButton,
    display::protocol::app::SetScroll, display::protocol::app::SetList,
    display::protocol::app::SetField, display::protocol::app::SetTransition,
    display::protocol::app::Animate, display::protocol::app::StopAnimation,
    display::protocol::app::Pong, display::protocol::app::SetApp,
    display::protocol::app::SetMenu, display::protocol::app::RemoveMenu,
    display::protocol::app::SetTitle, display::protocol::app::Activate,
    display::protocol::app::QuitApp, display::protocol::app::OpenSettings,
    display::protocol::app::Pick, display::protocol::app::RaiseWindow,
    display::protocol::app::SetTextArea, display::protocol::app::SetAreaTextOut,
    display::protocol::app::OpenDocument, display::protocol::app::SetSwitch,
    display::protocol::app::SetVariant, display::protocol::app::FocusField,
    display::protocol::app::ClearFocus, display::protocol::app::ScrollToRow,
    display::protocol::app::SetGrid, display::protocol::app::SetCells,
    display::protocol::app::SelectCell, display::protocol::app::OpenEdit,
    display::protocol::app::EndEdit, display::protocol::app::OpenPopUp,
    display::protocol::app::OpenAbout, display::protocol::app::SetTooltip,
    display::protocol::app::SetChoice, display::protocol::app::ScrollTo,
    display::protocol::app::SetDivider, display::protocol::app::SetFieldText,
    display::protocol::app::ChangeAreaTextOut, display::protocol::app::SetCaret,
    display::protocol::app::GridDrawPending,
    display::protocol::app::GridDrawCommit, display::protocol::app::MenuItems,
    display::protocol::app::MenuItemsEnd>;

/// A point of the steady clock.
using TimePoint = std::chrono::steady_clock::time_point;

/// Memory the worker may map, which a transport sends by its descriptor: a
/// surface's pixels, or a text area's text.
class SealedPixels {
 public:
  SealedPixels() = default;
  SealedPixels(const SealedPixels &) = delete;
  SealedPixels &operator=(const SealedPixels &) = delete;
  SealedPixels(SealedPixels &&) = delete;
  SealedPixels &operator=(SealedPixels &&) = delete;
  virtual ~SealedPixels() = default;

  /// The descriptor of the sealed memory, which this object owns.
  [[nodiscard]] virtual int Descriptor() const = 0;
};

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A message to send, and the sealed pixels that go with it (a surface's).
struct Outbound {
  /// The message.
  Message message;
  /// The pixels a `set-surface` carries, shared with the node that keeps them
  /// for a replay; null for any other message, and for a `set-surface` that
  /// leaves them out because the worker holds them.
  std::shared_ptr<const SealedPixels> pixels;
};

/// What a wait read: every whole message that came, and whether the
/// connection ended.
struct Received {
  /// The messages, in the order they came.
  std::vector<display::protocol::app::FromWorker> messages;
  /// The watched descriptors that are readable, at end of file, hung up or in
  /// error, each once (toolkit-parts R17).
  std::vector<int> ready;
  /// Whether the connection has ended or failed.
  bool ended = false;
  /// Why it failed, in a line with no newline; empty when it ended in order
  /// or has not ended.
  std::string failure;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A text mapped for reading, which the mapping's keeper holds for as long as
/// any copy of the keeper lives.
struct MappedText {
  /// What unmaps the bytes when the last copy goes; null for no bytes.
  std::shared_ptr<const void> keeper;
  /// The bytes.
  std::string_view bytes;
};

/// A text sealed against writing, and its mapping.
struct SealedText {
  /// The sealed memory the worker may map; null for an empty text, which
  /// travels as no memory at all.
  std::shared_ptr<const SealedPixels> memory;
  /// The same bytes, mapped for reading.
  MappedText mapped;
};

/// The connection to the worker, for sending.
class Transport {
 public:
  Transport() = default;
  Transport(const Transport &) = delete;
  Transport &operator=(const Transport &) = delete;
  Transport(Transport &&) = delete;
  Transport &operator=(Transport &&) = delete;
  virtual ~Transport() = default;

  /// Sends one message, with `pixels` when it is a `set-surface`, waiting
  /// while the connection is full. False once the connection has failed.
  [[nodiscard]] virtual bool Send(const Message &message,
                                  const SealedPixels *pixels) = 0;
  /// Why the last `Send` that gave false failed, in a line with no newline;
  /// empty before any has.
  [[nodiscard]] virtual std::string Failure() const = 0;
};

/// The steady clock.
class Clock {
 public:
  Clock() = default;
  Clock(const Clock &) = delete;
  Clock &operator=(const Clock &) = delete;
  Clock(Clock &&) = delete;
  Clock &operator=(Clock &&) = delete;
  virtual ~Clock() = default;

  /// The time now.
  [[nodiscard]] virtual TimePoint Now() = 0;
};

/// What makes a wait return from another thread.
class Waker {
 public:
  Waker() = default;
  Waker(const Waker &) = delete;
  Waker &operator=(const Waker &) = delete;
  Waker(Waker &&) = delete;
  Waker &operator=(Waker &&) = delete;
  virtual ~Waker() = default;

  /// Makes a wait return, or the next one if none is waiting. Callable from
  /// any thread.
  virtual void Wake() = 0;
};

/// What seals an image's pixels for the worker.
class PixelSealer {
 public:
  PixelSealer() = default;
  PixelSealer(const PixelSealer &) = delete;
  PixelSealer &operator=(const PixelSealer &) = delete;
  PixelSealer(PixelSealer &&) = delete;
  PixelSealer &operator=(PixelSealer &&) = delete;
  virtual ~PixelSealer() = default;

  /// Copies `pixels`, `width` by `height` 32-bit pixels, into sealed memory.
  /// `Error::kOutOfRange` when the pixels are not that size or the image
  /// is larger than a surface may be.
  [[nodiscard]] virtual std::expected<std::shared_ptr<const SealedPixels>,
                                      Error>
  Seal(std::span<const std::uint32_t> pixels, int width, int height) = 0;
};

/// What seals and maps the text of a text area (text-editor R12).
class TextMemory {
 public:
  TextMemory() = default;
  TextMemory(const TextMemory &) = delete;
  TextMemory &operator=(const TextMemory &) = delete;
  TextMemory(TextMemory &&) = delete;
  TextMemory &operator=(TextMemory &&) = delete;
  virtual ~TextMemory() = default;

  /// Copies `text` into memory sealed against writing, shrinking and growing,
  /// and maps it for reading. `Error::kNoMemory` when there is none.
  [[nodiscard]] virtual std::expected<SealedText, Error> Seal(
      std::string_view text) = 0;
  /// Maps the worker's `memfd` for reading, after checking that it is sealed
  /// against writing, shrinking and growing and holds the bytes it says;
  /// nothing is mapped for 0 bytes. `Error::kNoMemory` for a memfd that fails
  /// a check or cannot be mapped.
  [[nodiscard]] virtual std::expected<MappedText, Error> Map(
      const display::protocol::app::Memfd &memfd) = 0;
};

/// What reads an icon file of an app bundle (Icon files).
class IconFiles {
 public:
  IconFiles() = default;
  IconFiles(const IconFiles &) = delete;
  IconFiles &operator=(const IconFiles &) = delete;
  IconFiles(IconFiles &&) = delete;
  IconFiles &operator=(IconFiles &&) = delete;
  virtual ~IconFiles() = default;

  /// The whole file at `path`, when it is a regular file of at most 40 KiB;
  /// none for anything else, a file that cannot be opened or read, and a
  /// link, a folder, a FIFO or a device, which is refused without waiting on
  /// it.
  [[nodiscard]] virtual std::optional<std::vector<std::uint8_t>> Read(
      const std::string &path) = 0;

  /// The folder of the toolkit's own bundle, whose `icons/` folder holds the
  /// generic app icon (toolkit-parts R29).
  [[nodiscard]] virtual std::string GenericFolder() = 0;

  /// The folder of the icon theme, whose files `<name>-1x.pam` and
  /// `<name>-2x.pam` are the stock icons (file-libraries R31, R32).
  [[nodiscard]] virtual std::string ThemeFolder() = 0;

  /// The folder of the default icon theme, which a stock icon the theme lacks
  /// is read from.
  [[nodiscard]] virtual std::string DefaultThemeFolder() = 0;
};

/// The six ports, and the wait that joins them.
class Platform {
 public:
  Platform() = default;
  Platform(const Platform &) = delete;
  Platform &operator=(const Platform &) = delete;
  Platform(Platform &&) = delete;
  Platform &operator=(Platform &&) = delete;
  virtual ~Platform() = default;

  /// The connection to send on.
  [[nodiscard]] virtual Transport &Out() = 0;
  /// The clock.
  [[nodiscard]] virtual Clock &Time() = 0;
  /// The wake of a wait.
  [[nodiscard]] virtual Waker &Wakeup() = 0;
  /// The sealer of pixels.
  [[nodiscard]] virtual PixelSealer &Sealer() = 0;
  /// The reader of icon files.
  [[nodiscard]] virtual IconFiles &Icons() = 0;
  /// The sealer and mapper of text areas' text.
  [[nodiscard]] virtual TextMemory &Text() = 0;
  /// The maker of the text layout's fonts from the worker's theme.
  [[nodiscard]] virtual TextFontsMaker &Fonts() = 0;

  /// Returns at a message, at a wake, at a ready one of the descriptors
  /// `watched`, or at `deadline`, never before it when it is what ends the
  /// wait, with every whole message read and each ready watched descriptor
  /// named in `ready`.
  [[nodiscard]] virtual Received Wait(std::optional<TimePoint> deadline,
                                      const std::vector<int> &watched) = 0;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_PORTS_H_
