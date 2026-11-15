// The names a config is addressed by, and the text rule of its strings. Pure;
// no system call.
#ifndef SOLIBRE_CONFIG_CORE_NAMES_H_
#define SOLIBRE_CONFIG_CORE_NAMES_H_

#include <string_view>

namespace solibre::config {

/// An app id: a bundle id, two or more labels of lower-case letters, digits
/// and inner dashes joined by `.`, at most 224 bytes (the spec's Definitions).
bool IsAppId(std::string_view text);

/// A config name: `[a-z0-9]+(-[a-z0-9]+)*`, 1 to 64 bytes.
bool IsConfigName(std::string_view text);

/// A key name: `[a-z][a-z0-9]*(-[a-z0-9]+)*`, 1 to 64 bytes.
bool IsKeyName(std::string_view text);

/// A key path: 1 to 8 key names joined by `/`.
bool IsKeyPath(std::string_view text);

/// Whether the text is well-formed UTF-8: no stray continuation byte, overlong
/// form, surrogate or value above U+10FFFF.
bool IsUtf8(std::string_view text);

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_CORE_NAMES_H_
