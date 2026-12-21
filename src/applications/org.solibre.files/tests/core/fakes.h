// Fakes of Files' own ports for the pure layer's tests (files-app R33, R34):
// the stores of the pinned folders and the windows.
#ifndef SOLIBRE_FILES_TESTS_CORE_FAKES_H_
#define SOLIBRE_FILES_TESTS_CORE_FAKES_H_

#include <algorithm>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/file-operations/path_text.h>

#include "browse/core/files_ports.h"
#include "core/system_ports.h"

namespace solibre::files::fakes {

// jscpd:ignore-start (fakes of ports that differ in what they keep)
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// Plain values that a test sets and reads.

/// A pin store that answers as the service does and records what it was
/// asked: each request applies to `paths` and gives whether it changed, unless
/// `refusal` is set, which refuses each request and sends nothing.
class PinStore final : public files::PinStore {
 public:
  [[nodiscard]] const std::vector<std::string> &Pinned() const override {
    return paths;
  }
  [[nodiscard]] std::expected<bool, PinRefusal> Pin(
      const std::string &path) override {
    return Answer("pin " + path, [&] {
      if (std::ranges::find(paths, path) != paths.end()) {
        return false;
      }
      paths.push_back(path);
      return true;
    });
  }
  [[nodiscard]] std::expected<bool, PinRefusal> Unpin(
      const std::string &path) override {
    return Answer("unpin " + path, [&] { return std::erase(paths, path) > 0; });
  }
  [[nodiscard]] std::expected<bool, PinRefusal> Follow(
      const std::string &from, const std::string &to) override {
    return Answer("follow " + from + " " + to, [&] {
      bool changed = false;
      for (std::string &pin : paths) {
        if (fileoperations::AtOrBelow(pin, from)) {
          pin.replace(0, from.size(), to);
          changed = true;
        }
      }
      return changed;
    });
  }
  [[nodiscard]] std::expected<bool, PinRefusal> Drop(
      const std::string &path) override {
    return Answer("drop " + path, [&] {
      return std::erase_if(paths, [&path](const std::string &pin) {
               return fileoperations::AtOrBelow(pin, path);
             }) > 0;
    });
  }
  void OnChanged(std::function<void()> listener) override {
    listeners.push_back(std::move(listener));
  }
  /// Another client's change: the list is now `list`, and each listener hears.
  void Change(std::vector<std::string> list) {
    paths = std::move(list);
    for (const auto &listener : listeners) {
      listener();
    }
  }

  std::vector<std::string> paths;
  /// What was asked, as `pin /a`, `follow /a /b`, in order.
  std::vector<std::string> requests;
  std::optional<PinRefusal> refusal;
  std::vector<std::function<void()>> listeners;

 private:
  std::expected<bool, PinRefusal> Answer(std::string request,
                                         const std::function<bool()> &apply) {
    if (refusal.has_value()) {
      return std::unexpected(*refusal);
    }
    requests.push_back(std::move(request));
    return apply();
  }
};

/// A window store in memory.
class WindowStore final : public files::WindowStore {
 public:
  std::vector<WindowRecord> Load() override { return records; }
  void Store(std::vector<WindowRecord> stored) override {
    records = std::move(stored);
    ++stores;
  }

  std::vector<WindowRecord> records;
  int stores = 0;
};

// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// jscpd:ignore-end

}  // namespace solibre::files::fakes

#endif  // SOLIBRE_FILES_TESTS_CORE_FAKES_H_
