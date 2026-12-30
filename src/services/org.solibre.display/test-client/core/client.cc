#include "client.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "protocol/app.h"

// The numbers are the boxes of the spec's Test client window, the swatch's
// colours, and the bytes of UTF-8 and of the control characters.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::display {
namespace {

namespace app = protocol::app;

constexpr std::size_t kMaxTitle = 64;

constexpr std::int32_t kWidth = 320;
constexpr std::int32_t kHeight = 200;
constexpr std::uint32_t kBackSpace = 0xFF08;
constexpr std::size_t kMaxTyped = 32;
constexpr std::uint32_t kColumn = 16;
constexpr std::array<std::uint32_t, 4> kSwatchColours = {0xE04040, 0x40A040,
                                                         0x4060E0, 0x202020};

// An item at its place in its parent, as version 1 placed it: every other
// property keeps its starting value.
void PlaceItem(app::Item &item, std::int32_t x, std::int32_t y,
               std::int32_t width, std::int32_t height) {
  item.x = x;
  item.y = y;
  item.width = width;
  item.height = height;
}

// A text node's properties, at its place in its parent.
app::SetText TextNode(std::uint32_t node, std::int32_t x, std::int32_t y,
                      std::int32_t width, std::int32_t height, std::string text,
                      std::string colour,
                      app::TextAlign align = app::TextAlign::kStart) {
  app::SetText message;
  message.window = kWindow;
  message.node = node;
  PlaceItem(message.item, x, y, width, height);
  message.text = std::move(text);
  message.font = "font.body";
  message.colour = std::move(colour);
  message.align = align;
  return message;
}

// A box node's place in its parent; the caller says its look.
app::SetBox BoxNode(std::uint32_t node, std::int32_t x, std::int32_t y,
                    std::int32_t width, std::int32_t height) {
  app::SetBox message;
  message.window = kWindow;
  message.node = node;
  PlaceItem(message.item, x, y, width, height);
  return message;
}

app::NodeAdd Add(std::uint32_t node, std::uint32_t parent, app::NodeKind kind) {
  return app::NodeAdd{.window = kWindow,
                      .node = node,
                      .parent = parent,
                      .kind = kind,
                      .row = 0,
                      .before = 0};
}

app::SetBox ButtonBox(std::uint32_t clicks) {
  app::SetBox box = BoxNode(kButton, 16, 56, 120, 36);
  box.container.fill = clicks % 2 == 0 ? "button.fill" : "button.fill.pressed";
  box.container.radius = "button.radius";
  return box;
}

app::SetText CountText(std::uint32_t clicks) {
  return TextNode(kCount, 152, 62, 152, 24, "Clicks: " + std::to_string(clicks),
                  "text.secondary");
}

app::SetText FieldText(const std::string &typed) {
  return TextNode(kFieldText, 8, 6, 272, 24, typed, "text.body");
}

// Whether the byte starts a code point rather than continues one.
bool StartsCodePoint(char byte) {
  return (static_cast<unsigned char>(byte) & 0xC0U) != 0x80U;
}

std::size_t CodePoints(std::string_view text) {
  return static_cast<std::size_t>(std::ranges::count_if(text, StartsCodePoint));
}

// Whether the text has a code point below U+0020 or from U+007F to U+009F.
bool HasControl(std::string_view text) {
  for (std::size_t i = 0; i < text.size(); ++i) {
    const auto byte = static_cast<unsigned char>(text[i]);
    const bool c1 = byte == 0xC2 && i + 1 < text.size() &&
                    static_cast<unsigned char>(text[i + 1]) >= 0x80 &&
                    static_cast<unsigned char>(text[i + 1]) <= 0x9F;
    if (byte < 0x20 || byte == 0x7F || c1) {
      return true;
    }
  }
  return false;
}

// The text cut after its first `limit` code points.
std::string_view FirstCodePoints(std::string_view text, std::size_t limit) {
  std::size_t seen = 0;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (StartsCodePoint(text[i]) && seen++ == limit) {
      return text.substr(0, i);
    }
  }
  return text;
}

// The text without its last code point.
void DropLastCodePoint(std::string &text) {
  while (!text.empty()) {
    const char last = text.back();
    text.pop_back();
    if (StartsCodePoint(last)) {
      return;
    }
  }
}

}  // namespace

std::vector<std::uint32_t> SwatchPixels() {
  std::vector<std::uint32_t> pixels;
  pixels.reserve(static_cast<std::size_t>(kSwatchWidth) * kSwatchHeight);
  for (int row = 0; row < kSwatchHeight; ++row) {
    for (int column = 0; column < kSwatchWidth; ++column) {
      pixels.push_back(
          kSwatchColours.at(static_cast<std::size_t>(column) / kColumn));
    }
  }
  return pixels;
}

Client::Client(std::string title, int swatch_fd)
    : title_(std::move(title)), swatch_fd_(swatch_fd) {}

std::vector<ClientMessage> Client::Window() const {
  std::vector<ClientMessage> messages;
  // Fixed in size, its size the minimum (R9).
  messages.emplace_back(app::CreateWindow{.window = kWindow,
                                          .title = title_,
                                          .width = kWidth,
                                          .height = kHeight,
                                          .min_width = kWidth,
                                          .min_height = kHeight,
                                          .resizable = false});
  app::SetBox root = BoxNode(0, 0, 0, kWidth, kHeight);
  root.container.fill = "card.fill";
  messages.emplace_back(root);

  messages.emplace_back(Add(kHeading, 0, app::NodeKind::kText));
  messages.emplace_back(TextNode(kHeading, 16, 16, 288, 24,
                                 "Hello from " + title_, "text.title"));

  messages.emplace_back(Add(kButton, 0, app::NodeKind::kBox));
  messages.emplace_back(ButtonBox(clicks_));
  messages.emplace_back(Add(kButtonText, kButton, app::NodeKind::kText));
  messages.emplace_back(TextNode(kButtonText, 0, 0, 120, 36, "Click",
                                 "button.text", app::TextAlign::kCentre));
  messages.emplace_back(Add(kButtonRegion, 0, app::NodeKind::kRegion));
  app::SetRegion region;
  region.window = kWindow;
  region.node = kButtonRegion;
  PlaceItem(region.item, 16, 56, 120, 36);
  messages.emplace_back(region);

  messages.emplace_back(Add(kCount, 0, app::NodeKind::kText));
  messages.emplace_back(CountText(clicks_));

  messages.emplace_back(Add(kField, 0, app::NodeKind::kBox));
  app::SetBox field = BoxNode(kField, 16, 108, 288, 36);
  field.container.fill = "field.fill";
  field.container.border = "field.border";
  field.container.border_width = 1;
  field.container.radius = "field.radius";
  messages.emplace_back(field);
  messages.emplace_back(Add(kFieldText, kField, app::NodeKind::kText));
  messages.emplace_back(FieldText(typed_));

  messages.emplace_back(Add(kSwatch, 0, app::NodeKind::kSurface));
  app::SetSurfaceOut swatch;
  swatch.window = kWindow;
  swatch.node = kSwatch;
  PlaceItem(swatch.item, 240, 152, kSwatchWidth, kSwatchHeight);
  swatch.pixels = {.fd = swatch_fd_,
                   .bytes = static_cast<std::uint32_t>(kSwatchBytes)};
  swatch.pixel_width = kSwatchWidth;
  swatch.pixel_height = kSwatchHeight;
  swatch.stride = kSwatchWidth * sizeof(std::uint32_t);
  messages.emplace_back(swatch);

  messages.emplace_back(app::Commit{});
  return messages;
}

ClientStep Client::OnKey(const app::Key &key) {
  ClientStep step;
  if (key.window != kWindow || !key.pressed) {
    return step;
  }
  if (key.keysym == kBackSpace) {
    if (typed_.empty()) {
      return step;
    }
    DropLastCodePoint(typed_);
  } else if (key.text.empty() || HasControl(key.text) ||
             CodePoints(typed_) >= kMaxTyped) {
    return step;
  } else {
    typed_ += FirstCodePoints(key.text, kMaxTyped - CodePoints(typed_));
  }
  step.send.emplace_back(FieldText(typed_));
  step.send.emplace_back(app::Commit{});
  return step;
}

ClientStep Client::OnSession(const app::Session &session) const {
  ClientStep step;
  step.send.emplace_back(app::Hello{.min_version = app::kMinVersion,
                                    .max_version = app::kMaxVersion});
  step.send.emplace_back(app::Join{session.session});
  std::vector<ClientMessage> window = Window();
  std::ranges::move(window, std::back_inserter(step.send));
  return step;
}

std::optional<std::string> TitleOf(std::span<const char *const> arguments) {
  if (arguments.size() != 2) {
    return std::nullopt;
  }
  const std::string_view title = arguments[1];
  if (title.empty() || title.size() > kMaxTitle) {
    return std::nullopt;
  }
  return std::string(title);
}

ClientStep Client::OnRegion(const app::Region &region) {
  ClientStep step;
  if (region.window != kWindow || region.region != kButtonRegion ||
      region.kind != app::RegionKind::kClicked) {
    return step;
  }
  ++clicks_;
  step.send.emplace_back(CountText(clicks_));
  step.send.emplace_back(ButtonBox(clicks_));
  step.send.emplace_back(app::Commit{});
  return step;
}

ClientStep Client::OnPing(const app::Ping &ping) {
  ClientStep step;
  step.send.emplace_back(app::Pong{ping.serial});
  return step;
}

ClientStep Client::Handle(const app::FromWorker &message) {
  ClientStep step;
  const bool first = !std::exchange(heard_, true);
  if (first && !std::holds_alternative<app::Hello>(message)) {
    step.exit = 1;
    step.problem = "expected hello";
    return step;
  }
  if (const auto *hello = std::get_if<app::Hello>(&message)) {
    return OnHello(*hello);
  }
  if (const auto *session = std::get_if<app::Session>(&message)) {
    return OnSession(*session);
  }
  if (const auto *region = std::get_if<app::Region>(&message)) {
    return OnRegion(*region);
  }
  if (const auto *key = std::get_if<app::Key>(&message)) {
    return OnKey(*key);
  }
  if (const auto *ping = std::get_if<app::Ping>(&message)) {
    return OnPing(*ping);
  }
  if (const auto *close = std::get_if<app::Close>(&message)) {
    return OnClose(*close);
  }
  return step;
}

ClientStep Client::OnHello(const app::Hello &hello) {
  ClientStep step;
  if (!app::Agree(hello)) {
    step.exit = 1;
    step.problem = "no common version";
  }
  return step;
}

// The close button of the window ends the client, which destroys it first.
ClientStep Client::OnClose(const app::Close &close) {
  ClientStep step;
  if (close.window == kWindow) {
    step.send.emplace_back(app::DestroyWindow{kWindow});
    step.send.emplace_back(app::Commit{});
    step.exit = 0;
  }
  return step;
}

}  // namespace solibre::display
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
