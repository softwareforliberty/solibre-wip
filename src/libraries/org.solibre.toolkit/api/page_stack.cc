// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/page_stack.h>

#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <utility>

#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "parts.h"

namespace solibre::toolkit {

namespace {

constexpr std::size_t kMostPages = 64;

}  // namespace

PageStack::PageStack()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  detail::TabViewLook())) {
  NameClass("PageStack");
}

PageStack::~PageStack() { LeaveParent(); }

std::expected<std::reference_wrapper<Widget>, Error> PageStack::Place(
    std::unique_ptr<Widget> content) {
  if (pages_.size() >= kMostPages) {
    return std::unexpected(Error::kOutOfRange);
  }
  // A page is a column that fills the stack, its content filling it, so a
  // scroll view in a page gets the height.
  auto page = std::make_unique<Column>();
  [[maybe_unused]] const auto grown = page->SetGrow(1);
  [[maybe_unused]] const auto stretched = page->SetAlign(Align::kStretch);
  [[maybe_unused]] const auto filled = content->SetGrow(1);
  const auto placed = page->Add(std::move(content));
  if (!placed) {
    return std::unexpected(placed.error());
  }
  Widget &shown = placed->get();
  if (const auto joined = detail::Parts::Join(*this, *page); !joined) {
    return std::unexpected(joined.error());
  }
  pages_.push_back(page.get());
  held_.push_back(std::move(page));
  Show();
  return std::ref(shown);
}

std::expected<void, Error> PageStack::SetShown(std::size_t index) {
  if (index >= pages_.size()) {
    return std::unexpected(Error::kOutOfRange);
  }
  shown_ = index;
  Show();
  return {};
}

std::expected<void, Error> PageStack::ShowByUser(std::size_t index) {
  if (const auto shown = SetShown(index); !shown) {
    return shown;
  }
  // A copy: the handler may set another.
  if (const auto handler = on_shown_) {
    handler(index);
  }
  return {};
}

std::size_t PageStack::Shown() const { return shown_; }

std::size_t PageStack::Size() const { return pages_.size(); }

void PageStack::OnShown(std::function<void(std::size_t)> handler) {
  on_shown_ = std::move(handler);
}

void PageStack::WatchShown(std::function<void(std::size_t)> watcher) {
  watcher_ = std::move(watcher);
}

void PageStack::Show() {
  for (std::size_t index = 0; index < pages_.size(); ++index) {
    [[maybe_unused]] const auto hidden =
        detail::Parts::Hide(*pages_.at(index), index != shown_);
  }
  const auto watcher = watcher_;
  if (watcher) {
    watcher(shown_);
  }
}

}  // namespace solibre::toolkit
