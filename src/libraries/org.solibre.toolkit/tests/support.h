// What the toolkit's tests share: fakes of what `core/` calls, and readers of
// the messages the toolkit sends.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_SUPPORT_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_SUPPORT_H_

#include <fcntl.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/area_copy.h"
#include "core/events.h"
#include "core/grid_editor.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/window_model.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "scene/rules.h"
#include "solibre/memory/memory.h"
#include "solibre/toolkit/types.h"

namespace solibre::toolkit::testing {

namespace app = display::protocol::app;

/// A memory that gives the heap's, or none while told to fail: for a test
/// that makes a copy unable to build.
class SwitchedMemory final : public memory::MemoryPort {
 public:
  void Fail(bool failing) { failing_ = failing; }
  /// The bytes given and not yet given back.
  [[nodiscard]] std::size_t Held() const { return held_; }
  std::optional<void *> Allocate(std::size_t bytes) override {
    if (!failing_) {
      held_ += bytes;
      return ::operator new(bytes);
    }
    return std::nullopt;
  }
  void Free(void *memory, std::size_t bytes) override {
    held_ -= bytes;
    ::operator delete(memory, bytes);
  }

 private:
  bool failing_ = false;
  std::size_t held_ = 0;
};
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

/// Makes a box one that takes presses of `buttons`, as a widget's look does.
[[nodiscard]] inline std::expected<void, Error> TakePresses(
    NodeState &box, std::uint8_t buttons = 1,
    app::KeepDrags keep = app::KeepDrags::kNewest) {
  return box.Edit([&](Properties &record) {
    record.pointer_buttons = buttons;
    record.keep_drags = keep;
  });
}

/// Makes a box a control, one that takes the focus, or not.
[[nodiscard]] inline std::expected<void, Error> TakeFocus(
    NodeState &box, bool focusable = true) {
  return box.Edit([&](Properties &record) { record.focusable = focusable; });
}

/// The spec of the core tests' window: titled `Title`, 400 by 300 units, at
/// least 200 by 100, and resizable.
[[nodiscard]] inline detail::WindowSpec TitledSpec() {
  constexpr int kWidth = 400;
  constexpr int kHeight = 300;
  constexpr int kLeastWidth = 200;
  constexpr int kLeastHeight = 100;
  return detail::WindowSpec{
      .title = "Title",
      .size = {.width = kWidth, .height = kHeight},
      .minimum = {.width = kLeastWidth, .height = kLeastHeight},
      .resizable = true};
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
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

/// Text memory held in the process: what is sealed is kept, and a worker's
/// memfd is a descriptor of `/dev/null` that `Provide` gave, whose text is
/// what it maps.
class FakeTextMemory final : public detail::TextMemory {
 public:
  [[nodiscard]] std::expected<detail::SealedText, Error> Seal(
      std::string_view text) override {
    if (fail_seal) {
      return std::unexpected(Error::kNoMemory);
    }
    sealed.emplace_back(text);
    if (text.empty()) {
      return detail::SealedText{};
    }
    const auto keeper = std::make_shared<const std::string>(text);
    return detail::SealedText{
        .memory =
            std::make_shared<const FakePixels>(static_cast<int>(sealed.size())),
        .mapped = detail::MappedText{.keeper = keeper, .bytes = *keeper}};
  }

  [[nodiscard]] std::expected<detail::MappedText, Error> Map(
      const app::Memfd &memfd) override {
    ++maps;
    if (memfd.bytes == 0) {
      return detail::MappedText{};
    }
    const auto found = provided_.find(memfd.fd.Get());
    if (fail_map || found == provided_.end()) {
      return std::unexpected(Error::kNoMemory);
    }
    return detail::MappedText{.keeper = found->second, .bytes = *found->second};
  }

  /// A memfd as the worker would send it, which maps to `text`.
  [[nodiscard]] app::Memfd Provide(std::string_view text) {
    app::Memfd memfd;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    memfd.fd = kit::UniqueFd(::open("/dev/null", O_RDONLY | O_CLOEXEC));
    memfd.bytes = text.size();
    provided_[memfd.fd.Get()] = std::make_shared<const std::string>(text);
    return memfd;
  }

  /// The texts sealed, in order.
  std::vector<std::string> sealed;
  /// How many memfds were mapped.
  int maps = 0;
  bool fail_seal = false;
  bool fail_map = false;

 private:
  std::map<int, std::shared_ptr<const std::string>> provided_;
};

/// Gives `copy` the text `text` as a worker of a new session holds it: set,
/// answered, and at serial 0, with the caret at its start.
inline void SeedArea(detail::AreaCopy &copy, const std::string &text,
                     detail::TextMemory &memory) {
  const auto set = copy.Set(text, memory);
  if (!set || !copy.TakeToSend() || !copy.Answered(std::nullopt)) {
    std::abort();
  }
  const auto replayed = copy.Replay(memory);
  if (!replayed || (replayed->has_value() && !copy.Answered(std::nullopt))) {
    std::abort();
  }
}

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

  [[nodiscard]] std::string GenericFolder() override { return generic; }
  [[nodiscard]] std::string ThemeFolder() override { return theme; }
  [[nodiscard]] std::string DefaultThemeFolder() override {
    return default_theme;
  }

  /// Both rasters of the stock icon file `name` in the theme folder `folder`,
  /// for `size` units.
  void AddThemeIcon(const std::string &folder, const std::string &name,
                    int size, std::uint32_t argb = kIconColour) {
    files[folder + "/" + name + "-1x.pam"] = PamBytes(size, size, argb);
    files[folder + "/" + name + "-2x.pam"] = PamBytes(size * 2, size * 2, argb);
  }

  /// Both rasters of the icon `name` of `folder`, for `size` units.
  void AddIcon(const std::string &folder, const std::string &name, int size,
               std::uint32_t argb = kIconColour) {
    files[folder + "/icons/" + name + "-1x.pam"] = PamBytes(size, size, argb);
    files[folder + "/icons/" + name + "-2x.pam"] =
        PamBytes(size * 2, size * 2, argb);
  }

  /// The folder of the toolkit's own bundle.
  std::string generic = "/toolkit";
  /// The theme's folder and the default theme's, which a test sets apart to
  /// see a fall back.
  std::string theme = "/theme";
  std::string default_theme = "/default-theme";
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
  void Key(const toolkit::Key &key, std::int32_t on_node) override {
    keys.push_back(key);
    key_focuses.push_back(on_node);
  }
  void Focused(bool focused) override { focus.push_back(focused); }
  void FieldLeft(std::uint32_t node) override { left.push_back(node); }
  void BoxLeft(std::uint32_t node) override {
    boxes_left.push_back(node);
    if (box_left) {
      box_left(node);
    }
  }

  /// The boxes that left, and what hears of them besides.
  std::vector<std::uint32_t> boxes_left;
  std::function<void(std::uint32_t)> box_left;

  bool allow_close = true;
  int closes = 0;
  std::vector<Size> resized;
  std::vector<toolkit::Key> keys;
  std::vector<std::int32_t> key_focuses;
  std::vector<bool> focus;
  std::vector<std::uint32_t> left;
};

/// Typing steps that write down the edits they were given and the fields
/// they were told to forget.
class FakeEditSteps final : public detail::EditSteps {
 public:
  bool OnEdit(const detail::FieldKey &field, const detail::TextChange &change,
              std::uint32_t serial, std::int64_t time) override {
    edits.push_back(
        std::to_string(field.window) + "/" + std::to_string(field.node) + " " +
        std::string(change.removed) + ">" + std::string(change.inserted) + " " +
        std::to_string(serial) + " " + std::to_string(time));
    return true;
  }
  void Dropped(const detail::FieldKey &field, std::uint32_t after) override {
    dropped.push_back(std::to_string(field.window) + "/" +
                      std::to_string(field.node) + " after " +
                      std::to_string(after));
  }
  void Forget(const detail::FieldKey &field) override {
    forgotten.push_back(std::to_string(field.window) + "/" +
                        std::to_string(field.node));
  }

  std::vector<std::string> edits;
  std::vector<std::string> dropped;
  std::vector<std::string> forgotten;
};

/// A stack that writes down what it was asked.
class FakeStack final : public detail::StackEvents {
 public:
  void Forget(const detail::FieldKey &field) override {
    steps.push_back("forget " + std::to_string(field.window) + "/" +
                    std::to_string(field.node));
  }
  void ForgetWindow(std::uint32_t window) override {
    steps.push_back("forget window " + std::to_string(window));
  }
  void BreakAll() override { steps.emplace_back("break"); }
  void UndoAsked(bool redo) override { asked.push_back(redo); }
  [[nodiscard]] detail::EditSteps &Steps() override { return edit_steps; }

  std::vector<std::string> steps;
  std::vector<bool> asked;
  FakeEditSteps edit_steps;
};

/// The own stacks of kept-out fields: one fake stack for them all, and the
/// fields whose stacks were asked for and let go.
class FakeOwnStacks final : public detail::OwnStacks {
 public:
  [[nodiscard]] detail::StackEvents &OwnStackOf(
      const detail::FieldKey &field) override {
    asked_for.push_back(std::to_string(field.window) + "/" +
                        std::to_string(field.node));
    return stack;
  }
  void OwnStackGone(const detail::FieldKey &field) override {
    gone.push_back(std::to_string(field.window) + "/" +
                   std::to_string(field.node));
  }

  FakeStack stack;
  std::vector<std::string> asked_for;
  std::vector<std::string> gone;
};

/// A node's events that record what they heard, and answer as told.
class FakeNodeEvents final : public detail::NodeEvents {
 public:
  void Region(app::RegionKind kind, Click click) override {
    regions.push_back(kind);
    counts.push_back(click.count);
    clicks.push_back(click);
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
  void Flipped(bool on) override { flips.push_back(on); }
  void Divided(std::int32_t width) override { drags.push_back(width); }
  void BoxSized(std::int32_t width, std::int32_t height) override {
    sizes.emplace_back(width, height);
  }
  void FocusChanged(bool focused) override { focus_changes.push_back(focused); }
  void AreaEdited(const detail::AppliedEdit &edit) override {
    area_edits.push_back(edit);
  }
  void AreaRefused(AreaRefusal reason) override {
    area_refusals.push_back(reason);
  }
  void AreaCaret(const TextAreaCaret &caret) override {
    area_carets.push_back(caret);
  }
  void GridEvent(const display::GridEvent &event) override {
    grid_events.push_back(event);
    if (during_grid_event) {
      during_grid_event();
    }
  }
  void GridAnswer(bool refused) override { grid_answers.push_back(refused); }
  void Pointer(const app::BoxPointer &pointer) override {
    pointers.push_back(pointer);
    if (during_pointer) {
      during_pointer();
    }
  }
  bool BoxKey(const Key &key) override {
    box_keys.push_back(key.keysym);
    const bool takes = takes_box_keys;
    if (during_box_key) {
      during_box_key();
    }
    return takes;
  }
  [[nodiscard]] std::weak_ptr<detail::NodeEvents> Weak() override {
    return std::shared_ptr<detail::NodeEvents>(life, this);
  }

  /// The keys a box was given, whether it takes them, and what its handler
  /// does besides.
  std::vector<std::uint32_t> box_keys;
  bool takes_box_keys = false;
  std::function<void()> during_box_key;

  /// The presses, drags, releases and cancels of a box, in order, and what
  /// their handler does besides hearing them.
  std::vector<app::BoxPointer> pointers;
  std::function<void()> during_pointer;
  /// Dropped to stand for events that were destroyed.
  std::shared_ptr<int> life = std::make_shared<int>();

  /// The events of a grid in the order they came, and whether each answer to
  /// its cells was a refusal.
  std::vector<display::GridEvent> grid_events;
  std::vector<bool> grid_answers;
  /// What the handler of a grid's event does besides hearing it.
  std::function<void()> during_grid_event;

  /// The edits of a text area, as applied, and the sets refused.
  std::vector<detail::AppliedEdit> area_edits;
  std::vector<AreaRefusal> area_refusals;
  /// The caret reports of a text area, in order.
  std::vector<TextAreaCaret> area_carets;

  std::vector<bool> hovers;
  /// The state each flip of a switch left it in, which differed from before.
  std::vector<bool> flips;
  /// The widths a divider was dragged to, and the sizes a box reported.
  std::vector<std::int32_t> drags;
  std::vector<std::pair<std::int32_t, std::int32_t>> sizes;
  /// The field focus each change told, in order (files-app R44).
  std::vector<bool> focus_changes;
  std::optional<std::string> amended;
  /// What the handler of an edit does besides answering, such as removing
  /// its own field.
  std::function<void()> during_edit;
  std::vector<app::RegionKind> regions;
  /// The count each region event came with, in the same order.
  std::vector<std::uint32_t> counts;
  std::vector<Click> clicks;
  std::vector<std::string> edits;
  int submits = 0;
  std::vector<detail::RowsChange> wanted;
};

// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_SUPPORT_H_
