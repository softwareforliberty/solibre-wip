#include <solibre/toolkit/color_picker.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/box.h>
#include <solibre/toolkit/color.h>
#include <solibre/toolkit/color_well.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/palette.h>
#include <solibre/toolkit/pointer_area.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/slider.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "core/color_model.h"
#include "core_access.h"

namespace solibre::toolkit {

namespace {

constexpr int kWindowWidth = 280;
constexpr int kWindowHeight = 520;
constexpr int kLetterWidth = 16;
constexpr int kValueWidth = 44;
constexpr int kRingSide = 12;
constexpr int kHexLength = 7;
constexpr std::uint32_t kEscape = 0xff1b;
constexpr std::size_t kChannels = 6;
constexpr std::array<const char *, kChannels> kLetters{"R", "G", "B",
                                                       "H", "S", "V"};

// The range of each channel's slider.
int Highest(std::size_t channel) {
  constexpr std::array<int, kChannels> kHighest{255, 255, 255, 360, 100, 100};
  return kHighest.at(channel);
}

}  // namespace

// The picker's state: the color it holds and, while its window is shown, the
// window's controls, which the window owns.
struct __attribute__((visibility("hidden"))) ColorPicker::State {
  Application *application = nullptr;
  std::shared_ptr<detail::PickerLink> link;
  detail::PickerColor color;
  Window *window = nullptr;
  Image *area = nullptr;
  Box *ring = nullptr;
  std::array<Slider *, kChannels> sliders{};
  std::array<Label *, kChannels> values{};
  TextField *hex = nullptr;
  // Whether the hex field is the one that changed the color, so that its text
  // stays as typed.
  bool typing = false;

  [[nodiscard]] int Channel(std::size_t at) const {
    const std::array<int, kChannels> all{color.R(), color.G(), color.B(),
                                         color.H(), color.S(), color.V()};
    return all.at(at);
  }

  void Forget() {
    window = nullptr;
    area = nullptr;
    ring = nullptr;
    sliders = {};
    values = {};
    hex = nullptr;
  }

  // Shows the color in every control.
  void Refresh() {
    if (window == nullptr) {
      return;
    }
    for (std::size_t at = 0; at < kChannels; ++at) {
      [[maybe_unused]] const auto set = sliders.at(at)->SetValue(Channel(at));
      [[maybe_unused]] const auto text =
          values.at(at)->SetText(std::to_string(Channel(at)));
    }
    if (!typing) {
      [[maybe_unused]] const auto text = hex->SetText(Current().Hex());
    }
    const int x = (color.H() * detail::kAreaWidth + detail::kMaxHue / 2) /
                  detail::kMaxHue;
    const int y = ((detail::kMaxPercent - color.S()) * detail::kAreaHeight +
                   detail::kMaxPercent / 2) /
                  detail::kMaxPercent;
    [[maybe_unused]] const auto placed = ring->SetPosition(x, y);
  }

  [[nodiscard]] Color Current() const {
    return Color{static_cast<std::uint8_t>(color.R()),
                 static_cast<std::uint8_t>(color.G()),
                 static_cast<std::uint8_t>(color.B())};
  }

  // The color changed in the picker: shown, and given to the active well.
  void Changed() {
    Refresh();
    if (link->active != nullptr) {
      link->active->PickerChanged(Current());
    }
  }

  void SetHue(int x, int y) {
    const detail::HueSaturation at = detail::HueSaturationAt(x, y);
    color.SetHsv(at.hue, at.saturation, color.V());
    Changed();
  }

  void Edit(std::size_t channel, int value) {
    if (window == nullptr) {
      return;
    }
    const std::array<int, kChannels> now{color.R(), color.G(), color.B(),
                                         color.H(), color.S(), color.V()};
    std::array<int, kChannels> next = now;
    next.at(channel) = value;
    if (channel < 3) {
      color.SetRgb(next[0], next[1], next[2]);
    } else {
      color.SetHsv(next[3], next[4], next[5]);
    }
    Changed();
  }
};

ColorPicker::ColorPicker(Application &application)
    : state_(std::make_unique<State>()) {
  state_->application = &application;
  state_->link = detail::CoreAccess::Link(application);
  state_->link->picker = this;
}

ColorPicker::~ColorPicker() {
  state_->link->picker = nullptr;
  state_->link->active = nullptr;
}

ColorPicker &ColorPicker::Of(Application &application) {
  auto &slot = detail::CoreAccess::PickerSlot(application);
  if (!slot) {
    slot.reset(new ColorPicker(application));
  }
  return *slot;
}

bool ColorPicker::IsShown() const { return state_->window != nullptr; }

ColorWell *ColorPicker::ActiveWell() const { return state_->link->active; }

void ColorPicker::Close() {
  if (state_->window != nullptr) {
    state_->window->Close();
    state_->Forget();
  }
  if (ColorWell *well = state_->link->active) {
    state_->link->active = nullptr;
    well->SetActive(false);
  }
}

void ColorPicker::ActiveSet(ColorWell &well) {
  state_->color.SetRgb(well.GetColor().r, well.GetColor().g,
                       well.GetColor().b);
  state_->Refresh();
}

namespace {

// Adds `child` to `container`, which has no window yet, so that no rule of the
// scene can refuse it.
template <typename W>
W &Put(Container &container, std::unique_ptr<W> child) {
  return container.Add(std::move(child)).value().get();
}

// A label of `text`, `width` units wide.
std::unique_ptr<Label> Fixed(const std::string &text, int width) {
  auto label = std::make_unique<Label>(text);
  [[maybe_unused]] const auto sized = label->SetWidth(Length::Units(width));
  return label;
}

}  // namespace

void ColorPicker::Activate(ColorWell &well) {
  State &state = *state_;
  if (ColorWell *before = state.link->active; before != nullptr) {
    before->SetActive(false);
  }
  state.link->active = &well;
  well.SetActive(true);
  state.color.SetRgb(well.GetColor().r, well.GetColor().g, well.GetColor().b);
  if (state.window != nullptr) {
    state.Refresh();
    [[maybe_unused]] const auto raised = state.window->Raise();
    return;
  }
  Show();
}

void ColorPicker::Show() {
  State &state = *state_;
  const Size size{kWindowWidth, kWindowHeight};
  auto made = state.application->CreateWindow("Colors", size, size, false);
  if (!made) {
    return;
  }
  Window &window = made->get();
  auto column = std::make_unique<Column>();
  [[maybe_unused]] const auto padded =
      column->SetPadding(Metric::Role("card.padding"));
  [[maybe_unused]] const auto spaced = column->SetGap(Metric::Role("card.gap"));

  auto &palette = Put(*column, std::make_unique<Palette>());
  palette.OnPicked([&state](std::size_t index, PointerButton /*button*/) {
    const Color picked = Palette::DefaultColors()[index];
    state.color.SetRgb(picked.r, picked.g, picked.b);
    state.Changed();
  });

  auto &field = Put(*column, std::make_unique<Box>());
  [[maybe_unused]] const auto wide =
      field.SetWidth(Length::Units(detail::kAreaWidth));
  [[maybe_unused]] const auto high =
      field.SetHeight(Length::Units(detail::kAreaHeight));
  auto &image = Put(field, std::make_unique<Image>(*state.application));
  const int scale =
      std::max(1, static_cast<int>(state.application->Scale() + 0.5));
  [[maybe_unused]] const auto shown =
      image.SetPixels(detail::AreaPixels(scale), detail::kAreaWidth * scale,
                      detail::kAreaHeight * scale);
  [[maybe_unused]] const auto image_wide =
      image.SetWidth(Length::Units(detail::kAreaWidth));
  [[maybe_unused]] const auto image_high =
      image.SetHeight(Length::Units(detail::kAreaHeight));
  auto &ring = Put(field, std::make_unique<Box>());
  [[maybe_unused]] const auto ring_wide =
      ring.SetWidth(Length::Units(kRingSide));
  [[maybe_unused]] const auto ring_high =
      ring.SetHeight(Length::Units(kRingSide));
  [[maybe_unused]] const auto ring_border = ring.SetBorder("#ffffff", 2);
  [[maybe_unused]] const auto ring_round =
      ring.SetRadius(Metric::Units(kRingSide / 2));
  [[maybe_unused]] const auto ring_offset = ring.SetOffset(
      Offset::Units(-kRingSide / 2), Offset::Units(-kRingSide / 2));
  auto &pointer = Put(field, std::make_unique<PointerArea>());
  [[maybe_unused]] const auto pointer_wide =
      pointer.SetWidth(Length::Units(detail::kAreaWidth));
  [[maybe_unused]] const auto pointer_high =
      pointer.SetHeight(Length::Units(detail::kAreaHeight));
  pointer.OnPointer([&state](const PointerEvent &event) {
    if (event.button == PointerButton::kLeft &&
        event.kind != PointerKind::kRelease) {
      state.SetHue(event.place.x, event.place.y);
    }
  });

  state.Forget();
  state.area = &image;
  state.ring = &ring;
  for (std::size_t at = 0; at < kChannels; ++at) {
    auto &row = Put(*column, std::make_unique<Row>());
    [[maybe_unused]] const auto gap = row.SetGap(Metric::Units(8));
    [[maybe_unused]] const auto across = row.SetAlign(Align::kCentre);
    Put(row, Fixed(kLetters.at(at), kLetterWidth));
    auto slider = Slider::Make(0, Highest(at), 0).value();
    slider->OnChanged(
        [&state, at](int value) { state.Edit(at, value); });
    auto &placed = Put(row, std::move(slider));
    [[maybe_unused]] const auto auto_wide = placed.SetWidth(Length::Auto());
    [[maybe_unused]] const auto grows = placed.SetGrow(1);
    state.sliders.at(at) = &placed;
    state.values.at(at) = &Put(row, Fixed("0", kValueWidth));
  }

  auto &hex_row = Put(*column, std::make_unique<Row>());
  [[maybe_unused]] const auto hex_gap = hex_row.SetGap(Metric::Units(8));
  [[maybe_unused]] const auto hex_across = hex_row.SetAlign(Align::kCentre);
  Put(hex_row, Fixed("Hex", 40));
  auto &hex = Put(hex_row, std::make_unique<TextField>());
  [[maybe_unused]] const auto hex_max = hex.SetMaxLength(kHexLength);
  hex.OnEdited([&state](const std::string &text) {
    if (const auto parsed = Color::Parse(text)) {
      state.typing = true;
      state.color.SetRgb(parsed->r, parsed->g, parsed->b);
      state.Changed();
      state.typing = false;
    }
    return std::optional<std::string>();
  });
  state.hex = &hex;

  window.OnClose([this]() {
    Close();
    return true;
  });
  window.OnKey([this](const Key &key) {
    if (key.keysym == kEscape && key.pressed) {
      Close();
    }
  });
  if (const auto content = window.SetContent(std::move(column)); !content) {
    window.Close();
    state.Forget();
    return;
  }
  state.window = &window;
  state.Refresh();
}

}  // namespace solibre::toolkit
