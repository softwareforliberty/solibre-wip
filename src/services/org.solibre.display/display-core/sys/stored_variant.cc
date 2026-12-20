#include "stored_variant.h"

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "config.h"
#include "core/messages.h"
#include "drawing/theme.h"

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

}  // namespace

struct StoredVariant::Impl {
  explicit Impl(const cfg::Options &options)
      : config(cfg::Config<VariantConfig>::OpenOrInMemory(
            options, VariantSchema(), CannotKeepVariantMessage({}))) {}

  // The core's edge reads it directly; the struct is private to this file.
  // NOLINTNEXTLINE(misc-non-private-member-variables-in-classes)
  cfg::Config<VariantConfig> config;
};

StoredVariant::StoredVariant(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}

StoredVariant::~StoredVariant() = default;

StoredVariant StoredVariant::Open() {
  return StoredVariant(std::make_unique<Impl>(kOptions));
}

StoredVariant StoredVariant::OpenAt(const std::string &socket_path) {
  cfg::Options options = kOptions;
  options.socket_path = socket_path;
  return StoredVariant(std::make_unique<Impl>(options));
}

void StoredVariant::AwaitFirst(std::chrono::steady_clock::time_point deadline) {
  impl_->config.AwaitSynced(deadline);
}

Variant StoredVariant::Current() const { return impl_->config.Get().variant; }

int StoredVariant::EventFd() const { return impl_->config.EventFd(); }

void StoredVariant::Dispatch(const std::function<void(Variant)> &on_change) {
  const Variant before = Current();
  impl_->config.Dispatch();
  if (Current() != before) {
    on_change(Current());
  }
}

void StoredVariant::Store(Variant variant) {
  impl_->config.Edit(
      [variant](VariantConfig &values) { values.variant = variant; });
}

}  // namespace solibre::display
