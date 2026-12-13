#include <solibre/toolkit/area_text.h>

#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/error.h>

#include "core/area_text_body.h"

namespace solibre::toolkit {

AreaText::AreaText() = default;

AreaText::AreaText(std::shared_ptr<const detail::AreaTextBody> body)
    : body_(std::move(body)) {}

AreaText::AreaText(const AreaText &other) = default;

AreaText &AreaText::operator=(const AreaText &other) = default;

AreaText::AreaText(AreaText &&other) noexcept = default;

AreaText &AreaText::operator=(AreaText &&other) noexcept = default;

AreaText::~AreaText() = default;

std::size_t AreaText::Size() const { return body_ ? body_->Size() : 0; }

void AreaText::ForEachChunk(
    const std::function<void(std::string_view)> &visit) const {
  if (body_) {
    body_->ForEachChunk(visit);
  }
}

std::expected<std::string, Error> AreaText::Copy(std::size_t begin,
                                                 std::size_t end) const {
  if (body_) {
    return body_->Copy(begin, end);
  }
  if (begin > end || end > 0) {
    return std::unexpected(Error::kOutOfRange);
  }
  return std::string();
}

bool AreaText::operator==(const AreaText &other) const {
  if (body_ == other.body_) {
    return true;
  }
  if (!body_ || !other.body_) {
    return Size() == other.Size();
  }
  return body_->Equals(*other.body_);
}

}  // namespace solibre::toolkit
