#include "probe/sys/opener.h"

#include <sys/epoll.h>

#include <cstddef>
#include <cstdio>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "config.h"
#include "core/schema.h"
#include "core/types.h"
#include "kit/clock.h"
#include "kit/unique_fd.h"
#include "probe/core/commands.h"
#include "probe/sys/schemas.h"
#include "sys/internal.h"

namespace solibre::config::probe {

namespace {

constexpr std::string_view kProbeApp = "org.solibre.config-probe";
constexpr std::string_view kProbeName = "probe";

// The probe's wait: one `epoll`, made once, that holds the library's
// descriptor, as an app's own loop would.
class Waiter {
 public:
  explicit Waiter(int config_fd) : epoll_(::epoll_create1(EPOLL_CLOEXEC)) {
    epoll_event event{};
    event.events = EPOLLIN;
    event.data.fd = config_fd;
    ::epoll_ctl(epoll_.Get(), EPOLL_CTL_ADD, config_fd, &event);
  }

  // Calls `step` until it gives true or `limit_ms` passes. Whether it did.
  bool Until(double limit_ms, const std::function<bool()> &step) {
    const double deadline = kit::NowMs() + limit_ms;
    while (true) {
      if (step()) {
        return true;
      }
      const double left = deadline - kit::NowMs();
      if (left <= 0) {
        return false;
      }
      epoll_event ready{};
      ::epoll_wait(epoll_.Get(), &ready, 1, static_cast<int>(left) + 1);
    }
  }

 private:
  kit::UniqueFd epoll_;
};

// The keys of a schema by `KeyId`.
template <class T>
std::vector<KeySpec> KeysOf(const Schema<T> &schema) {
  const SchemaTree tree = detail::Internal::Tree(schema);
  std::vector<KeySpec> keys;
  for (KeyId id = 0; id < tree.KeyCount(); ++id) {
    keys.push_back(tree.Key(id));
  }
  return keys;
}

// `ProbeConfig` over a `Config<T>`, reaching the keys by `KeyId` through
// `sys/internal.h`.
template <class T>
class LibraryProbe final : public ProbeConfig {
 public:
  LibraryProbe(Schema<T> schema, Config<T> config)
      : schema_(std::move(schema)),
        key_count_(detail::Internal::Tree(schema_).KeyCount()),
        config_(std::move(config)),
        waiter_(config_.EventFd()) {
    config_.OnChange([this](const T &, const ChangedKeys &keys) {
      for (const std::string &path : keys) {
        changed_.push_back(path);
      }
    });
  }

  std::vector<Value> Current() override {
    std::vector<Value> values;
    for (KeyId id = 0; id < key_count_; ++id) {
      values.push_back(detail::Internal::Read(schema_, config_.Get(), id));
    }
    return values;
  }

  std::vector<std::string> Set(
      const std::vector<std::pair<KeyId, Value>> &keys) override {
    return config_.Edit([&](T &values) {
      for (const auto &[id, value] : keys) {
        detail::Internal::Write(schema_, values, id, value);
      }
    });
  }

  bool WaitSynced(double limit_ms) override {
    const bool synced = waiter_.Until(limit_ms, [this] {
      config_.Dispatch();
      return config_.Synced();
    });
    if (synced) {
      changed_.clear();
    }
    return synced;
  }

  std::optional<std::vector<std::string>> WaitChange(double limit_ms) override {
    const bool arrived = waiter_.Until(limit_ms, [this] {
      config_.Dispatch();
      return !changed_.empty();
    });
    if (!arrived) {
      return std::nullopt;
    }
    return std::exchange(changed_, {});
  }

 private:
  Schema<T> schema_;
  std::size_t key_count_;
  Config<T> config_;
  Waiter waiter_;
  std::vector<std::string> changed_;
};

// Opens a version's config at `socket_path`, or at the service's own when it
// is empty, and wraps it.
template <class T>
std::unique_ptr<ProbeConfig> OpenProbe(std::expected<Schema<T>, Error> schema,
                                       const std::string &socket_path) {
  if (!schema.has_value()) {
    return nullptr;
  }
  const Options options{.app = kProbeApp, .name = kProbeName};
  auto opened = socket_path.empty()
                    ? Config<T>::Open(options, *schema)
                    : detail::Internal::Open(options, *schema, socket_path);
  if (!opened.has_value()) {
    return nullptr;
  }
  return std::make_unique<LibraryProbe<T>>(std::move(*schema),
                                           std::move(*opened));
}

template <class T>
std::vector<KeySpec> KeysOfVersion(
    const std::expected<Schema<T>, Error> &schema) {
  return schema.has_value() ? KeysOf(*schema) : std::vector<KeySpec>();
}

}  // namespace

std::vector<KeySpec> LibraryOpener::Keys(int version) {
  return version == 1 ? KeysOfVersion(SchemaV1()) : KeysOfVersion(SchemaV2());
}

std::unique_ptr<ProbeConfig> LibraryOpener::Open(int version) {
  return version == 1 ? OpenProbe(SchemaV1(), socket_path_)
                      : OpenProbe(SchemaV2(), socket_path_);
}

void StdoutOutput::Line(const std::string &text) {
  const std::string line = text + '\n';
  std::fputs(line.c_str(), stdout);
  std::fflush(stdout);
}

}  // namespace solibre::config::probe
