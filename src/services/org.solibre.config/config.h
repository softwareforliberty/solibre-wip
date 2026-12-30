// The config library: the one header an app includes. An app declares its
// settings as a plain struct whose member initialisers are the defaults, binds
// members to keys with a typed builder, and opens a config by app id, name and
// scope. From then on it reads values that are always valid, edits them, and
// gets typed change events through its own event loop. It never sees a file
// path or a format, and never handles a config error.
//
// No exceptions, no threads. A Config is used from one thread.
#ifndef SOLIBRE_CONFIG_CONFIG_H_
#define SOLIBRE_CONFIG_CONFIG_H_

#include <algorithm>
#include <bit>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "core/types.h"

/// The config library: the values an app declares, reads, edits and hears of.
namespace solibre::config {

/// What an app opens a config with.
struct Options {
  /// The app id, such as `org.solibre.paint`.
  std::string_view app;
  /// The config name, such as `settings`.
  std::string_view name;
  /// Where the config lives.
  Scope scope = Scope::kEdition;
  /// Whether Edit sends at once (merged, at most every 50 ms), or waits for
  /// Save.
  bool autosave = true;
  /// The socket to connect to, for tests: empty is the service's own. Written
  /// out so that an Options built with fewer fields still compiles clean of
  /// -Wmissing-field-initializers.
  // NOLINTNEXTLINE(readability-redundant-string-init)
  std::string_view socket_path = "";
};

/// The keys one change event is for, in schema order.
class ChangedKeys {
 public:
  /// No keys.
  ChangedKeys() = default;
  /// The keys at `paths`, in schema order.
  explicit ChangedKeys(std::vector<std::string> paths)
      : paths_(std::move(paths)) {}

  /// Whether the key at `path`, such as `initial-states/color`, changed.
  [[nodiscard]] bool Contains(std::string_view path) const {
    return std::ranges::find(paths_, path) != paths_.end();
  }
  // The names a range-based for needs.
  // NOLINTBEGIN(readability-identifier-naming)
  /// The first key path.
  [[nodiscard]] auto begin() const { return paths_.begin(); }
  /// One past the last key path.
  [[nodiscard]] auto end() const { return paths_.end(); }
  // NOLINTEND(readability-identifier-naming)
  /// How many keys changed.
  [[nodiscard]] std::size_t Size() const { return paths_.size(); }

 private:
  std::vector<std::string> paths_;
};

/// The values of an enum key, each with its name in the file.
template <class E>
class OneOf {
 public:
  /// The values of `list`, each with its name in the file.
  OneOf(std::initializer_list<std::pair<E, std::string_view>> list) {
    for (const auto &[value, name] : list) {
      entries_.emplace_back(value, std::string(name));
    }
  }

  /// Each value with its name, in the order given.
  [[nodiscard]] const std::vector<std::pair<E, std::string>> &Entries() const {
    return entries_;
  }

 private:
  std::vector<std::pair<E, std::string>> entries_;
};

/// Moves the node at `from`, a key or a whole group, to `to`, making the
/// groups along `to`.
inline MigrationOp Rename(std::string_view from, std::string_view to) {
  return MoveOp{.from = std::string(from), .to = std::string(to)};
}

/// The same as `Rename`.
inline MigrationOp Move(std::string_view from, std::string_view to) {
  return Rename(from, to);
}

/// Removes the node at `path`.
inline MigrationOp Drop(std::string_view path) {
  return DropOp{.path = std::string(path)};
}

/// Replaces each string value, or element of a list of strings, that equals an
/// old name with its new one.
inline MigrationOp MapEnum(
    std::string_view path,
    std::initializer_list<std::pair<std::string_view, std::string_view>> map) {
  MapEnumOp op{.path = std::string(path), .map = {}};
  for (const auto &[from, to] : map) {
    op.map.emplace_back(std::string(from), std::string(to));
  }
  return op;
}

/// Converts the value at `path` as the spec's Migrations say.
inline MigrationOp Convert(std::string_view path, Conversion conversion) {
  return ConvertOp{.path = std::string(path), .conversion = conversion};
}

namespace detail {

/// The untyped schema; defined in the library.
struct SchemaData;

/// A friend of `Schema` for the probe and the tests.
/// Declared here and defined only in `sys/internal.h`.
struct Internal;

/// One change event: the keys that changed, and the values it leaves by
/// `KeyId`, which stay valid until the next call that gives an event.
struct Event {
  ChangedKeys changed;
  std::span<const Value> values;
};

/// A key's constraints in the vocabulary of `core/types.h`, as the typed
/// half passes them to the facade.
struct Limits {
  std::optional<Range<std::int64_t>> int_range;
  std::optional<Range<double>> double_range;
  std::optional<MaxLength> max_length;
  std::optional<MaxCount> max_count;
  EnumNames enum_names;
};

/// The typed builder's calls into the untyped schema.
class SchemaBuilder {
 public:
  SchemaBuilder();
  ~SchemaBuilder();
  SchemaBuilder(SchemaBuilder &&) noexcept;
  SchemaBuilder &operator=(SchemaBuilder &&) noexcept;
  SchemaBuilder(const SchemaBuilder &) = delete;
  SchemaBuilder &operator=(const SchemaBuilder &) = delete;

  /// Adds the key `name` to the group being built, or to the top.
  void AddKey(std::string_view name, Kind kind, const Limits &limits,
              Value default_value, Member member);
  /// Starts the group `name`, whose keys the next calls add.
  void BeginGroup(std::string_view name, Member member);
  void EndGroup();
  void AddStep(int from, std::vector<MigrationOp> ops);
  /// Records a rule 4 the typed half saw the key `name` break, which `Build`
  /// reports.
  void Fail(std::string_view name, std::string_view problem);
  /// The schema of version `version`, or `invalid-schema` naming the key path
  /// and the first rule the schema breaks.
  std::expected<std::shared_ptr<const SchemaData>, Error> Build(int version);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/// One Config's engine and session; defined in the library.
class Session {
 public:
  static std::expected<Session, Error> Open(
      const std::shared_ptr<const SchemaData> &schema, const Options &options);
  /// As `Open`; when it refuses, says so on standard error after `lead`, and
  /// gives a session with no engine that keeps its values in memory.
  static Session OpenOrInMemory(const std::shared_ptr<const SchemaData> &schema,
                                const Options &options, std::string_view lead);
  ~Session();
  Session(Session &&) noexcept;
  Session &operator=(Session &&) noexcept;
  Session(const Session &) = delete;
  Session &operator=(const Session &) = delete;

  /// Applies the keys of `changes`, and gives the paths that kept their
  /// value.
  std::vector<std::string> Edit(
      std::span<const std::pair<KeyId, Value>> changes);
  /// The values Get serves, one for each key by `KeyId`.
  [[nodiscard]] std::span<const Value> Current() const;
  /// Does the work that is due, and holds the change events it brought.
  void Dispatch();
  /// The next change event, or none once they are done.
  std::optional<Event> NextEvent();
  [[nodiscard]] int EventFd() const;
  [[nodiscard]] bool Synced() const;
  void Save();
  /// Blocks until the descriptor is readable or `deadline`; false once the
  /// deadline has passed, or when there is no descriptor.
  bool Block(std::chrono::steady_clock::time_point deadline);

 private:
  struct Impl;
  explicit Session(std::unique_ptr<Impl> impl);
  std::unique_ptr<Impl> impl_;
};

// ── The member types a key can bind ─────────────────────────────────────────

template <class M>
concept ConfigScalar = std::same_as<M, bool> || std::same_as<M, std::int64_t> ||
                       std::same_as<M, double> ||
                       std::same_as<M, std::string> || std::same_as<M, Colour>;

template <class M>
concept ConfigEnum = std::is_enum_v<M>;

template <class M>
concept ConfigElement = ConfigScalar<M> || ConfigEnum<M>;

/// A list member's element type, and whether `M` is a list.
template <class M>
struct ListOf {
  static constexpr bool kIs = false;
  using Element = M;
};
template <class S>
struct ListOf<std::vector<S>> {
  static constexpr bool kIs = true;
  using Element = S;
};

/// A member type a key can bind: a scalar, an enum or a list of either.
template <class M>
concept ConfigMember = ConfigElement<typename ListOf<M>::Element>;

/// A member type a group can bind: a struct that is none of those.
template <class M>
concept ConfigGroup = std::is_class_v<M> && !ConfigMember<M> &&
                      std::is_default_constructible_v<M>;

template <class C>
struct IsOneOf : std::false_type {};
template <class E>
struct IsOneOf<OneOf<E>> : std::true_type {};

/// Whether the constraint `C` fits a key whose element type is `Element`.
template <class C, class Element, bool kIsList>
struct Fits : std::false_type {};
template <class V, class Element, bool kIsList>
struct Fits<Range<V>, Element, kIsList>
    : std::bool_constant<
          (std::same_as<Element, std::int64_t> && std::integral<V>) ||
          (std::same_as<Element, double> && std::is_arithmetic_v<V>)> {};
template <class Element, bool kIsList>
struct Fits<MaxLength, Element, kIsList>
    : std::bool_constant<std::same_as<Element, std::string>> {};
template <class Element, bool kIsList>
struct Fits<MaxCount, Element, kIsList> : std::bool_constant<kIsList> {};
template <class E, class Element, bool kIsList>
struct Fits<OneOf<E>, Element, kIsList>
    : std::bool_constant<std::is_enum_v<Element> && std::same_as<E, Element>> {
};

template <class C, class M>
concept FitsKey = Fits<C, typename ListOf<M>::Element, ListOf<M>::kIs>::value;

/// Every constraint fits the member's type.
template <class M, class... Cs>
concept EveryConstraintFits = (FitsKey<Cs, M> && ...);

/// An enum member names its values with a `OneOf`.
template <class M, class... Cs>
concept EnumHasOneOf =
    !ConfigEnum<typename ListOf<M>::Element> || (IsOneOf<Cs>::value || ...);

/// A list member bounds its length with a `MaxCount`.
template <class M, class... Cs>
concept ListHasMaxCount =
    !ListOf<M>::kIs || (std::same_as<Cs, MaxCount> || ...);

/// A group's callback takes the builder of the group's struct.
template <class F, class G>
concept GroupCallback = std::invocable<F, G &>;

// ── Between a member and a `Value` ──────────────────────────────────────────

/// An enum's values by their integers, and their names.
using EnumTable = std::vector<std::pair<std::int64_t, std::string>>;

template <class X>
constexpr Base BaseOf() {
  if constexpr (std::same_as<X, bool>) {
    return Base::kBool;
  } else if constexpr (std::same_as<X, std::int64_t>) {
    return Base::kInt;
  } else if constexpr (std::same_as<X, double>) {
    return Base::kDouble;
  } else if constexpr (std::same_as<X, std::string>) {
    return Base::kString;
  } else if constexpr (std::same_as<X, Colour>) {
    return Base::kColour;
  } else {
    return Base::kEnum;
  }
}

template <class X>
Scalar ToScalar(const X &element, const EnumTable &table) {
  if constexpr (std::is_enum_v<X>) {
    const auto number = static_cast<std::int64_t>(element);
    for (const auto &[value, name] : table) {
      if (value == number) {
        return name;
      }
    }
    return std::string();
  } else {
    return element;
  }
}

template <class X>
void FromScalar(X &element, const Scalar &scalar, const EnumTable &table) {
  if constexpr (std::is_enum_v<X>) {
    if (const auto *name = std::get_if<std::string>(&scalar)) {
      for (const auto &[value, text] : table) {
        if (text == *name) {
          element = static_cast<X>(value);
          return;
        }
      }
    }
  } else if (const auto *held = std::get_if<X>(&scalar)) {
    element = *held;
  }
}

template <class M>
Value ToValue(const M &member, const EnumTable &table) {
  using Element = ListOf<M>::Element;
  if constexpr (ListOf<M>::kIs) {
    std::vector<Scalar> list;
    list.reserve(member.size());
    // A list of bool gives its elements as proxies, which convert to bool.
    // NOLINTNEXTLINE(performance-implicit-conversion-in-loop)
    for (const Element &element : member) {
      list.push_back(ToScalar<Element>(element, table));
    }
    return Value::List(std::move(list));
  } else {
    return std::visit([](const auto &held) { return Value{held}; },
                      ToScalar<Element>(member, table));
  }
}

template <class M>
void FromValue(M &member, const Value &value, const EnumTable &table) {
  using Element = ListOf<M>::Element;
  if constexpr (ListOf<M>::kIs) {
    if (const auto *list = std::get_if<std::vector<Scalar>>(&value.data)) {
      member.clear();
      for (const Scalar &scalar : *list) {
        Element element{};
        FromScalar<Element>(element, scalar, table);
        member.push_back(std::move(element));
      }
    }
  } else {
    std::visit(
        [&member, &table](const auto &held) {
          using Held = std::decay_t<decltype(held)>;
          if constexpr (!std::is_same_v<Held, std::vector<Scalar>>) {
            FromScalar<Element>(member, Scalar(held), table);
          }
        },
        value.data);
  }
}

/// How one key of `S` is read into a `Value` and written back. A struct's
/// bindings are one per key, by `KeyId`; groups have none.
template <class S>
struct Binding {
  std::function<Value(const S &)> read;
  std::function<void(S &, const Value &)> write;
};

/// The byte offset of a member of `S` within it, taken from a default-made one.
template <class S, class M>
std::size_t OffsetOf(M S::*member) {
  const S sample{};
  return std::bit_cast<std::uintptr_t>(&(sample.*member)) -
         std::bit_cast<std::uintptr_t>(&sample);
}

// ── A constraint into the facade's `Limits` ─────────────────────────────────

template <class V>
void ApplyConstraint(Limits &limits, bool is_int, const Range<V> &range) {
  if (is_int) {
    limits.int_range =
        Range<std::int64_t>{.min = static_cast<std::int64_t>(range.min),
                            .max = static_cast<std::int64_t>(range.max)};
  } else {
    limits.double_range = Range<double>{.min = static_cast<double>(range.min),
                                        .max = static_cast<double>(range.max)};
  }
}

inline void ApplyConstraint(Limits &limits, bool /*is_int*/,
                            const MaxLength &length) {
  limits.max_length = length;
}

inline void ApplyConstraint(Limits &limits, bool /*is_int*/,
                            const MaxCount &count) {
  limits.max_count = count;
}

/// A `OneOf` names each value and name once; the `EnumTable` serves the
/// conversions, and the names go to `limits`. False when one repeats.
/// What a key's constraints give: the facade's `Limits`, the enum table for
/// the conversions, and whether a `OneOf` kept to one name and value each.
struct Applied {
  Limits limits;
  EnumTable table;
  bool unique = true;
};

template <class V>
void Apply(Applied &applied, bool is_int, const Range<V> &range) {
  ApplyConstraint(applied.limits, is_int, range);
}

inline void Apply(Applied &applied, bool is_int, const MaxLength &length) {
  ApplyConstraint(applied.limits, is_int, length);
}

inline void Apply(Applied &applied, bool is_int, const MaxCount &count) {
  ApplyConstraint(applied.limits, is_int, count);
}

template <class E>
void Apply(Applied &applied, bool /*is_int*/, const OneOf<E> &names) {
  for (const auto &[value, name] : names.Entries()) {
    const auto number = static_cast<std::int64_t>(value);
    for (const auto &[seen_value, seen_name] : applied.table) {
      applied.unique =
          applied.unique && seen_value != number && seen_name != name;
    }
    applied.table.emplace_back(number, name);
    applied.limits.enum_names.push_back(name);
  }
}

template <class Element, class... Cs>
Applied ApplyAll(const Cs &...constraints) {
  Applied applied;
  (Apply(applied, std::same_as<Element, std::int64_t>, constraints), ...);
  return applied;
}

template <class S>
class GroupBuilder;

/// The calls `Key` and `Group` share, for a struct `S` and the builder
/// `Derived` that returns itself so the calls chain.
template <class S, class Derived>
class BuilderCore {
 public:
  /// Binds the member `member` of `S` to the key `name`, with its constraints.
  template <class M, class... Cs>
    requires ConfigMember<M> && EveryConstraintFits<M, Cs...> &&
             EnumHasOneOf<M, Cs...> && ListHasMaxCount<M, Cs...>
  Derived &Key(std::string_view name, M S::*member, const Cs &...constraints) {
    using Element = ListOf<M>::Element;
    Applied applied = ApplyAll<Element>(constraints...);
    if (!applied.unique) {
      facade_->Fail(name, "OneOf names or values a name or a value twice");
    }
    const S sample{};
    facade_->AddKey(name, Kind{BaseOf<Element>(), ListOf<M>::kIs},
                    applied.limits, ToValue<M>(sample.*member, applied.table),
                    Member{base_ + OffsetOf<S, M>(member), sizeof(M)});
    const auto shared =
        std::make_shared<const EnumTable>(std::move(applied.table));
    bindings_.push_back({[member, shared](const S &s) {
                           return ToValue<M>(s.*member, *shared);
                         },
                         [member, shared](S &s, const Value &value) {
                           FromValue<M>(s.*member, value, *shared);
                         }});
    return Self();
  }

  /// Binds the struct member `member` of `S` to the group `name`; `fn`
  /// receives the builder of the group's struct.
  template <class G, class F>
    requires ConfigGroup<G> && GroupCallback<F, GroupBuilder<G>>
  Derived &Group(std::string_view name, G S::*member, F fn) {
    const std::size_t offset = base_ + OffsetOf<S, G>(member);
    facade_->BeginGroup(name, Member{.offset = offset, .size = sizeof(G)});
    GroupBuilder<G> inner(facade_, offset);
    fn(inner);
    facade_->EndGroup();
    for (const Binding<G> &bound : inner.Bindings()) {
      bindings_.push_back(
          {[member, read = bound.read](const S &s) { return read(s.*member); },
           [member, write = bound.write](S &s, const Value &value) {
             write(s.*member, value);
           }});
    }
    return Self();
  }

  /// The bindings of the keys added so far, by `KeyId`.
  [[nodiscard]] const std::vector<Binding<S>> &Bindings() const {
    return bindings_;
  }

 private:
  // Only the builder that derives from this can make one.
  friend Derived;

  BuilderCore(SchemaBuilder *facade, std::size_t base)
      : facade_(facade), base_(base) {}

  Derived &Self() { return static_cast<Derived &>(*this); }

  SchemaBuilder *facade_;
  std::size_t base_;
  std::vector<Binding<S>> bindings_;
};

/// The builder a group's callback receives.
template <class S>
class GroupBuilder : public BuilderCore<S, GroupBuilder<S>> {
 public:
  GroupBuilder(SchemaBuilder *facade, std::size_t base)
      : BuilderCore<S, GroupBuilder<S>>(facade, base) {}
};

}  // namespace detail

template <class T>
class Config;

/// A schema of `T`: its keys, their constraints, its migrations. Cheap to
/// copy; it holds nothing about where it is opened.
template <class T>
class Schema {
 public:
  /// Builds a schema of version `version`: `Key`, `Group` and `MigrateFrom`
  /// calls, then `Build`.
  class Builder : public detail::BuilderCore<T, Builder> {
   public:
    /// A builder of a schema of version `version`.
    explicit Builder(int version)
        : detail::BuilderCore<T, Builder>(&facade_, 0), version_(version) {}

    /// The step from version `n` to the next, as the spec's Migrations say.
    Builder &MigrateFrom(int n, std::initializer_list<MigrationOp> ops) {
      facade_.AddStep(n, std::vector<MigrationOp>(ops));
      return *this;
    }

    /// The schema, or `invalid-schema` naming the key path and the rule.
    std::expected<Schema, Error> Build() {
      auto data = facade_.Build(version_);
      if (!data.has_value()) {
        return std::unexpected(data.error());
      }
      Schema schema;
      schema.data_ = std::move(*data);
      schema.bindings_ =
          std::make_shared<const std::vector<detail::Binding<T>>>(
              this->Bindings());
      return schema;
    }

   private:
    detail::SchemaBuilder facade_;
    int version_;
  };

 private:
  friend class Config<T>;
  friend struct detail::Internal;

  std::shared_ptr<const detail::SchemaData> data_;
  std::shared_ptr<const std::vector<detail::Binding<T>>> bindings_;
};

/// One open config: `T`'s values, always valid.
template <class T>
class Config {
 public:
  /// What `OnChange` calls: the new values and the keys that changed.
  using Listener = std::function<void(const T &, const ChangedKeys &)>;

  /// Opens the config. It fails only for a name that breaks its rule, and for
  /// a schema, a permission or a limit the service refuses, or no descriptor
  /// for the event loop (R4).
  static std::expected<Config, Error> Open(const Options &options,
                                           const Schema<T> &schema) {
    auto session = detail::Session::Open(schema.data_, options);
    if (!session.has_value()) {
      return std::unexpected(session.error());
    }
    return Config(std::move(*session), schema.bindings_);
  }

  /// Opens the config as `Open` does and gives the Config it gives. When
  /// `Open` would refuse, for any reason, writes `lead`, the refusal's
  /// message and a newline to standard error in one write, and gives an
  /// In-memory Config instead: it keeps its values in memory, makes no
  /// connection and is always synced (R3, R4). Never fails.
  static Config OpenOrInMemory(const Options &options, const Schema<T> &schema,
                               std::string_view lead) {
    return Config(detail::Session::OpenOrInMemory(schema.data_, options, lead),
                  schema.bindings_);
  }

  /// The current values, with every bound key valid. Does no I/O.
  [[nodiscard]] const T &Get() const { return value_; }

  /// Whether the service holds what this Config holds (R74).
  [[nodiscard]] bool Synced() const { return session_.Synced(); }

  /// Calls `fn` once on a copy of the values, and applies the keys it changed.
  /// Returns the key paths that kept their old value.
  template <class F>
    requires std::invocable<F, T &>
  std::vector<std::string> Edit(F &&fn) {
    T copy = value_;
    const std::vector<Value> before = ReadAll(copy);
    std::forward<F>(fn)(copy);
    const std::vector<Value> after = ReadAll(copy);
    std::vector<std::pair<KeyId, Value>> changes;
    for (KeyId key = 0; key < after.size(); ++key) {
      if (!(before[key] == after[key])) {
        changes.emplace_back(key, after[key]);
      }
    }
    std::vector<std::string> kept = session_.Edit(changes);
    Rebuild(session_.Current());
    return kept;
  }

  /// Sends every Edit since the last Save.
  void Save() { session_.Save(); }

  /// An Edit that sets every bound key to its default.
  void Reset() {
    Edit([](T &values) { values = T{}; });
  }

  /// Adds a listener for changes from elsewhere.
  template <class F>
    requires std::invocable<F, const T &, const ChangedKeys &>
  void OnChange(F &&listener) {
    listeners_.emplace_back(std::forward<F>(listener));
  }

  /// Dispatches until `Synced()` or `deadline`, blocking between dispatches on
  /// the descriptor alone (R1, R2).
  void AwaitSynced(std::chrono::steady_clock::time_point deadline) {
    Dispatch();
    while (!Synced() && session_.Block(deadline)) {
      Dispatch();
    }
  }

  /// A descriptor that is readable while `Dispatch` has work, for as long as
  /// the Config lives.
  [[nodiscard]] int EventFd() const { return session_.EventFd(); }

  /// Does the work that is due, without blocking, and calls the listeners.
  void Dispatch() {
    session_.Dispatch();
    while (std::optional<detail::Event> event = session_.NextEvent()) {
      Rebuild(event->values);
      // Each listener there was when the event began, by index: one that adds
      // a listener changes nothing for this event, and the deque keeps the
      // callables where they are.
      const std::size_t count = listeners_.size();
      for (std::size_t i = 0; i < count; ++i) {
        listeners_[i](value_, event->changed);
      }
    }
    Rebuild(session_.Current());
  }

 private:
  Config(detail::Session session,
         std::shared_ptr<const std::vector<detail::Binding<T>>> bindings)
      : session_(std::move(session)), bindings_(std::move(bindings)) {
    Rebuild(session_.Current());
  }

  [[nodiscard]] std::vector<Value> ReadAll(const T &values) const {
    std::vector<Value> read;
    read.reserve(bindings_->size());
    for (const detail::Binding<T> &binding : *bindings_) {
      read.push_back(binding.read(values));
    }
    return read;
  }

  // `T` rebuilt from its defaults and `values`, so a member the schema
  // doesn't bind always reads its own default (R3).
  void Rebuild(std::span<const Value> values) {
    T fresh{};
    for (std::size_t i = 0; i < bindings_->size(); ++i) {
      (*bindings_)[i].write(fresh, values[i]);
    }
    value_ = std::move(fresh);
  }

  T value_{};
  std::deque<Listener> listeners_;
  detail::Session session_;
  std::shared_ptr<const std::vector<detail::Binding<T>>> bindings_;
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_CONFIG_H_
