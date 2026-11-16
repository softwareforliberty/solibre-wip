# The config library

For app and component authors. Your settings live in the config server. You
declare them as a plain C++ struct, open them by name, and read values that are
always valid. You never see a file path or a file format, and you never handle a
config error.

```cpp
#include "config.h"   // namespace solibre::config
```

The library is C++23, uses no exceptions and no RTTI, starts no thread and
installs no signal handler. A `Config` is used from one thread.

## Concepts

- A **config** is the values at one address: a *scope*, your *app id*, a
  *schema version* and a *config name*. An app may have any number of config
  names per version.
- The **app id** is your bundle id, such as `org.solibre.paint`. The **config
  name** matches `[a-z0-9]+(-[a-z0-9]+)*`, such as `settings`.
- The **schema version** is a whole number from 1 to 65535. Raise it only when the
  shape of your data changes. It is not your app's version.
- A **key** holds one value. A **group** holds keys and groups. A key's name
  matches `[a-z][a-z0-9]*(-[a-z0-9]+)*`; its **key path** is the names from the
  top joined by `/`, such as `initial-states/color`.
- The **server** (`config-server`) keeps each config in a file, creates, repairs,
  validates, migrates and watches it, and tells every other client when it
  changes. The **default** of a key is its value in `T{}`.

## Quick start

```cpp
struct PaintSettings {
  std::string foo = "bar";
  std::int64_t brushes = 3;
};

auto schema = Schema<PaintSettings>::Builder(1)
                  .Key("foo", &PaintSettings::foo, MaxLength{64})
                  .Key("brushes", &PaintSettings::brushes, Range{1, 20})
                  .Build();          // std::expected<Schema<T>, Error>

auto config = Config<PaintSettings>::Open(
    {.app = "org.solibre.paint", .name = "settings"}, *schema);
const PaintSettings &values = config->Get();   // always valid, no I/O

config->Edit([](PaintSettings &s) { s.brushes = 5; });
```

Register the descriptor `config->EventFd()` in your event loop. When it is
readable, call `config->Dispatch()`.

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

## Scopes

`Options::scope` picks where the config lives:

- `Scope::kEdition` (the default): settings of the booted edition,
  `/library/settings/editions/<edition-id>/`.
- `Scope::kMachine`: settings every edition shares, `/library/settings/machine/`.

A `user` scope is reserved by the protocol and nothing serves it yet.

## Migrations

When your data's shape changes, raise the version and declare how a config of
the old version becomes one of the new:

```cpp
.MigrateFrom(1, {Rename("tool", "initial-states/initial-tool")})
```

The server runs it when the new version's file doesn't exist yet. It never
changes the old version's file, and it never migrates backwards. Operations:

| Operation | Does |
| --- | --- |
| `Rename(from, to)`, `Move(from, to)` | moves a key or a whole group, making groups on the way |
| `Drop(path)` | removes a node |
| `MapEnum(path, {{"old", "new"}, ...})` | replaces strings, in a string or a list of strings |
| `Convert(path, Conversion::kIntToDouble)` | also `kDoubleToInt`, `kToString`, `kStringToInt`, `kStringToDouble`, `kToList` |

A step runs from the stored version upwards, one step after another. An operation
that fails leaves its keys at their defaults and the rest still run. A node no
operation handles and the schema doesn't know is kept.

## Change events and the event loop

```cpp
config->OnChange([](const PaintSettings &now, const ChangedKeys &keys) {
  if (keys.Contains("initial-states/color")) { Redraw(now); }
});
```

- A listener runs only inside `Dispatch()`, once for each change, with the
  changed keys in schema order.
- A change event comes from another client's write, from a hand edit of the
  file, from the server's values arriving after `Open` returned, from a key the
  server rejected, and from a read that succeeds after failing. Your own `Edit`,
  `Save` and `Reset` make none.
- `EventFd()` is one descriptor for the Config's whole life. It is an `epoll`
  descriptor, so put it in your own `epoll`. It is readable while `Dispatch()` has
  work: a message, a reconnect, or a merged send that is due. `Dispatch()` never
  blocks.

## Autosave, Edit and Synced

`Edit(fn)` calls `fn` once on a copy of the values. Each key `fn` changed takes
its new value when it is valid and keeps its old one otherwise. It returns the key
paths that kept their old value. The keys it applies are one change. An `Edit`
that changes nothing sends nothing.

- With `autosave` on (the default), `Edit` sends at once, at most one write every
  50 ms; edits in that time are merged, the last value of each key winning.
- With `autosave` off, `Edit` changes `Get()` at once and `Save()` sends every
  `Edit` since the last `Save`.
- `Reset()` is an `Edit` that sets every key to its default.
- While you have an `Edit` the server hasn't answered, a change to that key from
  elsewhere doesn't change `Get()`. Your value wins.
- `Synced()` is true while the Config holds the values the server sent on its
  current connection and the server has answered every write you sent. It is
  false before the values arrive, while the server can't be reached and while a
  merged send is due. Unsaved edits don't make it false.

## The guarantees

- `Open` returns a Config. It fails for nothing but a name that breaks its rule
  (`invalid-name`) and a schema, permission or limit the server refuses
  (`invalid-schema`, `not-permitted`, `limit`). It doesn't fail for an unreachable
  server or a file in any state. It fails with `limit` when the process can't
  make the Config's descriptors, and the server refuses `limit` when too many
  configs are failing to write or read their files, which is the one way a disk
  fault reaches an app: an `app` is refused a new open at 64 failing configs in
  all, or 48 counted for `app`.
- When the server's socket answers, `Open` returns once your values have arrived,
  or after 1 second, whichever is first. When the socket is missing, it returns at
  once and your values arrive later as a change event.
- `Get()` cannot fail and does no I/O. Every bound key is valid.
- While the server is down, `Open` and `Edit` still succeed. `Get()` serves the
  values you last received, or the defaults, with your edits applied. The library
  reconnects after 100 ms, then 200, doubling up to 2 seconds, and sends the edits
  the server hasn't acknowledged, merged.
- When the server refuses a `hello` or an `open` you aren't waiting for, or a
  `write`, the library prints `config: <app-id> <config-name>: refused: <refusal>`
  to stderr once, stops talking to the server, and goes on serving and editing
  your values locally.
- Destroying a Config sends its merged autosaved edits without waiting and closes
  its connection. Unsaved edits are discarded, and edits the server never
  received are lost.

## Limits

| Limit | Value |
| --- | --- |
| Connections to the server at once | 128, of which `app` and the other uids may hold 96 |
| Configs open on one connection | 16 |
| Configs open for one app id | 64 |
| Config names stored per app id, scope and version | 64 |
| Writes on one connection | 1000 a second |
| Failing configs, open or kept | 64 in all, 48 of them counted for `app` (a new open is refused `limit`) |
| A message | 64 KiB (the connection is ended) |
| Unsent bytes on a connection | 256 KiB (the library reconnects; the server ends a connection holding more) |
| A schema, encoded | 32 KiB |
| A config's values, encoded | 32 KiB (an `Edit` past it applies none of its keys) |
| A config file | 256 KiB |

## Hand edits

The file is KDL v2 and people may edit it:

```kdl
// Written by the config server: org.solibre.paint settings.
// Comments are not kept.
config schema=2 {
    foo "bar"
    initial-states {
        initial-tool "brush"
        color "#ff0000"
        stroke-size 3.5
    }
}
```

The server reads a hand edit again within a second, repairs what it finds (a
missing key gets its default, an invalid value is served as its default, a broken
file is moved aside to `<name>.broken-<timestamp>` and rebuilt), and sends your
listeners one change event. **A rewrite loses a file's comments and layout.** It
keeps every node and value, the unknown and invalid ones included.

## What the system doesn't do yet

- Every app runs as `app`, so any app can open any other app's configs, except
  those of a system component, whose app ids are refused. Real per-app
  enforcement waits for apps to get identities of their own.
- **Secrets never go in a config.** The files are readable by every app. A
  separate store will hold secrets.

## Worked examples

### Paint, with groups, an enum, a colour and a migration

```cpp
enum class Tool { kBrush, kPen };

struct PaintSettings {
  struct InitialStates {
    Tool initial_tool = Tool::kBrush;
    Colour color{0xFF0000};
    double stroke_size = 3.5;
  };
  std::string foo = "bar";
  InitialStates initial_states;
};

auto schema =
    Schema<PaintSettings>::Builder(2)
        .Key("foo", &PaintSettings::foo, MaxLength{64})
        .Group("initial-states", &PaintSettings::initial_states,
               [](auto &g) {
                 g.Key("initial-tool", &PaintSettings::InitialStates::initial_tool,
                       OneOf<Tool>{{Tool::kBrush, "brush"}, {Tool::kPen, "pen"}});
                 g.Key("color", &PaintSettings::InitialStates::color);
                 g.Key("stroke-size", &PaintSettings::InitialStates::stroke_size,
                       Range{0.5, 100.0});
               })
        .MigrateFrom(1, {Rename("tool", "initial-states/initial-tool")})
        .Build();
```

### An event loop

```cpp
auto config = Config<PaintSettings>::Open(
    {.app = "org.solibre.paint", .name = "settings", .autosave = false}, *schema);
config->OnChange([&](const PaintSettings &now, const ChangedKeys &) { Apply(now); });

int loop = epoll_create1(EPOLL_CLOEXEC);
epoll_event event{.events = EPOLLIN, .data = {.fd = config->EventFd()}};
epoll_ctl(loop, EPOLL_CTL_ADD, config->EventFd(), &event);
for (;;) {
  epoll_event ready;
  if (epoll_wait(loop, &ready, 1, -1) > 0) { config->Dispatch(); }
}
// A user presses "Apply": config->Save();
```

### Reading a setting without any I/O

`config->Get().initial_states.stroke_size` is a plain member read of a value that
is always inside `Range{0.5, 100.0}`.
