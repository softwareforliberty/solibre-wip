// What the toolkit's tests share: fakes of what `core/` calls, and readers of
// the messages the toolkit sends.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_SUPPORT_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_SUPPORT_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/events.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "protocol/app.h"
#include "scene/rules.h"
#include "solibre/toolkit/types.h"

namespace solibre::toolkit::testing {

namespace app = display::protocol::app;
namespace scene = display::scene;
using detail::NodeState;
using detail::Outbound;
using detail::Properties;

/// Whether the outbound message is a `Type`.
template <typename Type>
[[nodiscard]] bool Is(const Outbound &outbound) {
  return std::holds_alternative<Type>(outbound.message);
}

/// The outbound message as a `Type`; the caller has checked it is one.
template <typename Type>
[[nodiscard]] const Type &As(const Outbound &outbound) {
  return std::get<Type>(outbound.message);
}

/// How many of the outbound messages are a `Type`.
template <typename Type>
[[nodiscard]] std::size_t CountOf(const std::vector<Outbound> &messages) {
  std::size_t count = 0;
  for (const Outbound &outbound : messages) {
    count += Is<Type>(outbound) ? 1 : 0;
  }
  return count;
}

/// A node of a kind, with the default properties and no events.
[[nodiscard]] inline std::unique_ptr<NodeState> MakeNode(
    scene::Kind kind, detail::NodeEvents *events = nullptr) {
  return std::make_unique<NodeState>(kind, Properties{}, events);
}

/// A sealed pixel buffer that holds no memory, only a descriptor number.
class FakePixels final : public detail::SealedPixels {
 public:
  explicit FakePixels(int descriptor) : descriptor_(descriptor) {}
  [[nodiscard]] int Descriptor() const override { return descriptor_; }

 private:
  int descriptor_;
};

// The colours and shifts of PAM bytes are the format's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

/// The colour of a fake icon's pixels: half-transparent red, straight.
inline constexpr std::uint32_t kIconColour = 0x80FF0000U;

/// The bytes of an icon file: a PAM of `width` by `height` pixels, all the
/// straight `0xAARRGGBB` colour `argb`.
[[nodiscard]] inline std::vector<std::uint8_t> PamBytes(
    int width, int height, std::uint32_t argb = kIconColour) {
  const std::string header = "P7\nWIDTH " + std::to_string(width) +
                             "\nHEIGHT " + std::to_string(height) +
                             "\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\n"
                             "ENDHDR\n";
  std::vector<std::uint8_t> bytes(header.begin(), header.end());
  for (int pixel = 0; pixel < width * height; ++pixel) {
    bytes.push_back(static_cast<std::uint8_t>(argb >> 16U));
    bytes.push_back(static_cast<std::uint8_t>(argb >> 8U));
    bytes.push_back(static_cast<std::uint8_t>(argb));
    bytes.push_back(static_cast<std::uint8_t>(argb >> 24U));
  }
  return bytes;
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

// The fakes' records and answers are read and set by the tests.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// Icon files held in memory, which keep the paths that were read.
class FakeIconFiles final : public detail::IconFiles {
 public:
  [[nodiscard]] std::optional<std::vector<std::uint8_t>> Read(
      const std::string &path) override {
    reads.push_back(path);
    const auto found = files.find(path);
    if (found == files.end()) {
      return std::nullopt;
    }
    return found->second;
  }

  /// Both rasters of the icon `name` of `folder`, for `size` units.
  void AddIcon(const std::string &folder, const std::string &name, int size,
               std::uint32_t argb = kIconColour) {
    files[folder + "/icons/" + name + "-1x.pam"] = PamBytes(size, size, argb);
    files[folder + "/icons/" + name + "-2x.pam"] =
        PamBytes(size * 2, size * 2, argb);
  }

  std::map<std::string, std::vector<std::uint8_t>> files;
  std::vector<std::string> reads;
};

/// A window's events that record what they heard, and answer as told.
class FakeWindowEvents final : public detail::WindowEvents {
 public:
  [[nodiscard]] bool Close() override {
    ++closes;
    return allow_close;
  }
  void Resized(Size size) override { resized.push_back(size); }
  void Key(const toolkit::Key &key) override { keys.push_back(key); }
  void Focused(bool focused) override { focus.push_back(focused); }

  bool allow_close = true;
  int closes = 0;
  std::vector<Size> resized;
  std::vector<toolkit::Key> keys;
  std::vector<bool> focus;
};

/// A node's events that record what they heard, and answer as told.
class FakeNodeEvents final : public detail::NodeEvents {
 public:
  void Region(app::RegionKind kind, std::uint32_t count) override {
    regions.push_back(kind);
    counts.push_back(count);
  }
  std::optional<std::string> Edited(const std::string &text) override {
    edits.push_back(text);
    if (during_edit) {
      during_edit();
    }
    return amended;
  }
  void Submitted() override { ++submits; }
  void RowsWanted(const detail::RowsChange &change) override {
    wanted.push_back(change);
  }
  void Hovered(bool inside) override { hovers.push_back(inside); }

  std::vector<bool> hovers;
  std::optional<std::string> amended;
  /// What the handler of an edit does besides answering, such as removing
  /// its own field.
  std::function<void()> during_edit;
  std::vector<app::RegionKind> regions;
  /// The count each region event came with, in the same order.
  std::vector<std::uint32_t> counts;
  std::vector<std::string> edits;
  int submits = 0;
  std::vector<detail::RowsChange> wanted;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_SUPPORT_H_
