#include "menu_content.h"

#include <string>
#include <string_view>

namespace solibre::desktop {

namespace {

constexpr const char *kSystemTitle = "Solibre";

// The horizontal ellipsis, U+2026, as UTF-8.
constexpr const char *kSettingsTitle = "Settings\xE2\x80\xA6";

Item Separator() { return Item{kSeparatorItem, {}, false, {}}; }

std::string With(std::string_view verb, std::string_view name) {
  std::string title(verb);
  title += name;
  return title;
}

}  // namespace

Menu SystemMenu() {
  return Menu{kSystemTitle, {{kAboutItem, "About Solibre", true, {}}}};
}

Menu AppMenu(std::string_view name, bool handles_settings, bool not_responding,
             bool gone) {
  return Menu{std::string(name),
              {{kAboutItem, With("About ", name), !gone, {}},
               Separator(),
               {kSettingsItem, kSettingsTitle, handles_settings, "Super+,"},
               Separator(),
               {kQuitItem, With(not_responding ? "Force Quit " : "Quit ", name),
                true, "Super+Q"}}};
}

}  // namespace solibre::desktop
