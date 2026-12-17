#include <solibre/toolkit/descriptor_watch.h>

#include <cstdint>
#include <memory>
#include <utility>

#include "core/watches.h"

namespace solibre::toolkit {

DescriptorWatch::DescriptorWatch(std::weak_ptr<detail::Watches> watches,
                                 std::uint32_t id)
    : watches_(std::move(watches)), id_(id) {}

DescriptorWatch::DescriptorWatch(DescriptorWatch &&other) noexcept
    : watches_(std::move(other.watches_)), id_(std::exchange(other.id_, 0)) {}

DescriptorWatch &DescriptorWatch::operator=(DescriptorWatch &&other) noexcept {
  if (this != &other) {
    End();
    watches_ = std::move(other.watches_);
    id_ = std::exchange(other.id_, 0);
  }
  return *this;
}

DescriptorWatch::~DescriptorWatch() { End(); }

void DescriptorWatch::End() {
  if (const auto watches = watches_.lock()) {
    watches->Remove(id_);
  }
  watches_.reset();
  id_ = 0;
}

}  // namespace solibre::toolkit
