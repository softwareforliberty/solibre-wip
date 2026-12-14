#include "document_window.h"

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/box.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/palette.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>

#include "ignore.h"

// The sizes are the spec's Document window, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::imageeditor {

namespace {

constexpr toolkit::Size kWindowSize{960, 680};
constexpr toolkit::Size kWindowMinimum{560, 420};
constexpr int kStripWidth = 168;
constexpr int kToolSide = 36;
constexpr int kToolIcon = 24;
constexpr int kSliderWidth = 120;
constexpr const char *kNoMemoryForDrawing =
    "There isn't enough memory to finish this drawing.";

struct ToolInfo {
  Tool tool;
  const char *name;
  const char *icon;
};

constexpr std::array<ToolInfo, 8> kTools{{
    {Tool::kPencil, "Pencil", "tool-pencil"},
    {Tool::kBrush, "Brush", "tool-brush"},
    {Tool::kEraser, "Eraser", "tool-eraser"},
    {Tool::kLine, "Line", "tool-line"},
    {Tool::kRectangle, "Rectangle", "tool-rectangle"},
    {Tool::kEllipse, "Ellipse", "tool-ellipse"},
    {Tool::kFill, "Fill", "tool-fill"},
    {Tool::kEyedropper, "Eyedropper", "tool-eyedropper"},
}};

toolkit::Metric Role(const char *role) { return toolkit::Metric::Role(role); }

toolkit::Color ColorOf(Rgb c) { return toolkit::Color{c.r, c.g, c.b}; }

Rgb RgbOf(const toolkit::Color &c) { return Rgb{c.r, c.g, c.b}; }

bool TakesSize(Tool tool) {
  return tool == Tool::kBrush || tool == Tool::kEraser ||
         tool == Tool::kLine || tool == Tool::kRectangle ||
         tool == Tool::kEllipse;
}

bool TakesFilled(Tool tool) {
  return tool == Tool::kRectangle || tool == Tool::kEllipse;
}

// Adds `child` to `parent`, giving a pointer to it, or null when refused.
template <typename W, typename C>
W *AddTo(C &parent, std::unique_ptr<W> child) {
  auto placed = parent.Add(std::move(child));
  return placed ? &placed->get() : nullptr;
}

}  // namespace

DocumentWindow::DocumentWindow(toolkit::Application &application,
                               ImageDocument document, Handlers handlers)
    : application_(&application),
      document_(std::move(document)),
      handlers_(std::move(handlers)) {
  settings_.size = 8;
  settings_.filled = false;
  settings_.color = Rgb{0, 0, 0};
}

DocumentWindow::~DocumentWindow() { *alive_ = false; }

bool DocumentWindow::Open(const std::string &title) {
  auto made = application_->CreateWindow(title, kWindowSize, kWindowMinimum,
                                         true);
  if (!made) {
    return false;
  }
  window_ = &made->get();
  const std::shared_ptr<bool> alive = alive_;
  window_->OnClose([this, alive] {
    if (*alive && handlers_.on_close_asked) {
      handlers_.on_close_asked();
    }
    return false;
  });
  window_->OnFocused([this, alive](bool focused) {
    if (focused && *alive && handlers_.on_focused) {
      handlers_.on_focused();
    }
  });
  BuildContent(*window_);
  view_->Show(document_.GetCanvas(), zoom_);
  UpdateControls();
  return true;
}

void DocumentWindow::BuildContent(toolkit::Window &window) {
  const std::shared_ptr<bool> alive = alive_;
  auto column = std::make_unique<toolkit::Column>();
  auto top = std::make_unique<toolkit::Row>();
  Ignore(top->SetGrow(1));

  // The tool strip.
  auto strip = std::make_unique<toolkit::Column>();
  Ignore(strip->SetPadding(Role("card.padding")));
  Ignore(strip->SetGap(Role("card.gap")));
  Ignore(strip->SetWidth(toolkit::Length::Units(kStripWidth)));
  const std::string icons = application_->BundleFolder();
  for (std::size_t first = 0; first < kTools.size(); first += 2) {
    auto row = std::make_unique<toolkit::Row>();
    Ignore(row->SetGap(Role("card.gap")));
    for (std::size_t i = first; i < first + 2; ++i) {
      auto button = std::make_unique<toolkit::Button>(kTools[i].name);
      auto image = std::make_unique<toolkit::Image>(*application_);
      Ignore(image->SetIcon(icons, kTools[i].icon, kToolIcon));
      Ignore(button->SetContent(std::move(image)));
      Ignore(button->SetWidth(toolkit::Length::Units(kToolSide)));
      Ignore(button->SetHeight(toolkit::Length::Units(kToolSide)));
      Ignore(button->SetLabel(kTools[i].name));
      const Tool tool = kTools[i].tool;
      button->OnClicked([this, alive, tool] {
        if (*alive) {
          ChooseTool(tool);
        }
      });
      tool_buttons_.push_back(AddTo(*row, std::move(button)));
    }
    Ignore(strip->Add(std::move(row)));
  }
  auto size_row = std::make_unique<toolkit::Row>();
  Ignore(size_row->SetGap(Role("card.gap")));
  auto size_text = std::make_unique<toolkit::Label>("Size");
  Ignore(size_text->SetGrow(1));
  Ignore(size_row->Add(std::move(size_text)));
  size_label_ = AddTo(*size_row, std::make_unique<toolkit::Label>("8 px"));
  Ignore(strip->Add(std::move(size_row)));
  if (auto slider = toolkit::Slider::Make(kMinSize, kMaxSize, 8)) {
    Ignore((*slider)->SetWidth(toolkit::Length::Units(kSliderWidth)));
    Ignore((*slider)->SetLabel("Size"));
    (*slider)->OnChanged([this, alive](int value) {
      if (!*alive) {
        return;
      }
      settings_.size = value;
      Ignore(size_label_->SetText(std::to_string(value) + " px"));
    });
    size_ = AddTo(*strip, std::move(*slider));
  }
  auto filled = std::make_unique<toolkit::Switch>("Filled");
  filled->OnFlipped([this, alive](bool on) {
    if (*alive) {
      settings_.filled = on;
    }
  });
  filled_ = AddTo(*strip, std::move(filled));
  Ignore(top->Add(std::move(strip)));

  // The canvas.
  view_ = std::make_unique<CanvasView>(*application_);
  view_->OnPointer([this, alive](const toolkit::PointerEvent &event) {
    if (*alive) {
      OnPointer(event);
    }
  });
  auto scroll = view_->TakeScrollView();
  Ignore(scroll->SetGrow(1));
  Ignore(top->Add(std::move(scroll)));
  Ignore(column->Add(std::move(top)));

  // The bottom bar.
  auto bar = std::make_unique<toolkit::Row>();
  Ignore(bar->SetPadding(Role("card.padding")));
  Ignore(bar->SetGap(Role("card.gap")));
  Ignore(bar->SetAlign(toolkit::Align::kCentre));
  auto primary = std::make_unique<toolkit::ColorWell>(*application_);
  Ignore(primary->SetColor(ColorOf(settings_.color)));
  primary->OnChanged([this, alive](toolkit::Color color) {
    if (*alive) {
      settings_.color = RgbOf(color);
    }
  });
  primary_well_ = AddTo(*bar, std::move(primary));
  auto secondary = std::make_unique<toolkit::ColorWell>(*application_);
  Ignore(secondary->SetColor(ColorOf(secondary_)));
  secondary->OnChanged([this, alive](toolkit::Color color) {
    if (*alive) {
      secondary_ = RgbOf(color);
    }
  });
  secondary_well_ = AddTo(*bar, std::move(secondary));
  auto palette = std::make_unique<toolkit::Palette>();
  palette->OnPicked([this, alive](std::size_t index,
                                  toolkit::PointerButton button) {
    if (!*alive) {
      return;
    }
    const auto colors = toolkit::Palette::DefaultColors();
    if (index >= colors.size()) {
      return;
    }
    if (button == toolkit::PointerButton::kLeft) {
      settings_.color = RgbOf(colors[index]);
      Ignore(primary_well_->SetColor(colors[index]));
    } else {
      secondary_ = RgbOf(colors[index]);
      Ignore(secondary_well_->SetColor(colors[index]));
    }
  });
  auto palette_box = AddTo(*bar, std::move(palette));
  Ignore(palette_box->SetGrow(1));
  zoom_label_ = AddTo(*bar, std::make_unique<toolkit::Label>(ZoomLabel(zoom_)));
  Ignore(column->Add(std::move(bar)));
  Ignore(window.SetContent(std::move(column)));
}

void DocumentWindow::SetTitle(const std::string &title) {
  if (window_ != nullptr) {
    Ignore(window_->SetTitle(title));
  }
}

void DocumentWindow::Raise() {
  if (window_ != nullptr) {
    Ignore(window_->Raise());
  }
}

void DocumentWindow::Close() {
  if (window_ == nullptr) {
    return;
  }
  window_->Close();
  window_ = nullptr;
  const std::shared_ptr<bool> alive = alive_;
  application_->Post([this, alive] {
    if (*alive && handlers_.on_closed) {
      handlers_.on_closed();
    }
  });
}

void DocumentWindow::ChooseTool(Tool tool) {
  if (document_.Dragging()) {
    return;
  }
  tool_ = tool;
  UpdateControls();
}

void DocumentWindow::UpdateControls() {
  for (std::size_t i = 0; i < tool_buttons_.size(); ++i) {
    if (tool_buttons_[i] != nullptr) {
      Ignore(tool_buttons_[i]->SetFill(kTools[i].tool == tool_
                                           ? "tool.fill.selected"
                                           : "tool.fill"));
    }
  }
  if (size_ != nullptr) {
    Ignore(size_->SetEnabled(TakesSize(tool_)));
  }
  if (filled_ != nullptr) {
    Ignore(filled_->SetEnabled(TakesFilled(tool_)));
  }
  if (zoom_label_ != nullptr) {
    Ignore(zoom_label_->SetText(ZoomLabel(zoom_)));
  }
}

void DocumentWindow::NotifyEdited() {
  const bool edited = document_.Edited();
  if (edited != last_edited_) {
    last_edited_ = edited;
    if (handlers_.on_edited) {
      handlers_.on_edited(edited);
    }
  }
  if (handlers_.on_changed) {
    handlers_.on_changed();
  }
}

void DocumentWindow::Redisplay(const std::optional<PixelRect> &dirty) {
  if (dirty && view_ != nullptr) {
    view_->Refresh(document_.GetCanvas(), *dirty, zoom_);
  }
}

void DocumentWindow::Apply(const DragUpdate &update,
                           toolkit::PointerButton button) {
  Redisplay(update.dirty);
  if (update.picked) {
    const toolkit::Color color = ColorOf(*update.picked);
    if (button == toolkit::PointerButton::kLeft) {
      settings_.color = *update.picked;
      Ignore(primary_well_->SetColor(color));
    } else {
      secondary_ = *update.picked;
      Ignore(secondary_well_->SetColor(color));
    }
  }
}

void DocumentWindow::Finish(const DragUpdate &update) {
  Redisplay(update.dirty);
  NotifyEdited();
}

void DocumentWindow::OnPointer(const toolkit::PointerEvent &event) {
  const PixelPoint pixel = PointerPixel(event.place.x, event.place.y, zoom_);
  switch (event.kind) {
    case toolkit::PointerKind::kPress: {
      if (document_.Dragging() || !document_.GetCanvas().Contains(pixel)) {
        return;
      }
      drag_button_ = event.button;
      DrawSettings settings = settings_;
      if (event.button == toolkit::PointerButton::kRight) {
        settings.color = secondary_;
      }
      const auto result = document_.Press(tool_, settings, pixel, event.shift);
      if (!result) {
        Redisplay(result.error().dirty);
        const DragUpdate ended = document_.EndDrag();
        Finish(ended);
        if (handlers_.on_notice) {
          handlers_.on_notice(kNoMemoryForDrawing);
        }
        return;
      }
      Apply(*result, drag_button_);
      return;
    }
    case toolkit::PointerKind::kMotion: {
      if (!document_.Dragging()) {
        return;
      }
      const auto result = document_.Motion(pixel, event.shift);
      if (!result) {
        Redisplay(result.error().dirty);
        const DragUpdate ended = document_.EndDrag();
        Finish(ended);
        if (handlers_.on_notice) {
          handlers_.on_notice(kNoMemoryForDrawing);
        }
        return;
      }
      Apply(*result, drag_button_);
      return;
    }
    case toolkit::PointerKind::kRelease:
      Finish(document_.Release());
      return;
  }
}

void DocumentWindow::Undo() {
  if (document_.Dragging()) {
    return;
  }
  Redisplay(document_.Undo());
  NotifyEdited();
}

void DocumentWindow::Redo() {
  if (document_.Dragging()) {
    return;
  }
  Redisplay(document_.Redo());
  NotifyEdited();
}

void DocumentWindow::ClearCanvas() {
  if (document_.Dragging()) {
    return;
  }
  Redisplay(document_.ClearCanvas());
  NotifyEdited();
}

void DocumentWindow::SetZoom(Zoom zoom) {
  if (document_.Dragging() || zoom == zoom_) {
    return;
  }
  zoom_ = zoom;
  if (view_ != nullptr) {
    view_->Show(document_.GetCanvas(), zoom_);
  }
  UpdateControls();
  if (handlers_.on_changed) {
    handlers_.on_changed();
  }
}

std::optional<bool> DocumentWindow::EndDrag() {
  if (!document_.Dragging()) {
    return std::nullopt;
  }
  Finish(document_.EndDrag());
  return document_.Edited();
}

void DocumentWindow::Saved() {
  document_.MarkSaved();
  NotifyEdited();
}

}  // namespace solibre::imageeditor
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
