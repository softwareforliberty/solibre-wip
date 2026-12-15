#include "number_fit.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace solibre::display {
namespace {

constexpr int kBase = 10;
constexpr std::size_t kMostDigits = 15;
/// 10^-5 <= |v| < 10^15 is shown plain: the decimal exponents -5 to 14.
constexpr int kLeastPlainExponent = -5;
constexpr int kPlainBelowExponent = 15;
/// The exponent is read to this many digits; any more is a bound, not a
/// number. A double's is at most 3.
constexpr int kMostExponentDigits = 4;
constexpr int kExponentBound = 9999;

// A number as its sign, its significant digits (no leading or trailing zeros;
// none for zero) and the exponent of the first: value = d.ddd * 10^exponent.
struct Decimal {
  bool negative = false;
  std::string digits;
  int exponent = 0;
};

// The exponent text's value, its digits read to a bound.
int ReadExponent(std::string_view text) {
  bool negative = false;
  if (!text.empty() && (text.front() == '-' || text.front() == '+')) {
    negative = text.front() == '-';
    text.remove_prefix(1);
  }
  int value = 0;
  int read = 0;
  for (const char character : text) {
    if (character < '0' || character > '9') {
      break;
    }
    if (++read <= kMostExponentDigits) {
      value = value * kBase + (character - '0');
    } else {
      value = kExponentBound;
    }
  }
  return negative ? -value : value;
}

Decimal Split(std::string_view text) {
  Decimal number;
  if (!text.empty() && (text.front() == '-' || text.front() == '+')) {
    number.negative = text.front() == '-';
    text.remove_prefix(1);
  }
  std::string all;
  std::size_t point = std::string::npos;
  int exponent = 0;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char character = text[i];
    if (character >= '0' && character <= '9') {
      all += character;
    } else if (character == '.') {
      point = all.size();
    } else {
      exponent = ReadExponent(text.substr(i + 1));
      break;
    }
  }
  if (point == std::string::npos) {
    point = all.size();
  }
  const std::size_t first = all.find_first_not_of('0');
  if (first == std::string::npos) {
    number.negative = false;
    return number;
  }
  const std::size_t last = all.find_last_not_of('0');
  number.digits = all.substr(first, last - first + 1);
  number.exponent =
      static_cast<int>(point) - static_cast<int>(first) - 1 + exponent;
  return number;
}

// `number` rounded to `count` significant digits, half away from zero.
Decimal Round(const Decimal &number, std::size_t count) {
  if (number.digits.size() <= count) {
    return number;
  }
  Decimal out = number;
  out.digits = number.digits.substr(0, count);
  if (number.digits[count] >= '5') {
    std::size_t at = count;
    while (at > 0 && out.digits[at - 1] == '9') {
      out.digits[--at] = '0';
    }
    if (at == 0) {
      out.digits.insert(out.digits.begin(), '1');
      ++out.exponent;
    } else {
      ++out.digits[at - 1];
    }
  }
  const std::size_t last = out.digits.find_last_not_of('0');
  out.digits.resize(last == std::string::npos ? 0 : last + 1);
  return out;
}

std::string Plain(const Decimal &number) {
  std::string text = number.negative ? "-" : "";
  const int point = number.exponent + 1;  // digits before the `.`
  const int size = static_cast<int>(number.digits.size());
  if (point <= 0) {
    text += "0." + std::string(static_cast<std::size_t>(-point), '0') +
            number.digits;
  } else if (point >= size) {
    text += number.digits +
            std::string(static_cast<std::size_t>(point - size), '0');
  } else {
    text += number.digits.substr(0, static_cast<std::size_t>(point)) + "." +
            number.digits.substr(static_cast<std::size_t>(point));
  }
  return text;
}

std::string Scientific(const Decimal &number) {
  std::string text = number.negative ? "-" : "";
  text += number.digits.substr(0, 1);
  if (number.digits.size() > 1) {
    text += "." + number.digits.substr(1);
  }
  text += number.exponent < 0 ? "E-" : "E+";
  text +=
      std::to_string(number.exponent < 0 ? -number.exponent : number.exponent);
  return text;
}

// The text, in the plain or the scientific form, of `number` rounded to the
// most digits from `least` to `most` that fit `width`; empty when not even
// `least` does. A text's width grows with its digits (a carry only shortens
// it), so the most is found by halving.
std::string MostThatFit(const Decimal &number, bool plain, std::size_t least,
                        std::size_t most, double width,
                        const TextMeasure &measure) {
  const auto text_of = [&](std::size_t count) {
    const Decimal rounded = Round(number, count);
    return plain ? Plain(rounded) : Scientific(rounded);
  };
  std::string best;
  while (least <= most) {
    const std::size_t middle = least + (most - least) / 2;
    std::string text = text_of(middle);
    if (measure(text) <= width) {
      best = std::move(text);
      least = middle + 1;
    } else {
      most = middle - 1;
    }
  }
  return best;
}

}  // namespace

std::string FitNumber(std::string_view digits, double width,
                      const TextMeasure &measure) {
  const Decimal exact = Split(digits);
  if (exact.digits.empty()) {
    return "0";
  }
  const std::size_t most = std::min(exact.digits.size(), kMostDigits);
  const Decimal near = Round(exact, kMostDigits);
  const bool plain = near.exponent >= kLeastPlainExponent &&
                     near.exponent < kPlainBelowExponent;
  if (plain) {
    // The integer part's digits all stay: fewer would round into it.
    const std::size_t integer_digits =
        near.exponent >= 0 ? static_cast<std::size_t>(near.exponent) + 1 : 1;
    std::string text = MostThatFit(exact, true, std::min(integer_digits, most),
                                   most, width, measure);
    if (!text.empty()) {
      return text;
    }
  }
  const std::string text = MostThatFit(exact, false, 1, most, width, measure);
  return text.empty() ? "###" : text;
}

}  // namespace solibre::display
