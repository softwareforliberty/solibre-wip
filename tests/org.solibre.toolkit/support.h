// What the toolkit's tests share: fakes of what `core/` calls, and readers of
// the messages the toolkit sends.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_SUPPORT_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_SUPPORT_H_

#include <cstddef>
#include <cstdint>
#include <functional>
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

// The fakes' records and answers are read and set by the tests.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A window's events that record what they heard, and answer as told.
class FakeWindowEvents final : public detail::WindowEvents {
 public:
  [[nodiscard]] bool Close() override {
    ++closes;
    return allow_close;
  }
  void Resized(Size size) override { resized.push_back(size); }

  bool allow_close = true;
  int closes = 0;
  std::vector<Size> resized;
};

/// A node's events that record what they heard, and answer as told.
class FakeNodeEvents final : public detail::NodeEvents {
 public:
  void Region(app::RegionKind kind) override { regions.push_back(kind); }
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

  std::optional<std::string> amended;
  /// What the handler of an edit does besides answering, such as removing
  /// its own field.
  std::function<void()> during_edit;
  std::vector<app::RegionKind> regions;
  std::vector<std::string> edits;
  int submits = 0;
  std::vector<detail::RowsChange> wanted;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_SUPPORT_H_
