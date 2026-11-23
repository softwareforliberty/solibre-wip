#include "demo_state.h"

#include <algorithm>
#include <iterator>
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

std::string DemoState::Digits(std::string_view text) {
  std::string digits;
  std::ranges::copy_if(text, std::back_inserter(digits), IsAsciiDigit);
  return digits;
}

}  // namespace solibre::demo
