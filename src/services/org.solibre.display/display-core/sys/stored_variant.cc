#include "stored_variant.h"

#include <poll.h>  // NOLINT(misc-include-cleaner): musl and glibc both have it.

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "config.h"
#include "core/messages.h"
#include "drawing/theme.h"
#include "kit/clock.h"
#include "output.h"

namespace solibre::display {

namespace {

namespace cfg = solibre::config;

// The config of the spec's Stored variant: one key, `variant`.
struct VariantConfig {
  Variant variant = Variant::kLight;
};

constexpr int kSchemaVersion = 1;
constexpr cfg::Options kOptions{.app = "org.solibre.display",
                                .name = "variant"};

// The schema: `variant` is `light` or `dark`, and `light` by default.
cfg::Schema<VariantConfig> VariantSchema() {
  auto schema = cfg::Schema<VariantConfig>::Builder(kSchemaVersion)
                    .Key("variant", &VariantConfig::variant,
                         cfg::OneOf<Variant>{{Variant::kLight, "light"},
                                             {Variant::kDark, "dark"}})
                    .Build();
  // The schema is fixed in this file, so it builds or the core is wrong.
  return *schema;
}

// Waits for `fd` to be readable for at most `wait_ms`.
// NOLINTBEGIN(misc-include-cleaner)
// poll.h is the header musl and glibc both have; the check wants glibc's
// <sys/poll.h>.
void WaitReadable(int fd, double wait_ms) {
  pollfd wait{.fd = fd, .events = POLLIN, .revents = 0};
  // Rounded up, so that less than a millisecond left does not spin.
  const double rounded = std::ceil(std::max(wait_ms, 0.0));
  static_cast<void>(::poll(&wait, 1, static_cast<int>(rounded)));
}

// The library's config for the variant when it opened, else nothing, after
// printing why (R33).
template <typename Opened>
std::unique_ptr<cfg::Config<VariantConfig>> Kept(Opened opened) {
  if (!opened.has_value()) {
    PrintError(CannotKeepVariantMessage(opened.error().message));
    return nullptr;
  }
  return std::make_unique<cfg::Config<VariantConfig>>(std::move(*opened));
}
// NOLINTEND(misc-include-cleaner)

}  // namespace

struct StoredVariant::Impl {
  // Nothing after a refused `Open`.
  std::unique_ptr<cfg::Config<VariantConfig>> config;
};

StoredVariant::StoredVariant(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}

StoredVariant::~StoredVariant() = default;

StoredVariant StoredVariant::Open() {
  auto impl = std::make_unique<Impl>();
  impl->config =
      Kept(cfg::Config<VariantConfig>::Open(kOptions, VariantSchema()));
  return StoredVariant(std::move(impl));
}

StoredVariant StoredVariant::OpenAt(const std::string &socket_path) {
  auto impl = std::make_unique<Impl>();
  cfg::Options options = kOptions;
  options.socket_path = socket_path;
  impl->config =
      Kept(cfg::Config<VariantConfig>::Open(options, VariantSchema()));
  return StoredVariant(std::move(impl));
}

void StoredVariant::AwaitFirst(double deadline_ms) {
  if (!impl_->config) {
    return;
  }
  cfg::Config<VariantConfig> &config = *impl_->config;
  while (true) {
    config.Dispatch();
    const double left = deadline_ms - kit::NowMs();
    if (config.Synced() || left <= 0) {
      return;
    }
    WaitReadable(config.EventFd(), left);
  }
}

Variant StoredVariant::Current() const {
  return impl_->config ? impl_->config->Get().variant : Variant::kLight;
}

int StoredVariant::EventFd() const {
  return impl_->config ? impl_->config->EventFd() : -1;
}

void StoredVariant::Dispatch(const std::function<void(Variant)> &on_change) {
  if (!impl_->config) {
    return;
  }
  const Variant before = Current();
  impl_->config->Dispatch();
  if (Current() != before) {
    on_change(Current());
  }
}

void StoredVariant::Store(Variant variant) {
  if (!impl_->config) {
    return;
  }
  impl_->config->Edit(
      [variant](VariantConfig &values) { values.variant = variant; });
}

}  // namespace solibre::display
