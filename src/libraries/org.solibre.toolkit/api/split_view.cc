// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/split_view.h>

#include <algorithm>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include <solibre/toolkit/box.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/divider_drag.h"
#include "core/edits.h"
#include "core/events.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "parts.h"

namespace solibre::toolkit {

namespace {

// The widths the sidebar pane has until the app says others, and the most
// any limit or width is (toolkit-showcase R9).
constexpr int kDefaultWidth = 200;
constexpr int kDefaultLeast = 160;
constexpr int kDefaultMost = 320;
constexpr int kMostWidth = 4096;
// The strip above the content: its height and its padding at the sides.
constexpr int kBarHeight = 40;
constexpr int kBarPadding = 4;

// The divider: a node of its own kind, which the worker drags (R9).
class DividerWidget final : public Widget {
 public:
  DividerWidget()
      : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kDivider,
                                                    detail::DividerLook())) {
    NameClass("Divider");
  }
  DividerWidget(const DividerWidget &) = delete;
  DividerWidget &operator=(const DividerWidget &) = delete;
  DividerWidget(DividerWidget &&) = delete;
  DividerWidget &operator=(DividerWidget &&) = delete;
  ~DividerWidget() override { LeaveParent(); }

  using Widget::Node;
};

}  // namespace

// The parts of a split view: the root, a `none` box, holds two layers, the row
// of the sidebar pane, the divider and the content column, and the overlay
// that shows the sidebar over the row.
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct SplitView::Layers {
  std::unique_ptr<Row> row = std::make_unique<Row>();
  std::unique_ptr<Row> overlay = std::make_unique<Row>();
  Column *pane = nullptr;
  DividerWidget *divider = nullptr;
  Row *bar = nullptr;
  Column *page = nullptr;
  Column *overlay_column = nullptr;
  Widget *sidebar = nullptr;
  int width = kDefaultWidth;
  int least = kDefaultLeast;
  int most = kDefaultMost;
  std::optional<int> fixed;
  // The drag of the divider that a press began.
  std::optional<detail::DividerDrag> drag;
  bool collapsed = false;
  bool draggable = true;
  bool overlaid = false;
  std::function<void(int)> watch_width;
  std::function<void(int)> watch_sidebar_width;
  std::function<void()> watch_dismissed;

  // Builds the row: the pane, the divider, and the content column of the
  // strip and the page.
  void BuildRow();
  // Builds the overlay layer, hidden: a column for the sidebar, a line and a
  // scrim that takes the click outside the column.
  void BuildOverlay();
  // Follows a press, drag, release or cancel of the divider, the pane's width
  // with it (controls-state-in-app-part-1 R14, R15). The new width, if it
  // changed.
  [[nodiscard]] std::optional<int> Drag(const detail::PointerInput &pointer);
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void SplitView::Layers::BuildRow() {
  [[maybe_unused]] const auto grown = row->SetGrow(1);
  [[maybe_unused]] const auto self = row->SetAlignSelf(AlignSelf::kStretch);
  [[maybe_unused]] const auto across = row->SetAlign(Align::kStretch);
  auto pane_column = std::make_unique<Column>();
  [[maybe_unused]] const auto pane_across =
      pane_column->SetAlign(Align::kStretch);
  [[maybe_unused]] const auto pane_shrunk = pane_column->SetShrink(0);
  pane = &row->Add(std::move(pane_column))->get();
  divider = &row->Add(std::make_unique<DividerWidget>())->get();
  auto content = std::make_unique<Column>();
  [[maybe_unused]] const auto content_grown = content->SetGrow(1);
  [[maybe_unused]] const auto content_across =
      content->SetAlign(Align::kStretch);
  Column &content_column = row->Add(std::move(content))->get();
  auto strip = std::make_unique<Row>();
  [[maybe_unused]] const auto strip_height =
      strip->SetHeight(Length::Units(kBarHeight));
  [[maybe_unused]] const auto strip_shrunk = strip->SetShrink(0);
  [[maybe_unused]] const auto strip_across = strip->SetAlign(Align::kCentre);
  [[maybe_unused]] const auto strip_padding =
      strip->SetPadding(Metric::Units(0), Metric::Units(kBarPadding),
                        Metric::Units(0), Metric::Units(kBarPadding));
  bar = &content_column.Add(std::move(strip))->get();
  [[maybe_unused]] const auto strip_hidden = detail::Parts::Hide(*bar, true);
  auto content_page = std::make_unique<Column>();
  [[maybe_unused]] const auto page_grown = content_page->SetGrow(1);
  [[maybe_unused]] const auto page_across =
      content_page->SetAlign(Align::kStretch);
  page = &content_column.Add(std::move(content_page))->get();
}

void SplitView::Layers::BuildOverlay() {
  [[maybe_unused]] const auto grown = overlay->SetGrow(1);
  [[maybe_unused]] const auto self = overlay->SetAlignSelf(AlignSelf::kStretch);
  [[maybe_unused]] const auto across = overlay->SetAlign(Align::kStretch);
  auto column = std::make_unique<Column>();
  [[maybe_unused]] const auto column_across = column->SetAlign(Align::kStretch);
  [[maybe_unused]] const auto column_shrunk = column->SetShrink(0);
  [[maybe_unused]] const auto column_fill = column->SetFill("sidebar.fill");
  overlay_column = &overlay->Add(std::move(column))->get();
  auto line = std::make_unique<Box>();
  [[maybe_unused]] const auto line_width = line->SetWidth(Length::Units(1));
  [[maybe_unused]] const auto line_fill = line->SetFill("separator");
  [[maybe_unused]] const auto line_shrunk = line->SetShrink(0);
  [[maybe_unused]] const auto line_added = overlay->Add(std::move(line));
  auto scrim = std::make_unique<Button>("");
  [[maybe_unused]] const auto scrim_grown = scrim->SetGrow(1);
  [[maybe_unused]] const auto scrim_fill = scrim->SetFill("");
  [[maybe_unused]] const auto scrim_radius = scrim->SetRadius(Metric::Units(0));
  scrim->OnClicked([this] {
    if (watch_dismissed) {
      const auto watcher = watch_dismissed;
      watcher();
    }
  });
  [[maybe_unused]] const auto scrim_added = overlay->Add(std::move(scrim));
  [[maybe_unused]] const auto hidden = detail::Parts::Hide(*overlay, true);
}

SplitView::SplitView()
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox, detail::BoxLook(detail::Axis::kNone))),
      layers_(std::make_unique<Layers>()) {
  NameClass("SplitView");
  Layers &layers = *layers_;
  layers.BuildRow();
  Node().AddFocusNode(layers.divider->Node().State());
  layers.BuildOverlay();
  [[maybe_unused]] const auto row_joined =
      detail::Parts::Join(*this, *layers.row);
  [[maybe_unused]] const auto overlay_joined =
      detail::Parts::Join(*this, *layers.overlay);
  [[maybe_unused]] const auto reported =
      detail::edit::SetReportSize(Node().State(), true);
  Node().OnBoxSized([this](std::int32_t width, std::int32_t /*height*/) {
    if (layers_->watch_width) {
      const auto watcher = layers_->watch_width;
      watcher(width);
    }
  });
  layers.divider->Node().OnDivided([this](std::int32_t width) {
    layers_->width = width;
    if (layers_->watch_sidebar_width) {
      const auto watcher = layers_->watch_sidebar_width;
      watcher(width);
    }
    if (on_width_) {
      const auto handler = on_width_;
      handler(width);
    }
  });
  layers.divider->Node().OnPointer([this](const detail::PointerInput &pointer) {
    const std::optional<int> width = layers_->Drag(pointer);
    if (!width) {
      return;
    }
    // Copied first, as either may destroy the view.
    const auto watcher = layers_->watch_sidebar_width;
    const auto handler = on_width_;
    if (watcher) {
      watcher(*width);
    }
    if (handler) {
      handler(*width);
    }
  });
  Apply();
}

std::optional<int> SplitView::Layers::Drag(
    const detail::PointerInput &pointer) {
  if (pointer.kind == detail::BoxPointerKind::kPress) {
    drag.emplace(pointer.x, width);
    return std::nullopt;
  }
  if (pointer.kind == detail::BoxPointerKind::kCancel) {
    drag.reset();
  }
  if (!drag) {
    return std::nullopt;
  }
  const int dragged = drag->WidthAt(pointer.x, least, most);
  if (pointer.kind != detail::BoxPointerKind::kDrag) {
    drag.reset();
  }
  if (dragged == width) {
    return std::nullopt;
  }
  width = dragged;
  divider->Node().State().Divide(dragged);
  return dragged;
}

SplitView::~SplitView() {
  // The panes go first, so a stack sidebar in one leaves the page stack in the
  // content while it is still alive.
  layers_->pane->Clear();
  layers_->overlay_column->Clear();
  LeaveParent();
}

std::expected<std::reference_wrapper<Widget>, Error> SplitView::PlaceSidebar(
    std::unique_ptr<Widget> content) {
  Layers &layers = *layers_;
  layers.pane->Clear();
  layers.sidebar = nullptr;
  // The sidebar fills the pane's height, so its list gets the room.
  [[maybe_unused]] const auto grown = content->SetGrow(1);
  const auto placed = layers.pane->Add(std::move(content));
  if (!placed) {
    return std::unexpected(placed.error());
  }
  layers.sidebar = &placed->get();
  return std::ref(static_cast<Widget &>(placed->get()));
}

std::expected<std::reference_wrapper<Widget>, Error> SplitView::PlaceContent(
    std::unique_ptr<Widget> content) {
  layers_->page->Clear();
  const auto placed = layers_->page->Add(std::move(content));
  if (!placed) {
    return std::unexpected(placed.error());
  }
  return std::ref(static_cast<Widget &>(placed->get()));
}

std::expected<void, Error> SplitView::SetSidebarWidth(int width) {
  Layers &layers = *layers_;
  if (width < layers.least || width > layers.most) {
    return std::unexpected(Error::kOutOfRange);
  }
  layers.width = width;
  Apply();
  return {};
}

int SplitView::SidebarWidth() const { return layers_->width; }

std::expected<void, Error> SplitView::SetSidebarLimits(int least, int most) {
  if (least < 0 || most > kMostWidth || least > most) {
    return std::unexpected(Error::kOutOfRange);
  }
  Layers &layers = *layers_;
  layers.least = least;
  layers.most = most;
  // The width the limits leave out moves to the nearest they allow, so the
  // divider never holds one outside them.
  layers.width = std::clamp(layers.width, least, most);
  Apply();
  return {};
}

void SplitView::OnSidebarWidth(std::function<void(int)> handler) {
  on_width_ = std::move(handler);
}

std::expected<void, Error> SplitView::SetCollapsed(bool collapsed) {
  if (attached_) {
    return std::unexpected(Error::kNotPermitted);
  }
  Collapse(collapsed);
  return {};
}

std::expected<void, Error> SplitView::SetContentBar(
    std::unique_ptr<Widget> bar) {
  const Layers &layers = *layers_;
  layers.bar->Clear();
  if (!bar) {
    [[maybe_unused]] const auto hidden = detail::Parts::Hide(*layers.bar, true);
    return {};
  }
  const auto placed = layers.bar->Add(std::move(bar));
  [[maybe_unused]] const auto shown =
      detail::Parts::Hide(*layers.bar, !placed.has_value());
  if (!placed) {
    return std::unexpected(placed.error());
  }
  return {};
}

void SplitView::ShowContentBar(bool shown) {
  [[maybe_unused]] const auto set = detail::Parts::Hide(*layers_->bar, !shown);
}

void SplitView::MarkAttached() { attached_ = true; }

void SplitView::Collapse(bool collapsed) {
  layers_->collapsed = collapsed;
  Apply();
}

void SplitView::FixPaneWidth(std::optional<int> width) {
  layers_->fixed = width;
  Apply();
}

void SplitView::SetDividerEnabled(bool enabled) {
  layers_->draggable = enabled;
  Apply();
}

void SplitView::SetOverlaid(bool overlaid) {
  Layers &layers = *layers_;
  if (overlaid == layers.overlaid || layers.sidebar == nullptr) {
    return;
  }
  Column &from = overlaid ? *layers.pane : *layers.overlay_column;
  Column &to = overlaid ? *layers.overlay_column : *layers.pane;
  if (auto taken = from.Remove(*layers.sidebar)) {
    // A refused `Add` has destroyed the sidebar, which the view then no longer
    // holds; the layer it was in stays as it was.
    const auto placed = to.Add(*std::move(taken));
    layers.sidebar = placed ? &placed->get() : nullptr;
    layers.overlaid = placed ? overlaid : layers.overlaid;
  }
  [[maybe_unused]] const auto column_width =
      layers.overlay_column->SetWidth(Length::Units(layers.width));
  [[maybe_unused]] const auto shown =
      detail::Parts::Hide(*layers.overlay, !layers.overlaid);
}

void SplitView::WatchWidth(std::function<void(int)> watcher) {
  layers_->watch_width = std::move(watcher);
}

void SplitView::WatchSidebarWidth(std::function<void(int)> watcher) {
  layers_->watch_sidebar_width = std::move(watcher);
}

void SplitView::WatchOverlayDismissed(std::function<void()> watcher) {
  layers_->watch_dismissed = std::move(watcher);
}

void SplitView::Apply() {
  Layers &layers = *layers_;
  // A collapsed pane takes no width and shows no divider (R10). A divider
  // that can't be dragged is held at the width shown, by its limits.
  const int shown = layers.collapsed ? 0 : layers.fixed.value_or(layers.width);
  const bool draggable =
      shown > 0 && layers.draggable && !layers.fixed.has_value();
  // A drag ends with its divider's use, though the divider may come back in
  // the same turn (controls-state-in-app-part-1 R15).
  if (!draggable) {
    layers.drag.reset();
  }
  [[maybe_unused]] const auto pane_width =
      layers.pane->SetWidth(Length::Units(shown));
  [[maybe_unused]] const auto pane_hidden =
      detail::Parts::Hide(*layers.pane, shown == 0);
  [[maybe_unused]] const auto line_width =
      layers.divider->SetWidth(Length::Units(shown == 0 ? 0 : 1));
  [[maybe_unused]] const auto sent = detail::edit::SetDivider(
      layers.divider->Node().State(),
      {.pane = &detail::Parts::Node(*layers.pane).State(),
       .width = shown,
       .least = draggable ? layers.least : shown,
       .most = draggable ? layers.most : shown,
       .enabled = draggable});
}

}  // namespace solibre::toolkit
