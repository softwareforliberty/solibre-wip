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
       .sections = {{.title = "Label", .keywords = {"Label"}},
                    {.title = "Link", .keywords = {"Link"}},
                    {.title = "Text field", .keywords = {"TextField"}},
                    {.title = "Digits field", .keywords = {"TextField"}},
                    {.title = "Search field", .keywords = {"SearchField"}},
                    {.title = "Text area", .keywords = {"TextArea"}}}},
      {.id = PageId::kControls,
       .title = "Controls",
       .icon = "controls",
       .header = kWidgets,
       .sections = {{.title = "Button", .keywords = {"Button"}},
                    {.title = "Switch", .keywords = {"Switch"}},
                    {.title = "Checkbox", .keywords = {"Checkbox"}},
                    {.title = "Radio group", .keywords = {"RadioGroup"}},
                    {.title = "Select", .keywords = {"Select"}},
                    {.title = "Slider", .keywords = {"Slider"}},
                    {.title = "Pop-up menu", .keywords = {"PopUpMenu"}},
                    {.title = "Progress bar", .keywords = {"ProgressBar"}},
                    {.title = "Number field", .keywords = {"NumberField"}},
                    {.title = "Tooltip", .keywords = {"Tooltip"}}}},
      {.id = PageId::kCollections,
       .title = "Collections",
       .icon = "collections",
       .header = kWidgets,
       .sections = {{.title = "List", .keywords = {"List"}},
                    {.title = "Grid", .keywords = {"Grid"}},
                    {.title = "Scroll view", .keywords = {"ScrollView"}}}},
      {.id = PageId::kIcons,
       .title = "Icons & images",
       .icon = "icons",
       .header = kWidgets,
       .sections = {{.title = "App icon", .keywords = {"AppIcon"}},
                    {.title = "Icon tile", .keywords = {"IconTile"}},
                    {.title = "Image", .keywords = {"Image"}},
                    {.title = "Pointer area", .keywords = {"PointerArea"}}}},
  };
}

// The pages under `Structure`.
std::vector<PageSpec> StructurePages() {
  return {
      {.id = PageId::kLayout,
       .title = "Layout",
       .icon = "layout",
       .header = kStructure,
       .sections = {{.title = "Row", .keywords = {"Row"}},
                    {.title = "Column", .keywords = {"Column"}},
                    {.title = "Box", .keywords = {"Box"}},
                    {.title = "Corners and edges", .keywords = {"Box"}},
                    {.title = "Separator", .keywords = {"Separator"}},
                    {.title = "Card layout", .keywords = {"CardLayout"}},
                    {.title = "Gap", .keywords = {}},
                    {.title = "Align", .keywords = {}},
                    {.title = "Grow and shrink", .keywords = {}},
                    {.title = "Group box", .keywords = {"GroupBox"}},
                    {.title = "Collapsible section",
                     .keywords = {"CollapsibleSection"}}}},
      {.id = PageId::kWindowParts,
       .title = "Window parts",
       .icon = "window-parts",
       .header = kStructure,
       .sections = {{.title = "Toolbar and short status bar",
                     .keywords = {"Toolbar", "StatusBar"}},
                    {.title = "Full-width status bar (the default)",
                     .keywords = {"StatusBar"}},
                    {.title = "Breadcrumb bar", .keywords = {"BreadcrumbBar"}},
                    {.title = "Menu bar", .keywords = {"Menu", "MenuItem"}},
                    {.title = "Tab view", .keywords = {"TabView"}},
                    {.title = "Sidebar",
                     .keywords = {"SplitView", "PageStack", "SidebarList",
                                  "StackSidebar"}}}},
      {.id = PageId::kWindows,
       .title = "Windows & dialogs",
       .icon = "windows",
       .header = kStructure,
       .sections = {{.title = "Inspector", .keywords = {"Inspector"}},
                    {.title = "Options window", .keywords = {"Options"}},
                    {.title = "Prompt dialog", .keywords = {"PromptDialog"}},
                    {.title = "Message dialog", .keywords = {"MessageDialog"}},
                    {.title = "File chooser", .keywords = {"FileChooser"}},
                    {.title = "About window", .keywords = {"AboutWindow"}},
                    {.title = "Input dialog", .keywords = {"InputDialog"}},
                    {.title = "Progress dialog",
                     .keywords = {"ProgressDialog"}}}},
  };
}

// The pages under `Toolkit`.
std::vector<PageSpec> ToolkitPages() {
  return {
      {.id = PageId::kBehavior,
       .title = "Behavior",
       .icon = "behavior",
       .header = kToolkit,
       .sections = {{.title = "Freeze", .keywords = {}},
                    {.title = "Count", .keywords = {"UndoStack"}},
                    {.title = "Reflow", .keywords = {}},
                    {.title = "Linked label", .keywords = {"Label"}},
                    {.title = "Disabled container", .keywords = {}}}},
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
