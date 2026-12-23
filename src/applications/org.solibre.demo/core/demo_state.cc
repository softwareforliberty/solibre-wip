#include "demo_state.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace solibre::demo {
namespace {

constexpr std::array<std::string_view, DemoState::kFruitCount> kFruitNames{
    "Apples", "Pears", "Plums"};

bool IsAsciiDigit(char character) {
  return character >= '0' && character <= '9';
}

}  // namespace

void DemoState::SetFruit(std::size_t index, bool ticked) {
  if (index < fruit_.size()) {
    fruit_.at(index) = ticked;
  }
}

bool DemoState::Fruit(std::size_t index) const {
  return index < fruit_.size() && fruit_.at(index);
}

Tick DemoState::AllFruit() const {
  const auto ticked = std::ranges::count(fruit_, true);
  if (ticked == 0) {
    return Tick::kOff;
  }
  return std::cmp_equal(ticked, fruit_.size()) ? Tick::kOn : Tick::kMixed;
}

std::string DemoState::FruitCaption() const {
  std::string names;
  std::size_t at = 0;
  for (const bool ticked : fruit_) {
    if (ticked) {
      names += (names.empty() ? "" : ", ") + std::string(kFruitNames.at(at));
    }
    ++at;
  }
  return "Ticked: " + (names.empty() ? std::string("none") : names);
}

std::string DemoState::Caption(std::string_view label, std::string_view value) {
  return std::string(label) + ": " + std::string(value);
}

std::string DemoState::Answered(std::string_view label,
                                std::optional<std::string_view> value) {
  return Caption(label, value.value_or("none"));
}

std::string DemoState::SavePath(std::string_view folder,
                                std::string_view name) {
  return (std::filesystem::path(folder) / name).string();
}

std::string DemoState::Echo(std::string_view text) {
  return "You typed: " + std::string(text);
}

std::string DemoState::Digits(std::string_view text) {
  std::string digits;
  std::ranges::copy_if(text, std::back_inserter(digits), IsAsciiDigit);
  return digits;
}

}  // namespace solibre::demo
