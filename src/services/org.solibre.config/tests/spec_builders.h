// Keys and groups of a test schema, built the way the tests spell them.
#ifndef SOLIBRE_TESTS_CONFIG_SPEC_BUILDERS_H_
#define SOLIBRE_TESTS_CONFIG_SPEC_BUILDERS_H_

#include <cstddef>
#include <string>
#include <utility>

#include "core/schema.h"
#include "core/types.h"

namespace solibre::config::testing {

/// A key or group of a schema at the given depth.
inline KeySpec KeyEntry(const std::string &path, Kind kind, Value fallback,
                        unsigned depth, bool group = false) {
  KeySpec spec;
  spec.path = path;
  const std::size_t slash = path.rfind('/');
  spec.name = path.substr(slash == std::string::npos ? 0 : slash + 1);
  spec.depth = depth;
  spec.is_group = group;
  spec.kind = kind;
  spec.default_value = std::move(fallback);
  return spec;
}

/// A key whose depth is the count of `/` in its path.
inline KeySpec Spec(const std::string &path, Kind kind, Value default_value,
                    Constraints limits = {}) {
  unsigned depth = 0;
  for (const char c : path) {
    depth += c == '/' ? 1U : 0U;
  }
  KeySpec spec = KeyEntry(path, kind, std::move(default_value), depth);
  spec.constraints = std::move(limits);
  return spec;
}

/// A group, at the depth its path gives.
inline KeySpec GroupSpec(const std::string &path) {
  KeySpec spec = Spec(path, Kind{}, Value::Bool(false));
  spec.is_group = true;
  return spec;
}

// The numbers are the keys' own defaults and depths.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

/// Version 2 with foo (a string, "bar"), g/a (an int, 1), g/h/b (a bool, true)
/// and last (a double, 2.5), as key ids 0 to 3.
inline SchemaTree NestedTree() {
  SchemaTree tree;
  tree.version = 2;
  tree.Add(KeyEntry("foo", Kind{.base = Base::kString, .list = false},
                    Value::String("bar"), 0));
  tree.Add(KeyEntry("g", Kind{}, Value::Bool(false), 0, true));
  tree.Add(KeyEntry("g/a", Kind{.base = Base::kInt, .list = false},
                    Value::Int(1), 1));
  tree.Add(KeyEntry("g/h", Kind{}, Value::Bool(false), 1, true));
  tree.Add(KeyEntry("g/h/b", Kind{.base = Base::kBool, .list = false},
                    Value::Bool(true), 2));
  tree.Add(KeyEntry("last", Kind{.base = Base::kDouble, .list = false},
                    Value::Double(2.5), 0));
  return tree;
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

}  // namespace solibre::config::testing

#endif  // SOLIBRE_TESTS_CONFIG_SPEC_BUILDERS_H_
