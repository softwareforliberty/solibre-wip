// A config's values, indexed by key. Pure; no system call.
#ifndef SOLIBRE_CONFIG_CORE_VALUES_H_
#define SOLIBRE_CONFIG_CORE_VALUES_H_

#include <cstddef>
#include <vector>

#include "schema.h"
#include "types.h"

namespace solibre::config {

/// One value for each key of a schema, by `KeyId`. A group has none.
using Values = std::vector<Value>;

/// The default of each key of the schema, in schema order.
Values Defaults(const SchemaTree &tree);

/// The keys in which two sets of values differ, in schema order. A key one
/// set has and the other lacks differs.
std::vector<KeyId> Diff(const Values &a, const Values &b);

/// The bytes of a value on the wire: a tag byte and its payload, a list being
/// the tag, an element tag byte, a 2-byte count and each element's payload.
std::size_t EncodedSize(const Value &value);

/// The bytes of a config's values on the wire, R8's limit.
std::size_t EncodedSize(const Values &values);

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_CORE_VALUES_H_
