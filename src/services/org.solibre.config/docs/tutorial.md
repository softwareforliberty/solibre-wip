# Tutorial: your first config

You will give an app, `org.solibre.paint`, two settings, read them, change one,
run the event loop, and then edit the config file by hand and watch your app
notice. It takes about ten minutes. Every step builds on the last.

You need a booted Solibre system with the config service running, and the
library's header, `config.h`.

## 1. Declare your settings as a struct

A setting is a member of a plain struct. Its initial value is its default.

```cpp
#include "config.h"   // namespace solibre::config

using namespace solibre::config;

struct PaintSettings {
  std::string foo = "bar";
  std::int64_t brushes = 3;
};
```

## 2. Build the schema

The schema says which members are settings, and what values they may hold.
Here `foo` is a string of at most 64 bytes, and `brushes` a whole number from 1
to 20. The `1` is the schema version.

```cpp
auto schema = Schema<PaintSettings>::Builder(1)
                  .Key("foo", &PaintSettings::foo, MaxLength{64})
                  .Key("brushes", &PaintSettings::brushes, Range{1, 20})
                  .Build();   // std::expected<Schema<T>, Error>
```

`Build` fails with `invalid-schema` when the schema breaks a rule. The error
names the key and the rule.

## 3. Open the config

A config is the values at one address: your app id and a name.

```cpp
auto config = Config<PaintSettings>::Open(
    {.app = "org.solibre.paint", .name = "settings"}, *schema);
```

## 4. Read the values

```cpp
const PaintSettings &values = config->Get();
```

`Get()` cannot fail and does no I/O. `values.brushes` is 3 until something
changes it, and it is always between 1 and 20.

## 5. Change a value

```cpp
config->Edit([](PaintSettings &s) { s.brushes = 5; });
```

The library applies the change and sends it to the service. If you had set
`brushes` to 50, the service would have kept the old value, and `Edit` would have
returned `brushes` among the keys that kept it.

## 6. Run the event loop

Other clients, and people, change the config too. To hear of it, listen for
changes, and register the library's descriptor in your own event loop.

```cpp
config->OnChange([](const PaintSettings &now, const ChangedKeys &keys) {
  if (keys.Contains("brushes")) { std::printf("brushes: %lld\n", (long long)now.brushes); }
});

int loop = epoll_create1(EPOLL_CLOEXEC);
epoll_event event{.events = EPOLLIN, .data = {.fd = config->EventFd()}};
epoll_ctl(loop, EPOLL_CTL_ADD, config->EventFd(), &event);
for (;;) {
  epoll_event ready;
  if (epoll_wait(loop, &ready, 1, -1) > 0) { config->Dispatch(); }
}
```

### Use the toolkit's loop

An app on the toolkit does not write that loop. `config_watch.h` has a helper
that watches each Config's descriptor on any loop that can watch one, and the
toolkit's `Application` can (`Application::Watch(int, handler)`). Make it once
the app is connected, and keep it as long as the app runs:

```cpp
#include "config_watch.h"   // names neither config.h nor the toolkit

std::optional<config::ConfigWatches<toolkit::Application>> watches;
// In the start callback, after Connect:
const std::array<config::WatchedConfig, 1> configs{
    {{.name = "settings",
      .descriptor = config->EventFd(),
      .dispatch = [&config] { config->Dispatch(); }}}};
watches.emplace(application, "paint", configs, SayOnStandardError);
```

Each time the descriptor is readable, once in a turn, the loop calls
`Dispatch`. A config with no descriptor (`-1`, see the
[how-to guide](how-to.md#open-a-config-that-never-fails)) is skipped, and a watch
the loop refuses says `paint: cannot watch the settings config` and leaves the
app running.

### Wait for the values at the start and the exit

Before the app connects, wait for the first values for as long as you can spare,
and after the loop ends, wait for the service to take the last edits:

```cpp
config->AwaitSynced(std::chrono::steady_clock::now() + std::chrono::seconds(1));
```

`AwaitSynced` dispatches until `Synced()` or the deadline, and blocks only on
the Config's descriptor.

## 7. Edit the file by hand

Run your app. In another terminal, open the config file in an editor. It is in
the edition's settings folder, at
`/library/settings/editions/<edition-id>/org.solibre.paint/1/settings.kdl`:

```kdl
config schema=1 {
    foo "bar"
    brushes 5
}
```

Change `brushes 5` to `brushes 8` and save. Within a second your app prints
`brushes: 8`. Now change it to `brushes 99`, which breaks the `Range`. Your app
keeps serving a valid value, the default, and the service tells you the key
changed.

You have declared a schema, opened a config, read and edited it, and run it in an
event loop. To go further, see the [how-to guides](how-to.md), or the
[explanation](explanation.md) of why it works this way.
