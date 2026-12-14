// The protocol between the library and the service, version 1 (config-service
// R44, R45): its messages as plain structs, their bytes, and the decoders that
// turn any bytes into one message or a rejection. Pure; no system call.
#ifndef SOLIBRE_CONFIG_CORE_PROTOCOL_H_
#define SOLIBRE_CONFIG_CORE_PROTOCOL_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include "schema.h"
#include "types.h"

namespace solibre::config {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// The most bytes of a message (the spec's Limits); a longer one is rejected.
inline constexpr std::size_t kMaxMessageBytes = std::size_t{64} * 1024;

/// The one protocol version the library and the service speak (R44).
inline constexpr std::uint16_t kProtocolVersion = 1;

/// The scope of an `open`. `user` is reserved: the service refuses it.
enum class WireScope : std::uint8_t { kEdition = 0, kMachine = 1, kUser = 2 };

/// The refusals of the spec's Refusals, as `refused` carries them.
enum class WireRefusal : std::uint8_t {
  kUnsupportedVersion = 1,
  kInvalidName,
  kInvalidSchema,
  kNotPermitted,
  kLimit
};

/// What R18's line, Open's error and the service's log call a refusal.
[[nodiscard]] const char *RefusalName(WireRefusal refusal);

/// A key path and a value, as `write`, `written` and `changed` carry them.
struct KeyValue {
  std::string path;
  Value value;

  bool operator==(const KeyValue &) const = default;
};

/// The lowest and highest protocol version the client speaks, and its app id.
struct Hello {
  std::uint16_t lowest = 0;
  std::uint16_t highest = 0;
  std::string app;

  bool operator==(const Hello &) const = default;
};

/// Opens a config: its scope, its name, and the schema with its defaults and
/// migrations, which holds the schema version.
struct Open {
  WireScope scope = WireScope::kEdition;
  std::string name;
  SchemaTree schema;

  bool operator==(const Open &) const = default;
};

/// Sets keys of the config with this handle.
struct Write {
  std::uint32_t handle = 0;
  std::vector<KeyValue> keys;

  bool operator==(const Write &) const = default;
};

struct Close {
  std::uint32_t handle = 0;

  bool operator==(const Close &) const = default;
};

/// The protocol version the service speaks with this client.
struct Welcome {
  std::uint16_t version = 0;

  bool operator==(const Welcome &) const = default;
};

struct Refused {
  WireRefusal refusal = WireRefusal::kLimit;

  bool operator==(const Refused &) const = default;
};

/// The effective values of a config just opened, one for each key, by `KeyId`.
struct Opened {
  std::uint32_t handle = 0;
  std::vector<Value> values;

  bool operator==(const Opened &) const = default;
};

/// Each key a write named that was not applied, with the value the service
/// holds for it (R39).
struct Written {
  std::uint32_t handle = 0;
  std::vector<KeyValue> rejected;

  bool operator==(const Written &) const = default;
};

/// The keys that changed, with their effective values.
struct Changed {
  std::uint32_t handle = 0;
  std::vector<KeyValue> changed;

  bool operator==(const Changed &) const = default;
};

using ClientMessage = std::variant<Hello, Open, Write, Close>;
using ServiceMessage = std::variant<Welcome, Refused, Opened, Written, Changed>;

/// Why bytes are no message: `truncated`, `nonzero flags`, `unknown kind`,
/// `unknown tag`, `count past a limit`, `not UTF-8`, `bad structure`,
/// `trailing bytes` or `message too long`.
struct Rejection {
  std::string reason;

  bool operator==(const Rejection &) const = default;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The bytes of a message, little-endian: a `u16` kind and a `u16` of flags
/// that is 0, then its fields. A string is a `u16` length and its UTF-8 bytes;
/// a value is a `u8` tag and its payload, a list being the tag, a `u8` element
/// tag, a `u16` count and each element's payload; a schema is as
/// `EncodedSchemaSize` says.
std::vector<std::byte> Encode(const ClientMessage &message);
std::vector<std::byte> Encode(const ServiceMessage &message);

/// The message the bytes are, or why they are none. Any bytes give one or the
/// other, whatever their length and content: this is the service's decoder, the
/// one R45 fuzzes.
std::expected<ClientMessage, Rejection> DecodeClient(
    std::span<const std::byte> bytes);
std::expected<ServiceMessage, Rejection> DecodeService(
    std::span<const std::byte> bytes);

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_CORE_PROTOCOL_H_
