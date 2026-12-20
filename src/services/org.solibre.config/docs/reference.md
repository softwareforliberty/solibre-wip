# Reference

The hand-written reference of the config library, from `config.h` and
`core/types.h`. `make docs` builds the complete API pages, with every public
declaration, into `build/docs/org.solibre.config/html/index.html`.

```cpp
#include "config.h"   // namespace solibre::config
```

## Options

`Options` is what `Config<T>::Open` takes.

| Member | Type | Default | Meaning |
| --- | --- | --- | --- |
| `app` | `std::string_view` | none | the app id, such as `org.solibre.paint` |
| `name` | `std::string_view` | none | the config name, such as `settings` |
| `scope` | `Scope` | `Scope::kEdition` | where the config lives ([Scopes](#scopes)) |
| `autosave` | `bool` | `true` | whether `Edit` sends at once (merged, at most every 50 ms), or waits for `Save` |

## Config&lt;T&gt;

| Call | Does |
| --- | --- |
| `static Open(const Options &, const Schema<T> &)` | returns `std::expected<Config, Error>`; it fails only for a name that breaks its rule, a schema, permission or limit the service refuses, or no descriptor for the event loop |
| `Get() const` | the current values, `const T &`, every bound key valid; does no I/O |
| `Edit(fn)` | calls `fn(T &)` once on a copy and applies the keys it changed; returns the key paths that kept their old value |
| `Save()` | sends every `Edit` since the last `Save` |
| `Reset()` | an `Edit` that sets every bound key to its default |
| `Synced() const` | whether the service holds what this Config holds |
| `OnChange(listener)` | adds a listener, called as `listener(const T &, const ChangedKeys &)` |
| `EventFd() const` | the descriptor that is readable while `Dispatch()` has work |
| `Dispatch()` | does the work that is due without blocking, and calls the listeners |

`ChangedKeys` has `Contains(path)`, `Size()`, and `begin()` and `end()` over the
key paths, in schema order.

## Error

`Error` is `{ Refusal refusal; std::string message; }`. `Refusal` is one of:

| Refusal | Means |
| --- | --- |
| `kInvalidName` | the config name breaks its rule |
| `kInvalidSchema` | the schema breaks a rule; the message names the key path and the rule |
| `kNotPermitted` | the service refuses the caller, such as a reserved app id |
| `kLimit` | a limit is reached ([Limits](#limits)), or the process can't make the descriptors |

## Builder reference

`Schema<T>::Builder(version)` binds members of `T` to keys:

| Call | Does |
| --- | --- |
| `.Key(name, &T::member, constraints...)` | binds a member to a key |
| `.Group(name, &T::member, fn)` | binds a struct member to a group; `fn` receives the builder of the group's struct |
| `.MigrateFrom(n, {operations...})` | declares the step from version `n` to the next version |
| `.Build()` | the schema, or `invalid-schema` naming the key path and the first rule it breaks |

A member the schema doesn't bind isn't part of the config: `Get()` always shows
its `T{}` value, and an `Edit`'s change to it is dropped.

Mistakes that the compiler finds, with one error that names what is wrong
(`ConfigMember`, `EveryConstraintFits`, `EnumHasOneOf`, `ListHasMaxCount`, or
that a callable isn't invocable): a member of a type the table below doesn't
list, a constraint that doesn't fit the member, an enum without `OneOf`, a list
without `MaxCount`, and a callback of the wrong signature.

## The synced wait, the fallback open and the seam

| Call | Does |
| --- | --- |
| `Config<T>::AwaitSynced(deadline)` | dispatches until `Synced()` or `deadline`, a `std::chrono::steady_clock::time_point`, blocking on the descriptor alone (R1, R2) |
| `Config<T>::OpenOrInMemory(options, schema, lead)` | as `Open`, but a refusal is said on standard error as `lead`, the message and a newline, and gives an In-memory Config (R3, R4) |
| `Options::socket_path` | the socket to connect to; empty is the service's own (R5) |

An In-memory Config keeps its values in memory only, makes no connection, is
always `Synced()`, has `EventFd()` of -1, and `Dispatch` calls no listener.

## The loop watch helper (`config_watch.h`)

| Name | Is |
| --- | --- |
| `WatchedConfig` | `{name, descriptor, dispatch}`: a config's name for its line, its `EventFd()` (-1 for none) and what calls its `Dispatch()` |
| `EventLoop<L>` | a loop whose `Watch(int, std::function<void()>)` gives a result with `has_value()` and a move-constructible handle that ends the watch when destroyed |
| `ConfigWatches<L>(loop, app, configs, say)` | watches each config with a descriptor, its handler calling `dispatch`; a refused watch says `<app>: cannot watch the <name> config`; move-only; destroying it ends every watch (R20) |

## Types and constraints

| Type | Member | Constraints | In the file |
| --- | --- | --- | --- |
| bool | `bool` | none | `#true` or `#false` |
| int64 | `std::int64_t` | optional `Range{min, max}`, inclusive | an integer |
| double | `double` | optional `Range{min, max}`, inclusive | a finite number |
| string | `std::string` | optional `MaxLength{bytes}`, up to 4096 (the default) | a string |
| enum | an enum type | `OneOf<E>{{E::kA, "a"}, ...}` | a string naming one value |
| colour | `Colour` | none | `"#rrggbb"` or `"#rrggbbaa"` |
| list | `std::vector<S>` | `MaxCount{n}`, 1 to 256, and `S`'s constraints | the node's arguments |
| group | a struct | none | a node with a children block |

`Colour{0xRRGGBB}` is opaque; `Colour::Rgba(r, g, b, a)` has an alpha. At most 512
keys and groups, nested at most 8 deep.

## Migration operations

| Operation | Does |
| --- | --- |
| `Rename(from, to)`, `Move(from, to)` | moves a key or a whole group, making groups on the way |
| `Drop(path)` | removes a node |
| `MapEnum(path, {{"old", "new"}, ...})` | replaces strings, in a string or a list of strings |
| `Convert(path, Conversion::kIntToDouble)` | also `kDoubleToInt`, `kToString`, `kStringToInt`, `kStringToDouble`, `kToList` |

## Scopes

`Options::scope` picks where the config lives:

- `Scope::kEdition` (the default): settings of the booted edition,
  `/library/settings/editions/<edition-id>/`.
- `Scope::kMachine`: settings every edition shares, `/library/settings/machine/`.

A `user` scope is reserved by the protocol and nothing serves it yet.

## Limits

| Limit | Value |
| --- | --- |
| Connections to the service at once | 128, of which `app` and the other uids may hold 96 |
| Configs open on one connection | 16 |
| Configs open for one app id | 64 |
| Config names stored per app id, scope and version | 64 |
| Writes on one connection | 1000 a second |
| Failing configs, open or kept | 64 in all, 48 of them counted for `app` (a new open is refused `limit`) |
| A message | 64 KiB (the connection is ended) |
| Unsent bytes on a connection | 256 KiB (the library reconnects; the service ends a connection holding more) |
| A schema, encoded | 32 KiB |
| A config's values, encoded | 32 KiB (an `Edit` past it applies none of its keys) |
| A config file | 256 KiB |
