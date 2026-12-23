// The demo window's table of pages (toolkit-showcase R28, R30, Demo window):
// one source for the sidebar and for the coverage test. Pure.
#ifndef SOLIBRE_DEMO_CORE_PAGES_H_
#define SOLIBRE_DEMO_CORE_PAGES_H_

#include <string>
#include <vector>

namespace solibre::demo {

/// A section of a page: the child row's title and the class names it shows,
/// which a search of the sidebar matches.
struct SectionSpec {
  std::string title;
  std::vector<std::string> keywords;
};

/// Which page of the demo a `PageSpec` is, so each is built by name, not by
/// its place in the table.
enum class PageId : unsigned char {
  kText,
  kControls,
  kCollections,
  kIcons,
  kLayout,
  kWindowParts,
  kWindows,
  kBehavior,
};

/// A page: which it is, its row's title, its icon in the demo's bundle, the
/// header its row sits under, and its sections in order. The page's own
/// heading and its section headings are these titles, and nothing else.
struct PageSpec {
  PageId id;
  std::string title;
  std::string icon;
  std::string header;
  std::vector<SectionSpec> sections;
};

/// The eight pages in sidebar order.
[[nodiscard]] const std::vector<PageSpec> &DemoPages();

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_CORE_PAGES_H_
