#include "values.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <string>
#include <variant>
#include <vector>

#include "schema.h"
#include "types.h"

namespace solibre::config {

namespace {

constexpr std::size_t kTagBytes = 1;
constexpr std::size_t kBoolBytes = 1;
constexpr std::size_t kLengthBytes = 2;
constexpr std::size_t kCountBytes = 2;
constexpr std::size_t kNumberBytes = 8;
constexpr std::size_t kColourBytes = 4;

// The payload of a scalar on the wire, without its tag.
struct PayloadSize {
  std::size_t operator()(bool /*flag*/) const { return kBoolBytes; }
  std::size_t operator()(std::int64_t /*number*/) const { return kNumberBytes; }
  std::size_t operator()(double /*number*/) const { return kNumberBytes; }
  std::size_t operator()(const std::string &text) const {
    return kLengthBytes + text.size();
  }
  std::size_t operator()(const Colour & /*colour*/) const {
    return kColourBytes;
  }
};

// A value on the wire: a scalar is its tag and payload, and a list its tag,
// its element tag, its count and each element's payload.
struct WireSize {
  template <typename Held>
  std::size_t operator()(const Held &scalar) const {
    return kTagBytes + PayloadSize{}(scalar);
  }

  std::size_t operator()(const std::vector<Scalar> &list) const {
    return std::accumulate(list.begin(), list.end(),
                           kTagBytes + kTagBytes + kCountBytes,
                           [](std::size_t sum, const Scalar &element) {
                             return sum + std::visit(PayloadSize{}, element);
                           });
  }
};

}  // namespace

Values Defaults(const SchemaTree &tree) {
  Values defaults;
  defaults.reserve(tree.KeyCount());
  for (KeyId id = 0; id < tree.KeyCount(); ++id) {
    defaults.push_back(tree.Key(id).default_value);
  }
  return defaults;
}

std::vector<KeyId> Diff(const Values &a, const Values &b) {
  std::vector<KeyId> changed;
  for (KeyId id = 0; id < std::max(a.size(), b.size()); ++id) {
    if (id >= a.size() || id >= b.size() || !(a[id] == b[id])) {
      changed.push_back(id);
    }
  }
  return changed;
}

std::size_t EncodedSize(const Value &value) {
  return std::visit(WireSize{}, value.data);
}

std::size_t EncodedSize(const Values &values) {
  return std::accumulate(values.begin(), values.end(), std::size_t{0},
                         [](std::size_t sum, const Value &value) {
                           return sum + EncodedSize(value);
                         });
}

}  // namespace solibre::config
