#include "core/sidebar_modes.h"

#include <optional>
#include <utility>

namespace solibre::toolkit::detail {

namespace {

constexpr int kMostThreshold = 4096;

}  // namespace

bool SidebarModes::Set(const SidebarModeSetting &setting) {
  if (setting.kind == SidebarModeKind::kAuto &&
      (setting.narrow < 0 || setting.wide > kMostThreshold ||
       setting.narrow >= setting.wide)) {
    return false;
  }
  setting_ = setting;
  button_shown_.reset();
  opener_.reset();
  return true;
}

const SidebarModeSetting &SidebarModes::Setting() const { return setting_; }

std::optional<SidebarOpener> SidebarModes::SetWidth(int width) {
  const bool crossed = setting_.kind == SidebarModeKind::kAuto && width_ &&
                       Range(*width_) != Range(width);
  width_ = width;
  if (!crossed) {
    return std::nullopt;
  }
  button_shown_.reset();
  return std::exchange(opener_, std::nullopt);
}

int SidebarModes::Range(int width) const {
  if (width >= setting_.wide) {
    return 2;
  }
  return width >= setting_.narrow ? 1 : 0;
}

SidebarPaneMode SidebarModes::Natural() const {
  switch (setting_.kind) {
    case SidebarModeKind::kFull:
      return SidebarPaneMode::kFull;
    case SidebarModeKind::kCompact:
      return SidebarPaneMode::kCompact;
    case SidebarModeKind::kHidden:
      return SidebarPaneMode::kHidden;
    case SidebarModeKind::kAuto:
      break;
  }
  if (!width_ || *width_ >= setting_.wide) {
    return SidebarPaneMode::kFull;
  }
  return *width_ >= setting_.narrow ? SidebarPaneMode::kCompact
                                    : SidebarPaneMode::kHidden;
}

SidebarPaneMode SidebarModes::Shown() const {
  return button_shown_.value_or(Natural());
}

SidebarModeLook SidebarModes::Look() const {
  SidebarModeLook look;
  look.pane = Shown();
  look.overlay = opener_.has_value();
  look.mode_button = look.pane != SidebarPaneMode::kHidden || look.overlay;
  look.menu_button = look.pane == SidebarPaneMode::kHidden;
  return look;
}

std::optional<SidebarOpener> SidebarModes::OverlayOpener() const {
  return opener_;
}

SidebarPress SidebarModes::PressModeButton() {
  if (opener_) {
    // Inside an overlay it closes the overlay.
    opener_.reset();
    return {};
  }
  const SidebarPaneMode shown = Shown();
  if (shown == SidebarPaneMode::kHidden) {
    return {};
  }
  const bool to_compact = shown == SidebarPaneMode::kFull;
  const SidebarPaneMode other =
      to_compact ? SidebarPaneMode::kCompact : SidebarPaneMode::kFull;
  if (setting_.kind != SidebarModeKind::kAuto) {
    setting_.kind =
        to_compact ? SidebarModeKind::kCompact : SidebarModeKind::kFull;
    return {.tell = other, .focus_search = false};
  }
  if (shown == Natural() && shown == SidebarPaneMode::kCompact) {
    // At a medium width the full list opens over the content.
    opener_ = SidebarOpener::kModeButton;
    return {};
  }
  // In place: the other of full and compact, which the width's own mode ends.
  button_shown_ = other == Natural() ? std::nullopt : std::optional(other);
  return {};
}

SidebarPress SidebarModes::PressMenuButton() {
  if (Shown() == SidebarPaneMode::kHidden && !opener_) {
    opener_ = SidebarOpener::kMenuButton;
  }
  return {};
}

SidebarPress SidebarModes::PressSearchButton() {
  // The search button is in the strip, so only a compact pane has it.
  if (opener_ || Shown() != SidebarPaneMode::kCompact) {
    return {};
  }
  if (setting_.kind != SidebarModeKind::kAuto) {
    setting_.kind = SidebarModeKind::kFull;
    return {.tell = SidebarPaneMode::kFull, .focus_search = true};
  }
  if (button_shown_) {
    // The mode button showed the strip at a wide width: full again.
    button_shown_.reset();
  } else {
    opener_ = SidebarOpener::kSearchButton;
  }
  return {.tell = std::nullopt, .focus_search = true};
}

std::optional<SidebarOpener> SidebarModes::CloseOverlay() {
  return std::exchange(opener_, std::nullopt);
}

}  // namespace solibre::toolkit::detail
