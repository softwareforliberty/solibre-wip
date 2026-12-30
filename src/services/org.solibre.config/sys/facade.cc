// The facade: `config.h`'s non-template classes, over the untyped schema and
// the engine, which stay private to the library.
#include <unistd.h>

#include <solibre/paths.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <deque>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "config.h"
#include "core/client.h"
#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"
#include "engine.h"
#include "internal.h"
#include "kit/clock.h"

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
    return std::unexpected(
        Error{.refusal = Refusal::kInvalidSchema, .message = impl_->failure});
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

namespace {

// Room for the socket's path.
constexpr std::size_t kPathBytes = 256;

// The service's socket (R50, R67), in its bundle's runtime folder. The bundle
// is the service's own id, the config bundle's.
std::string DefaultSocketPath() {
  std::array<char, kPathBytes> path{};
  // The format is the generated header's literal; snprintf is variadic.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  std::snprintf(path.data(), path.size(),  // Flawfinder: ignore
                SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE_BUNDLE_SOCKET_FMT,
                SOLIBRE_CONFIG_BUNDLE);
  return path.data();
}

}  // namespace

struct Session::Impl {
  /// The engine of a Config that has a service to ask, else none.
  std::unique_ptr<Engine> engine;
  /// The session of an In-memory Config, never connected, else none.
  std::unique_ptr<ClientSession> memory;
  /// The change events the last `Dispatch` brought, not yet given out.
  std::deque<ChangeEvent> events;
  /// The values the last event given out leaves, which its `Event` points at.
  Values shown;
};

Session::Session(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Session::~Session() = default;
Session::Session(Session &&) noexcept = default;
Session &Session::operator=(Session &&) noexcept = default;

std::expected<Session, Error> Session::Open(
    const std::shared_ptr<const SchemaData> &schema, const Options &options) {
  const std::string socket_path = options.socket_path.empty()
                                      ? DefaultSocketPath()
                                      : std::string(options.socket_path);
  auto engine = Engine::Open(schema->tree, options, socket_path);
  if (!engine.has_value()) {
    return std::unexpected(engine.error());
  }
  auto impl = std::make_unique<Impl>();
  impl->engine = std::move(*engine);
  return Session(std::move(impl));
}

Session Session::OpenOrInMemory(const std::shared_ptr<const SchemaData> &schema,
                                const Options &options, std::string_view lead) {
  auto opened = Open(schema, options);
  if (opened.has_value()) {
    return std::move(*opened);
  }
  // One write, so that the line is not broken by another program's.
  const std::string line = std::string(lead) + opened.error().message + '\n';
  static_cast<void>(::write(STDERR_FILENO, line.data(), line.size()));
  auto impl = std::make_unique<Impl>();
  impl->memory =
      std::make_unique<ClientSession>(schema->tree, SessionOptionsOf(options));
  return Session(std::move(impl));
}

std::vector<std::string> Session::Edit(
    std::span<const std::pair<KeyId, Value>> changes) {
  std::vector<KeyChange> keys;
  keys.reserve(changes.size());
  for (const auto &[key, value] : changes) {
    keys.push_back(KeyChange{.key = key, .value = value});
  }
  if (impl_->memory) {
    return impl_->memory->Edit(keys, kit::NowMs());
  }
  return impl_->engine->Edit(keys);
}

std::span<const Value> Session::Current() const {
  return impl_->memory ? impl_->memory->Current() : impl_->engine->Current();
}

void Session::Dispatch() {
  if (impl_->memory) {
    return;
  }
  for (ChangeEvent &event : impl_->engine->Dispatch()) {
    impl_->events.push_back(std::move(event));
  }
}

std::optional<Event> Session::NextEvent() {
  if (impl_->events.empty()) {
    return std::nullopt;
  }
  const ChangeEvent event = std::move(impl_->events.front());
  impl_->events.pop_front();
  impl_->shown = impl_->engine->Overlay(event);
  return Event{.changed = ChangedKeys(event.paths), .values = impl_->shown};
}

int Session::EventFd() const {
  return impl_->memory ? -1 : impl_->engine->EventFd();
}

bool Session::Synced() const {
  return impl_->memory || impl_->engine->Synced();
}

void Session::Save() {
  if (impl_->memory) {
    impl_->memory->Save(kit::NowMs());
    return;
  }
  impl_->engine->Save();
}

bool Session::Block(std::chrono::steady_clock::time_point deadline) {
  return impl_->memory ? false : impl_->engine->Block(deadline);
}

}  // namespace solibre::config::detail
