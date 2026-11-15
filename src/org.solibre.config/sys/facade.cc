// The facade: `config.h`'s non-template classes, over the untyped schema.
#include <algorithm>
#include <cstddef>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "config.h"
#include "core/schema.h"
#include "core/types.h"
#include "internal.h"

namespace solibre::config::detail {

struct SchemaData {
  SchemaTree tree;
};

struct SchemaBuilder::Impl {
  SchemaTree tree;
  /// The names of the groups being built, from the top.
  std::vector<std::string> groups;
  /// The first rule the typed half saw broken.
  std::string failure;
};

SchemaBuilder::SchemaBuilder() : impl_(std::make_unique<Impl>()) {}
SchemaBuilder::~SchemaBuilder() = default;
SchemaBuilder::SchemaBuilder(SchemaBuilder &&) noexcept = default;
SchemaBuilder &SchemaBuilder::operator=(SchemaBuilder &&) noexcept = default;

namespace {

// An entry of the schema under the groups being built.
KeySpec EntryOf(const std::vector<std::string> &groups, std::string_view name,
                Member member) {
  KeySpec spec;
  spec.name = std::string(name);
  spec.depth = static_cast<unsigned>(groups.size());
  for (const std::string &group : groups) {
    spec.path += group + '/';
  }
  spec.path += spec.name;
  spec.member = member;
  return spec;
}

Constraints ConstraintsOf(const Limits &limits) {
  Constraints constraints;
  if (limits.int_range.has_value()) {
    constraints.has_range = true;
    constraints.int_min = limits.int_range->min;
    constraints.int_max = limits.int_range->max;
  }
  if (limits.double_range.has_value()) {
    constraints.has_range = true;
    constraints.min = limits.double_range->min;
    constraints.max = limits.double_range->max;
  }
  if (limits.max_length.has_value()) {
    constraints.max_length = limits.max_length->bytes;
  }
  if (limits.max_count.has_value()) {
    constraints.max_count = limits.max_count->count;
  }
  constraints.enum_names = limits.enum_names;
  return constraints;
}

}  // namespace

void SchemaBuilder::AddKey(std::string_view name, Kind kind,
                           const Limits &limits, Value default_value,
                           Member member) {
  KeySpec spec = EntryOf(impl_->groups, name, member);
  spec.kind = kind;
  spec.constraints = ConstraintsOf(limits);
  spec.default_value = std::move(default_value);
  impl_->tree.Add(std::move(spec));
}

void SchemaBuilder::BeginGroup(std::string_view name, Member member) {
  KeySpec spec = EntryOf(impl_->groups, name, member);
  spec.is_group = true;
  impl_->tree.Add(std::move(spec));
  impl_->groups.emplace_back(name);
}

void SchemaBuilder::EndGroup() { impl_->groups.pop_back(); }

void SchemaBuilder::AddStep(int from, std::vector<MigrationOp> ops) {
  impl_->tree.steps.push_back(
      MigrationStep{.from = from, .ops = std::move(ops)});
}

void SchemaBuilder::Fail(std::string_view name, std::string_view problem) {
  if (impl_->failure.empty()) {
    impl_->failure = EntryOf(impl_->groups, name, Member{}).path +
                     ": rule 4: " + std::string(problem);
  }
}

std::expected<std::shared_ptr<const SchemaData>, Error> SchemaBuilder::Build(
    int version) {
  if (!impl_->failure.empty()) {
    return std::unexpected(Error{Refusal::kInvalidSchema, impl_->failure});
  }
  impl_->tree.version = version;
  std::ranges::sort(impl_->tree.steps, {}, &MigrationStep::from);
  if (auto checked = Check(impl_->tree); !checked.has_value()) {
    return std::unexpected(checked.error());
  }
  auto data = std::make_shared<SchemaData>();
  data->tree = impl_->tree;
  return data;
}

SchemaTree TreeOf(const SchemaData &data) { return data.tree; }

}  // namespace solibre::config::detail
