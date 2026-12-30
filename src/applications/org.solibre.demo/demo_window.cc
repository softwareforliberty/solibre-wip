#include "demo_window.h"

#include <cstddef>
#include <expected>
#include <memory>
#include <utility>
#include <vector>

// jscpd:ignore-start (the demo names the toolkit headers it uses)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/page_stack.h>
#include <solibre/toolkit/scroll_view.h>
#include <solibre/toolkit/sidebar_list.h>
#include <solibre/toolkit/split_view.h>
#include <solibre/toolkit/stack_sidebar.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/pages.h"
#include "demo_result.h"
#include "pages/behavior_page.h"
#include "pages/chooser_maker.h"
#include "pages/collections_page.h"
#include "pages/controls_page.h"
#include "pages/icons_page.h"
#include "pages/layout_page.h"
#include "pages/page_host.h"
#include "pages/section.h"
#include "pages/text_page.h"
#include "pages/window_parts_page.h"
#include "pages/windows_page.h"

// The numbers are the demo window's own, as the spec gives them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

constexpr toolkit::Size kWindowSize{.width = 900, .height = 640};
constexpr toolkit::Size kWindowMinimum{.width = 360, .height = 480};
constexpr int kNarrow = 520;
constexpr int kWide = 720;

// Builds the page `spec` names, with the titles the table gives it.
Result<BuiltPage> BuildPage(const PageSpec &spec,
                            const std::shared_ptr<PageHost> &host,
                            ChooserMaker &choosers) {
  switch (spec.id) {
    case PageId::kText:
      return BuildTextPage(spec, *host);
    case PageId::kControls:
      return BuildControlsPage(spec, host);
    case PageId::kCollections:
      return BuildCollectionsPage(spec, *host);
    case PageId::kIcons:
      return BuildIconsPage(spec, *host);
    case PageId::kLayout:
      return BuildLayoutPage(spec, *host);
    case PageId::kWindowParts:
      return BuildWindowPartsPage(spec, host);
    case PageId::kWindows:
      return BuildWindowsPage(spec, host, choosers);
    case PageId::kBehavior:
      break;
  }
  return BuildBehaviorPage(spec, host);
}

// The sidebar's row for page `index` of the table, with a child row for each
// of its sections, which scrolls the page `view` to the section's heading.
toolkit::SidebarPage SidebarPageOf(const PageSpec &spec, BuiltPage &built,
                                   toolkit::ScrollView &view) {
  toolkit::SidebarPage page{.title = spec.title,
                            .icon = toolkit::RowIcon::Bundle(spec.icon),
                            .header = spec.header,
                            .keywords = {},
                            .children = {}};
  page.children.reserve(spec.sections.size());
  for (std::size_t at = 0; at < spec.sections.size(); ++at) {
    const SectionSpec &section = spec.sections.at(at);
    page.children.push_back(
        toolkit::SidebarSection{.title = section.title,
                                .keywords = section.keywords,
                                .view = view,
                                .target = *built.targets.at(at)});
  }
  return page;
}

}  // namespace

std::expected<std::unique_ptr<DemoWindow>, toolkit::Error> DemoWindow::Make(
    toolkit::Application &application, ChooserMaker &choosers, Sleep sleep) {
  // The constructor is private, so make_unique cannot call it.
  std::unique_ptr<DemoWindow> demo(new DemoWindow());
  if (const auto built = demo->Build(application, choosers, std::move(sleep));
      !built) {
    return std::unexpected(built.error());
  }
  return demo;
}

Result<void> DemoWindow::Build(toolkit::Application &application,
                               ChooserMaker &choosers, Sleep sleep) {
  const auto made = application.CreateWindow("Toolkit Demo", kWindowSize,
                                             {.minimum = kWindowMinimum});
  if (!made) {
    return std::unexpected(made.error());
  }
  window_ = &made->get();
  // The window's own stack, which its fields join before they are made.
  static_cast<void>(window_->UndoStack());
  host_ = std::make_shared<PageHost>(application, *window_, std::move(sleep));
  const auto split =
      window_->SetContent(std::make_unique<toolkit::SplitView>());
  if (!split) {
    return std::unexpected(split.error());
  }
  content_ = &split->get();
  const auto stack =
      split->get().SetContent(std::make_unique<toolkit::PageStack>());
  if (!stack) {
    return std::unexpected(stack.error());
  }
  stack_ = &stack->get();
  if (const auto set = toolkit::All(
          {stack->get().SetGrow(1),
           stack->get().SetAlignSelf(toolkit::AlignSelf::kStretch)});
      !set) {
    return std::unexpected(set.error());
  }
  const std::vector<PageSpec> &table = DemoPages();
  std::vector<BuiltPage> built;
  std::vector<toolkit::ScrollView *> views;
  built.reserve(table.size());
  for (const PageSpec &spec : table) {
    auto page = BuildPage(spec, host_, choosers);
    if (!page) {
      return std::unexpected(page.error());
    }
    const auto added = stack->get().AddPage(std::move(page->view));
    if (!added) {
      return std::unexpected(added.error());
    }
    pages_.push_back(&added->get());
    views.push_back(&added->get());
    built.push_back(std::move(*page));
  }
  return AttachSidebar(application, split->get(), stack->get(), built, views);
}

Result<void> DemoWindow::AttachSidebar(
    toolkit::Application &application, toolkit::SplitView &split,
    toolkit::PageStack &stack, std::vector<BuiltPage> &built,
    const std::vector<toolkit::ScrollView *> &views) {
  const auto sidebar = toolkit::StackSidebar::Attach(application, split, stack);
  if (!sidebar) {
    return std::unexpected(sidebar.error());
  }
  const std::vector<PageSpec> &table = DemoPages();
  for (std::size_t index = 0; index < table.size(); ++index) {
    if (const auto set = sidebar->get().SetPage(
            index,
            SidebarPageOf(table.at(index), built.at(index), *views.at(index)));
        !set) {
      return std::unexpected(set.error());
    }
  }
  toolkit::Application *const app = &application;
  sidebar->get().SetSearch(true);
  if (const auto set = toolkit::All(
          {sidebar->get().AddFooterAction(
               "About", toolkit::RowIcon::Bundle("about"),
               [app] { toolkit::Ignore(app->ShowAbout()); }),
           sidebar->get().SetMode(toolkit::SidebarMode::Auto(kNarrow, kWide))});
      !set) {
    return std::unexpected(set.error());
  }
  host_->SetSidebar(&sidebar->get());
  const std::shared_ptr<PageHost> host = host_;
  window_->OnClose([host] {
    host->Closed();
    return true;
  });
  return {};
}

const toolkit::Widget &DemoWindow::Content() const { return *content_; }

const toolkit::Widget *DemoWindow::Page(std::size_t index) const {
  return index < pages_.size() ? pages_.at(index) : nullptr;
}

Result<void> DemoWindow::ShowPage(std::size_t index) {
  return stack_->SetShown(index);
}

std::size_t DemoWindow::Shown() const { return stack_->Shown(); }

toolkit::SidebarMode DemoWindow::SidebarMode() const {
  return host_->Sidebar()->Mode();
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
