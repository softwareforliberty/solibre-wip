// A text area's text, read only (text-editor R12).
#ifndef SOLIBRE_TOOLKIT_AREA_TEXT_H_
#define SOLIBRE_TOOLKIT_AREA_TEXT_H_

// jscpd:ignore-start (each header names what it uses)
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
class AreaTextAccess;
class AreaTextBody;
}  // namespace detail

/// A text area's text as it was when the handle was made, which never changes.
/// A copy of a handle costs nothing and shares the bytes, which stay alive as
/// long as any handle to them does, so a text of any size is read without
/// being copied.
class SOLIBRE_TOOLKIT_EXPORT AreaText {
 public:
  /// The empty text.
  AreaText();
  /// Shares `other`'s bytes.
  AreaText(const AreaText &other);
  /// Shares `other`'s bytes in place of its own.
  AreaText &operator=(const AreaText &other);
  /// Takes `other`'s bytes, which it leaves empty.
  AreaText(AreaText &&other) noexcept;
  /// Takes `other`'s bytes in place of its own, which it leaves empty.
  AreaText &operator=(AreaText &&other) noexcept;
  /// Lets go of the bytes, which stay while another handle holds them.
  ~AreaText();

  /// The text's size in bytes.
  [[nodiscard]] std::size_t Size() const;
  /// Calls `visit` with the bytes of each chunk in order, none of them empty.
  /// The views live as long as any handle to the text does.
  void ForEachChunk(const std::function<void(std::string_view)> &visit) const;
  /// The bytes `[begin, end)` as a string: `Error::kOutOfRange` for a range
  /// past `Size()` or a `begin` after `end`, and `Error::kNoMemory` for a
  /// string the toolkit cannot hold.
  [[nodiscard]] std::expected<std::string, Error> Copy(std::size_t begin,
                                                       std::size_t end) const;
  /// Whether both texts hold the same bytes.
  [[nodiscard]] bool operator==(const AreaText &other) const;

 private:
  friend class detail::AreaTextAccess;

  explicit AreaText(std::shared_ptr<const detail::AreaTextBody> body);

  std::shared_ptr<const detail::AreaTextBody> body_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_AREA_TEXT_H_
