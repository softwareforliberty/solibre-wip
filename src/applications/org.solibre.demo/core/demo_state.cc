#include "demo_state.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

namespace solibre::demo {
namespace {

bool IsAsciiDigit(char character) {
  return character >= '0' && character <= '9';
}

}  // namespace

std::string DemoState::Echo(std::string_view text) {
  return "You typed: " + std::string(text);
}

void DemoState::Answer(std::optional<std::string_view> title) {
  answer_ =
      title ? std::optional<std::string>(std::string(*title)) : std::nullopt;
}

void DemoState::Search(std::string_view text) { search_ = std::string(text); }

std::string DemoState::Status() const {
  return "Answer: " + answer_.value_or("none") + ", search: " + search_;
}

std::string DemoState::Digits(std::string_view text) {
  std::string digits;
  std::ranges::copy_if(text, std::back_inserter(digits), IsAsciiDigit);
  return digits;
}

}  // namespace solibre::demo
