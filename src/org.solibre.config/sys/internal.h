// What the probe and the tests reach beyond the public header: each key of a
// schema by `KeyId`, and a key's value read from or written to a `T`. This is
// the only definition of `detail::Internal`, which `config.h` declares and
// names as a friend. Not part of the app's promise.
#ifndef SOLIBRE_CONFIG_SYS_INTERNAL_H_
#define SOLIBRE_CONFIG_SYS_INTERNAL_H_

#include <expected>
#include <string>
#include <utility>
#include <vector>

#include "config.h"
#include "core/schema.h"
#include "core/types.h"

namespace solibre::config::detail {

/// A copy of the untyped schema; defined in the library.
SchemaTree TreeOf(const SchemaData &data);

struct Internal {
  /// Opens a Config that connects to `socket_path`.
  template <class T>
  static std::expected<Config<T>, Error> Open(const Options &options,
                                              const Schema<T> &schema,
                                              const std::string &socket_path) {
    auto session = Session::OpenAt(schema.data_, options, socket_path);
    if (!session.has_value()) {
      return std::unexpected(session.error());
    }
    return Config<T>(std::move(*session), schema.bindings_);
  }

  /// The untyped schema of `schema`.
  template <class T>
  static SchemaTree Tree(const Schema<T> &schema) {
    return TreeOf(*schema.data_);
  }

  /// The key `id` of `values`, as a `Value`.
  template <class T>
  static Value Read(const Schema<T> &schema, const T &values, KeyId id) {
    return (*schema.bindings_)[id].read(values);
  }

  /// Sets the key `id` of `values` from `value`.
  template <class T>
  static void Write(const Schema<T> &schema, T &values, KeyId id,
                    const Value &value) {
    (*schema.bindings_)[id].write(values, value);
  }
};

}  // namespace solibre::config::detail

#endif  // SOLIBRE_CONFIG_SYS_INTERNAL_H_
