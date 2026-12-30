#include "menu_content.h"

#include <string>
#include <string_view>

namespace solibre::desktop {

namespace {

constexpr const char *kSystemTitle = "Solibre";

// The horizontal ellipsis, U+2026, as UTF-8.
constexpr const char *kSettingsTitle = "Settings\xE2\x80\xA6";

Item Separator() {
  return Item{
      .id = kSeparatorItem, .title = {}, .enabled = false, .shortcut = {}};
}

std::string With(std::string_view verb, std::string_view name) {
  std::string title(verb);
  title += name;
  return title;
}

}  // namespace

Menu SystemMenu() {
  return Menu{.title = kSystemTitle,
              .items = {{.id = kAboutItem,
                         .title = "About Solibre",
                         .enabled = true,
                         .shortcut = {}}}};
}

Menu AppMenu(std::string_view name, bool handles_settings, bool not_responding,
             bool gone) {
  return Menu{
      .title = std::string(name),
      .items = {{.id = kAboutItem,
                 .title = With("About ", name),
                 .enabled = !gone,
                 .shortcut = {}},
                Separator(),
                {.id = kSettingsItem,
                 .title = kSettingsTitle,
                 .enabled = handles_settings,
                 .shortcut = "Super+,"},
                Separator(),
                {.id = kQuitItem,
                 .title = With(not_responding ? "Force Quit " : "Quit ", name),
                 .enabled = true,
                 .shortcut = "Super+Q"}}};
}

}  // namespace solibre::desktop
