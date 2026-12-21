#include "core/pin_list.h"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "core/pin_types.h"

namespace solibre::pinned_places {

namespace {

// The last byte of ASCII, and the bytes a UTF-8 continuation may take.
constexpr unsigned char kAsciiEnd = 0x7F;
constexpr unsigned char kContinuationLow = 0x80;
constexpr unsigned char kContinuationHigh = 0xBF;

// What follows the lead byte of a UTF-8 sequence: how many bytes, and the
// range the first of them may take, which keeps overlong forms, surrogates and
// values past U+10FFFF out.
struct Lead {
  std::size_t follows = 0;
  unsigned char low = kContinuationLow;
  unsigned char high = kContinuationHigh;
};

// The lead of a two-byte sequence, or none when `byte` is not one.
std::optional<Lead> TwoByteLead(unsigned char byte) {
  constexpr unsigned char kFirst = 0xC2;  // C0 and C1 would be overlong.
  constexpr unsigned char kLast = 0xDF;
  if (byte < kFirst || byte > kLast) {
    return std::nullopt;
  }
  return Lead{.follows = 1};
}

// The lead of a three-byte sequence, or none.
std::optional<Lead> ThreeByteLead(unsigned char byte) {
  constexpr unsigned char kFirst = 0xE0;
  constexpr unsigned char kLast = 0xEF;
  constexpr unsigned char kSurrogates = 0xED;
  constexpr unsigned char kAfterOverlong = 0xA0;     // After E0.
  constexpr unsigned char kBeforeSurrogates = 0x9F;  // After ED.
  if (byte < kFirst || byte > kLast) {
    return std::nullopt;
  }
  Lead lead{.follows = 2};
  if (byte == kFirst) {
    lead.low = kAfterOverlong;
  } else if (byte == kSurrogates) {
    lead.high = kBeforeSurrogates;
  }
  return lead;
}

// The lead of a four-byte sequence, or none.
std::optional<Lead> FourByteLead(unsigned char byte) {
  constexpr unsigned char kFirst = 0xF0;
  constexpr unsigned char kLast = 0xF4;           // F5 and up pass U+10FFFF.
  constexpr unsigned char kAfterOverlong = 0x90;  // After F0.
  constexpr unsigned char kBeforeTooBig = 0x8F;   // After F4.
  if (byte < kFirst || byte > kLast) {
    return std::nullopt;
  }
  Lead lead{.follows = 3};
  if (byte == kFirst) {
    lead.low = kAfterOverlong;
  } else if (byte == kLast) {
    lead.high = kBeforeTooBig;
  }
  return lead;
}

// The lead `byte` makes, or none for a byte that starts no sequence.
std::optional<Lead> LeadOf(unsigned char byte) {
  if (const auto two = TwoByteLead(byte)) {
    return two;
  }
  if (const auto three = ThreeByteLead(byte)) {
    return three;
  }
  return FourByteLead(byte);
}

// Whether the bytes after a lead are the continuations it asks for.
bool Continues(std::string_view text, std::size_t at, const Lead &lead) {
  if (text.size() - at < lead.follows) {
    return false;
  }
  for (std::size_t i = 0; i < lead.follows; ++i) {
    const auto next = static_cast<unsigned char>(text[at + i]);
    const unsigned char low = i == 0 ? lead.low : kContinuationLow;
    const unsigned char high = i == 0 ? lead.high : kContinuationHigh;
    if (next < low || next > high) {
      return false;
    }
  }
  return true;
}

bool IsUtf8(std::string_view text) {
  std::size_t at = 0;
  while (at < text.size()) {
    const auto byte = static_cast<unsigned char>(text[at]);
    ++at;
    if (byte <= kAsciiEnd) {
      continue;
    }
    const std::optional<Lead> lead = LeadOf(byte);
    if (!lead || !Continues(text, at, *lead)) {
      return false;
    }
    at += lead->follows;
  }
  return true;
}

// Whether a segment of a path names no step: it is empty, `.` or `..`.
bool IsNoStep(std::string_view segment) {
  return segment.empty() || segment == "." || segment == "..";
}

}  // namespace

bool IsPinPath(std::string_view text) {
  if (text.empty() || text.size() > kMostPinBytes || text.front() != '/' ||
      !IsUtf8(text)) {
    return false;
  }
  // Each segment between the slashes, the last included: an empty one is a
  // doubled or a trailing slash, and the root alone is one empty segment.
  std::string_view rest = text.substr(1);
  while (true) {
    const std::size_t slash = rest.find('/');
    if (IsNoStep(rest.substr(0, slash))) {
      return false;
    }
    if (slash == std::string_view::npos) {
      return true;
    }
    rest.remove_prefix(slash + 1);
  }
}

namespace {

// Where `path` is in `list`, or its end.
List::iterator Find(List &list, const std::string &path) {
  return std::ranges::find(list, path);
}

// R1: `pin` appends the path.
std::expected<bool, Refusal> ApplyPin(const PinRequest &request, List &list) {
  if (!IsPinPath(request.path)) {
    return std::unexpected(Refusal::kInvalidPath);
  }
  if (Find(list, request.path) != list.end()) {
    return false;
  }
  if (list.size() >= kMostPins) {
    return std::unexpected(Refusal::kFull);
  }
  list.push_back(request.path);
  return true;
}

// R2: `unpin` removes the path.
std::expected<bool, Refusal> ApplyUnpin(const UnpinRequest &request,
                                        List &list) {
  if (!IsPinPath(request.path)) {
    return std::unexpected(Refusal::kInvalidPath);
  }
  const auto found = Find(list, request.path);
  if (found == list.end()) {
    return false;
  }
  list.erase(found);
  return true;
}

// Whether `path` is `base` or below it.
bool IsAtOrBelow(std::string_view path, std::string_view base) {
  return path.starts_with(base) &&
         (path.size() == base.size() || path[base.size()] == '/');
}

// R3: `follow` renames the leading path of each pin at or below `from`. A pin
// that grows past the limit goes, and so does a pin that becomes equal to an
// earlier one.
std::expected<bool, Refusal> ApplyFollow(const FollowRequest &request,
                                         List &list) {
  if (!IsPinPath(request.from) || !IsPinPath(request.to)) {
    return std::unexpected(Refusal::kInvalidPath);
  }
  List followed;
  for (const std::string &pin : list) {
    std::string next = IsAtOrBelow(pin, request.from)
                           ? request.to + pin.substr(request.from.size())
                           : pin;
    if (next.size() <= kMostPinBytes &&
        std::ranges::find(followed, next) == followed.end()) {
      followed.push_back(std::move(next));
    }
  }
  const bool changed = followed != list;
  list = std::move(followed);
  return changed;
}

// R4: `drop` removes every pin at or below the path.
std::expected<bool, Refusal> ApplyDrop(const DropRequest &request, List &list) {
  if (!IsPinPath(request.path)) {
    return std::unexpected(Refusal::kInvalidPath);
  }
  return std::erase_if(list, [&request](const std::string &pin) {
           return IsAtOrBelow(pin, request.path);
         }) > 0;
}

}  // namespace

std::expected<bool, Refusal> Apply(const Request &request, List &list) {
  return std::visit(
      [&list](const auto &concrete) -> std::expected<bool, Refusal> {
        using Concrete = std::remove_cvref_t<decltype(concrete)>;
        if constexpr (std::is_same_v<Concrete, PinRequest>) {
          return ApplyPin(concrete, list);
        } else if constexpr (std::is_same_v<Concrete, UnpinRequest>) {
          return ApplyUnpin(concrete, list);
        } else if constexpr (std::is_same_v<Concrete, FollowRequest>) {
          return ApplyFollow(concrete, list);
        } else {
          return ApplyDrop(concrete, list);
        }
      },
      request);
}

Cleaned Clean(const std::vector<std::string> &values) {
  Cleaned cleaned;
  for (const std::string &value : values) {
    const bool keep =
        IsPinPath(value) && cleaned.list.size() < kMostPins &&
        std::ranges::find(cleaned.list, value) == cleaned.list.end();
    if (keep) {
      cleaned.list.push_back(value);
    } else {
      ++cleaned.dropped;
    }
  }
  return cleaned;
}

}  // namespace solibre::pinned_places
