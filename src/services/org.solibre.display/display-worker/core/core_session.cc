#include "core_session.h"

#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "drawing/theme.h"
#include "protocol/worker.h"

namespace solibre::display {
namespace {

namespace worker = protocol::worker;

constexpr double kScaleSteps = 256;

std::unexpected<std::string> Problem(std::string text) {
  return std::unexpected(std::move(text));
}

Variant VariantOf(worker::ThemeVariant variant) {
  return variant == worker::ThemeVariant::kDark ? Variant::kDark
                                                : Variant::kLight;
}

}  // namespace

std::string_view CoreSession::Missing() const {
  switch (wants_) {
    case Wants::kHello:
      return "expected hello";
    case Wants::kStart:
      return "expected start";
    case Wants::kTheme:
      return "expected theme";
    case Wants::kFont:
      return "expected font";
    case Wants::kDone:
      break;
  }
  return "unexpected message";
}

std::expected<std::optional<CoreHandshake>, std::string> CoreSession::OnMessage(
    worker::FromCore message) {
  if (const auto *hello = std::get_if<worker::Hello>(&message)) {
    return OnHello(*hello);
  }
  if (const auto *start = std::get_if<worker::Start>(&message);
      start != nullptr && wants_ == Wants::kStart) {
    session_ = start->session;
    handshake_.desktop = start->desktop;
    handshake_.bundle = start->bundle;
    handshake_.opening = start->opening;
    handshake_.theme_right = start->theme;
    handshake_.about = start->about;
    wants_ = Wants::kTheme;
    return std::nullopt;
  }
  if (const auto *screen = std::get_if<worker::Screen>(&message);
      screen != nullptr && wants_ == Wants::kTheme) {
    handshake_.screen_width = screen->width;
    handshake_.screen_height = screen->height;
    return std::nullopt;
  }
  if (auto *theme = std::get_if<worker::Theme>(&message);
      theme != nullptr && wants_ == Wants::kTheme) {
    return OnTheme(std::move(*theme));
  }
  if (auto *font = std::get_if<worker::Font>(&message);
      font != nullptr && wants_ == Wants::kFont) {
    return OnFont(std::move(*font));
  }
  return Problem(std::string(Missing()));
}

std::expected<std::optional<CoreHandshake>, std::string> CoreSession::OnHello(
    const worker::Hello &hello) {
  if (wants_ != Wants::kHello) {
    return Problem("unexpected hello");
  }
  if (!worker::Agree(hello)) {
    return Problem("no common version");
  }
  wants_ = first_ ? Wants::kStart : Wants::kTheme;
  return std::nullopt;
}

std::expected<std::optional<CoreHandshake>, std::string> CoreSession::OnTheme(
    worker::Theme theme) {
  auto text = output_->MapText(std::move(theme.text));
  if (!text) {
    return Problem("theme: " + text.error());
  }
  auto parsed = LoadTheme(*text);
  if (!parsed) {
    return Problem("theme: " + parsed.error().text);
  }
  const std::size_t files = FontFiles(*parsed).size();
  if (files != theme.fonts) {
    return Problem("theme says " + std::to_string(theme.fonts) +
                   " fonts but names " + std::to_string(files) + " files");
  }
  handshake_.theme = *std::move(parsed);
  handshake_.theme_text = *std::move(text);
  handshake_.variant = VariantOf(theme.variant);
  handshake_.scale = theme.scale / kScaleSteps;
  fonts_wanted_ = files;
  wants_ = Wants::kFont;
  return std::nullopt;
}

std::expected<std::optional<CoreHandshake>, std::string> CoreSession::OnFont(
    worker::Font font) {
  handshake_.fonts.push_back(std::move(font.font));
  if (handshake_.fonts.size() < fonts_wanted_) {
    return std::nullopt;
  }
  wants_ = Wants::kDone;
  return std::move(handshake_);
}

}  // namespace solibre::display
