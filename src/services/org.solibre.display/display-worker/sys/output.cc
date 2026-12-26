#include "sys/output.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "core/scene_tree.h"
#include "core/window_buffers.h"
#include "core/worker_output.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/text_rope.h"
#include "shared/sealed.h"
#include "shared/transport.h"
#include "sys/process.h"
#include "text/descriptor_fonts.h"
#include "text/fonts.h"

namespace solibre::display {

namespace {

constexpr std::size_t kBytesPerPixel = sizeof(std::uint32_t);

// What shapes text before a theme's fonts are open: nothing.
class NoText final : public TextShaper {
 public:
  GlyphRun Shape([[maybe_unused]] FontId font,
                 [[maybe_unused]] std::string_view text) override {
    return {};
  }
  [[nodiscard]] std::size_t FallbackCount() const override { return 0; }
  bool Covers([[maybe_unused]] FaceRef face,
              [[maybe_unused]] char32_t code_point) override {
    return false;
  }
  FontMetrics Metrics([[maybe_unused]] FontId font) override { return {}; }
  ShapedRun ShapeRun([[maybe_unused]] FaceRef face,
                     [[maybe_unused]] std::string_view text,
                     [[maybe_unused]] Direction direction,
                     [[maybe_unused]] Script script) override {
    return {};
  }
};

// Encodes any message and gives the packet; an encoder's refusal of a message
// our own code built is a bug, so the message is dropped. Only the core side
// says it (`ToCore`): the app's messages are dropped silently. A message
// holding a descriptor of its own, which its receive form can't lend, has no
// packet from that form: it is sent in its `Out` form.
template <typename Message>
std::optional<Outgoing> Packet(const Message &message) {
  if constexpr (requires { Encode(message); }) {
    auto encoded = Encode(message);
    if (!encoded) {
      return std::nullopt;
    }
    return *std::move(encoded);
  } else {
    return std::nullopt;
  }
}

// Whether the message is one of a menu set.
template <typename Message>
inline constexpr bool kIsMenuMessage =
    std::is_same_v<std::remove_cvref_t<Message>,
                   protocol::worker::MenusBegin> ||
    std::is_same_v<std::remove_cvref_t<Message>, protocol::worker::Menu> ||
    std::is_same_v<std::remove_cvref_t<Message>, protocol::worker::MenusEnd>;

}  // namespace

std::expected<bool, std::string> Output::ToCore(const ToCoreMessage &message) {
  return std::visit(
      [this](const auto &concrete) -> std::expected<bool, std::string> {
        const auto packet = Encode(concrete);
        if (!packet) {
          // A refusal is a bug in our own message: it is said once, and the
          // worker never sends it again (debug-popup-kills-worker R6).
          PrintLine("display-worker: cannot send " + packet.error().problem);
          return std::unexpected(packet.error().problem);
        }
        // A menu set is the one thing the worker sends again, so it is
        // not waited for (desktop R22); everything else waits (R6).
        if constexpr (kIsMenuMessage<decltype(concrete)>) {
          return core_->TrySend(*packet);
        } else {
          core_->Send(*packet);
          return true;
        }
      },
      message);
}

bool Output::SendToApp(const std::optional<Outgoing> &packet) {
  // A message for an app that is gone, or one our own encoder refused, is
  // dropped, with nothing to wait for. A full connection is the one case of a
  // message not taken: `AppOutbox` decides what to keep (R6).
  if (!packet || !app_.Valid()) {
    return true;
  }
  const auto sent = Send(app_.Get(), *packet);
  return sent.has_value() || sent.error() != EAGAIN;
}

bool Output::ToApp(const protocol::app::FromWorker &message) {
  return std::visit(
      [this](const auto &concrete) { return SendToApp(Packet(concrete)); },
      message);
}

bool Output::ToApp(const protocol::app::AreaEditedOut &message) {
  return SendToApp(Packet(message));
}

std::expected<protocol::app::Memfd, int> Output::SealAreaText(
    const scene::TextRope &text) {
  std::vector<std::string_view> pieces;
  text.ForEachChunk(0, text.Size(), [&pieces](std::string_view piece) {
    pieces.push_back(piece);
  });
  auto sealed = SealPieces(pieces);
  if (!sealed) {
    return std::unexpected(sealed.error());
  }
  protocol::app::Memfd memfd;
  memfd.fd = *std::move(sealed);
  memfd.bytes = text.Size();
  return memfd;
}

std::expected<std::string, std::string> Output::MapText(
    protocol::worker::Memfd &&text) {
  // The descriptor closes once the text is copied out.
  const protocol::worker::Memfd taken = std::move(text);
  const auto mapped =
      MapSealed(taken.fd.Get(), taken.bytes, Protection::kRead, kSealWrite);
  if (!mapped) {
    return std::unexpected(mapped.error());
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return std::string(reinterpret_cast<const char *>(mapped->Data()),
                     mapped->Size());
}

std::expected<SurfacePixels, std::string> Output::MapPixels(
    protocol::app::Memfd &&pixels, int width, int height, int stride) {
  // The descriptor closes once the rows are copied out.
  const protocol::app::Memfd taken = std::move(pixels);
  const auto columns = static_cast<std::size_t>(width);
  const auto rows = static_cast<std::size_t>(height);
  const auto step = static_cast<std::size_t>(stride);
  // The scene's own rules judge the size; this only keeps the copy within
  // the memory the descriptor holds.
  if (width < 1 || height < 1 || step < columns * kBytesPerPixel) {
    return std::unexpected("surface size is not one its pixels can have");
  }
  const std::size_t needed = ((rows - 1) * step) + (columns * kBytesPerPixel);
  if (taken.bytes < needed) {
    return std::unexpected("surface pixels are fewer than its size says");
  }
  // The memfd must hold all the bytes the message says, not only the rows.
  const auto mapped =
      MapSealed(taken.fd.Get(), taken.bytes, Protection::kRead, kNoSeals);
  if (!mapped) {
    return std::unexpected(mapped.error());
  }
  auto copy = std::make_shared<std::vector<std::uint32_t>>(columns * rows);
  const std::span<const std::byte> bytes(mapped->Data(), mapped->Size());
  const std::span<std::uint32_t> out(*copy);
  for (std::size_t row = 0; row < rows; ++row) {
    const auto source = bytes.subspan(row * step, columns * kBytesPerPixel);
    std::memcpy(out.subspan(row * columns, columns).data(), source.data(),
                source.size());
  }
  return SurfacePixels(std::move(copy));
}

std::expected<MappedText, std::string> Output::MapAreaText(
    protocol::app::Memfd &&text) {
  // The descriptor closes once the text is mapped; the mapping stays.
  const protocol::app::Memfd taken = std::move(text);
  if (taken.bytes == 0) {
    return MappedText{};
  }
  auto mapped = MapSealed(taken.fd.Get(), static_cast<std::size_t>(taken.bytes),
                          Protection::kRead, kSealWrite);
  if (!mapped) {
    return std::unexpected(mapped.error());
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const std::string_view bytes(reinterpret_cast<const char *>(mapped->Data()),
                               mapped->Size());
  return MappedText{std::make_shared<const Mapping>(*std::move(mapped)), bytes};
}

std::expected<void, std::string> Output::UseTheme(
    const Theme &theme, double scale, std::vector<kit::UniqueFd> &&fonts) {
  // The old fonts read the old files, so they go first.
  fonts_.reset();
  files_ = std::make_unique<DescriptorFonts>(std::move(fonts));
  auto loaded = Fonts::Load(theme, scale, *files_);
  if (!loaded) {
    const FontError &error = loaded.error();
    return std::unexpected("font " + error.token + ": " + error.path + ": " +
                           error.reason);
  }
  fonts_.emplace(*std::move(loaded));
  return {};
}

bool Output::SendTheme(std::string_view text,
                       protocol::app::ThemeVariant variant) {
  if (!files_ || text.empty()) {
    return false;
  }
  const std::array<std::string_view, 1> pieces{text};
  auto sealed = SealPieces(pieces);
  if (!sealed) {
    return false;
  }
  const auto count = static_cast<std::uint8_t>(files_->Count());
  const protocol::app::TextThemeOut theme{
      {sealed->Get(), text.size()}, variant, count};
  // The sealed text and the font files are only borrowed while each is sent.
  if (!SendToApp(Packet(theme))) {
    return false;
  }
  for (std::size_t file = 0; file < files_->Count(); ++file) {
    const protocol::app::TextFontOut font{files_->Descriptor(file)};
    if (!SendToApp(Packet(font))) {
      return false;
    }
  }
  return true;
}

TextShaper &Output::Shaper() {
  static NoText none;
  return fonts_ ? static_cast<TextShaper &>(*fonts_) : none;
}

std::expected<BufferId, int> Output::MakeBuffer(int width, int height) {
  auto made = buffers_->Make(width, height);
  if (!made) {
    PrintLine("display-worker: " + FailureText("make a buffer", made.error()));
  }
  return made;
}

void Output::SendBuffer(BufferId buffer, WindowId window) {
  buffers_->Send(buffer, window);
}

void Output::DropBuffer(BufferId buffer) { buffers_->Drop(buffer); }

void Output::Draw(BufferId buffer, const DrawList &list, const Region &region) {
  if (PixelTarget *target = buffers_->Target(buffer)) {
    renderer_.Render(list, region, *target);
  }
}

std::int64_t Output::Now() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

}  // namespace solibre::display
