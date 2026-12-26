#include "pages.h"

#include <vector>

namespace solibre::demo {

// The headers of the sidebar, as the spec's Demo window gives them.
namespace {
constexpr const char *kWidgets = "Widgets";
constexpr const char *kStructure = "Structure";
constexpr const char *kToolkit = "Toolkit";

// The pages under `Widgets`.
std::vector<PageSpec> WidgetPages() {
  return {
      {.id = PageId::kText,
       .title = "Text",
       .icon = "text",
       .header = kWidgets,
       .sections = {{"Label", {"Label"}},
                    {"Link", {"Link"}},
                    {"Text field", {"TextField"}},
                    {"Digits field", {"TextField"}},
                    {"Search field", {"SearchField"}},
                    {"Text area", {"TextArea"}}}},
      {.id = PageId::kControls,
       .title = "Controls",
       .icon = "controls",
       .header = kWidgets,
       .sections = {{"Button", {"Button"}},
                    {"Switch", {"Switch"}},
                    {"Checkbox", {"Checkbox"}},
                    {"Radio group", {"RadioGroup"}},
                    {"Select", {"Select"}},
                    {"Pop-up menu", {"PopUpMenu"}},
                    {"Progress bar", {"ProgressBar"}},
                    {"Tooltip", {"Tooltip"}}}},
      {.id = PageId::kCollections,
       .title = "Collections",
       .icon = "collections",
       .header = kWidgets,
       .sections = {{"List", {"List"}},
                    {"Grid", {"Grid"}},
                    {"Scroll view", {"ScrollView"}}}},
      {.id = PageId::kIcons,
       .title = "Icons & images",
       .icon = "icons",
       .header = kWidgets,
       .sections = {{"App icon", {"AppIcon"}},
                    {"Icon tile", {"IconTile"}},
                    {"Image", {"Image"}}}},
  };
}

// The pages under `Structure`.
std::vector<PageSpec> StructurePages() {
  return {
      {.id = PageId::kLayout,
       .title = "Layout",
       .icon = "layout",
       .header = kStructure,
       .sections = {{"Row", {"Row"}},
                    {"Column", {"Column"}},
                    {"Box", {"Box"}},
                    {"Corners and edges", {"Box"}},
                    {"Separator", {"Separator"}},
                    {"Card layout", {"CardLayout"}},
                    {"Gap", {}},
                    {"Align", {}},
                    {"Grow and shrink", {}}}},
      {.id = PageId::kWindowParts,
       .title = "Window parts",
       .icon = "window-parts",
       .header = kStructure,
       .sections = {{"Toolbar and short status bar", {"Toolbar", "StatusBar"}},
                    {"Full-width status bar (the default)", {"StatusBar"}},
                    {"Breadcrumb bar", {"BreadcrumbBar"}},
                    {"Menu bar", {"Menu", "MenuItem"}},
                    {"Tab view", {"TabView"}},
                    {"Sidebar",
                     {"SplitView", "PageStack", "SidebarList",
                      "StackSidebar"}}}},
      {.id = PageId::kWindows,
       .title = "Windows & dialogs",
       .icon = "windows",
       .header = kStructure,
       .sections = {{"Inspector", {"Inspector"}},
                    {"Options window", {"Options"}},
                    {"Prompt dialog", {"PromptDialog"}},
                    {"Message dialog", {"MessageDialog"}},
                    {"File chooser", {"FileChooser"}},
                    {"About window", {"AboutWindow"}}}},
  };
}

// The pages under `Toolkit`.
std::vector<PageSpec> ToolkitPages() {
  return {
      {.id = PageId::kBehavior,
       .title = "Behavior",
       .icon = "behavior",
       .header = kToolkit,
       .sections = {{"Freeze", {}},
                    {"Count", {"UndoStack"}},
                    {"Reflow", {}},
                    {"Linked label", {"Label"}},
                    {"Disabled container", {}}}},
  };
}

std::vector<PageSpec> AllPages() {
  std::vector<PageSpec> pages = WidgetPages();
  for (auto *more : {&StructurePages, &ToolkitPages}) {
    const std::vector<PageSpec> group = more();
    pages.insert(pages.end(), group.begin(), group.end());
  }
  return pages;
}
}  // namespace

const std::vector<PageSpec> &DemoPages() {
  static const std::vector<PageSpec> kPages = AllPages();
  return kPages;
}

}  // namespace solibre::demo
