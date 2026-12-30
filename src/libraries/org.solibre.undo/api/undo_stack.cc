#include <solibre/undo/undo_stack.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/memory/memory.h>
#include <solibre/undo/error.h>
#include <solibre/undo/stand_ins.h>

#include "core/undo_steps.h"

namespace solibre::undo {

namespace {

static_assert(static_cast<int>(UndoResult::kChanged) ==
                  static_cast<int>(detail::UndoOutcome::kChanged) &&
              static_cast<int>(UndoResult::kNothing) ==
                  static_cast<int>(detail::UndoOutcome::kNothing));

// What a registration is built from, which lives until it is built.
struct Registration {
  detail::ConstructReversal construct;
  const detail::ReversalOps *ops;
  void *source;
};

// A held reversal begins with its ops, which run and destroy it.
const detail::ReversalOps &OpsOf(detail::ReversalNode *node) {
  return **static_cast<const detail::ReversalOps *const *>(
      detail::UndoSteps::Held(node));
}

detail::UndoOutcome RunHeld(detail::ReversalNode *node) {
  return static_cast<detail::UndoOutcome>(
      OpsOf(node).invoke(detail::UndoSteps::Held(node)));
}

void DestroyHeld(detail::ReversalNode *node) {
  OpsOf(node).destroy(detail::UndoSteps::Held(node));
}

// Registers a held reversal of `bytes` in `steps`, built by `construct` from
// `source`.
std::expected<void, Error> RegisterInto(
    detail::UndoSteps &steps, std::string_view name, std::size_t bytes,
    const detail::ReversalOps *ops, detail::ConstructReversal construct,
    void *source, const detail::StepOptions &options) {
  Registration registration{
      .construct = construct, .ops = ops, .source = source};
  return steps.RegisterErased(
      name, bytes,
      detail::UndoSteps::Ops{.invoke = RunHeld, .destroy = DestroyHeld},
      [](void *where, void *given) {
        const auto &made = *static_cast<const Registration *>(given);
        made.construct(where, made.ops, made.source);
      },
      &registration, options);
}

}  // namespace

// The stack's state, kept out of the interface. Hidden, as the rest of the
// library's internals are, even though its class is exported. Its members are
// the stack's own, which no other code reaches.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct __attribute__((visibility("hidden"))) UndoStack::Impl final {
  Impl(memory::MemoryPort &memory, UndoStack &owner)
      : steps(memory), stand_ins(owner) {
    // The stack starts out as it is: nothing has changed yet.
    static_cast<void>(steps.TakeChanged());
  }
  Impl(const Impl &) = delete;
  Impl &operator=(const Impl &) = delete;
  Impl(Impl &&) = delete;
  Impl &operator=(Impl &&) = delete;
  ~Impl() = default;

  /// Tells the owner of the stand-ins that what it holds ends a run.
  void Break() const {
    if (on_break) {
      on_break();
    }
  }

  std::expected<void, Error> Run(bool redo) {
    const auto ran = redo ? steps.Redo() : steps.Undo();
    if (!ran) {
      return std::unexpected(ran.error());
    }
    return {};
  }

  detail::UndoSteps steps;
  solibre::undo::StandIns stand_ins;
  std::function<void()> on_changed;
  std::function<void(bool redo)> on_asked;
  std::function<void()> on_break;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

UndoStack::UndoStack(memory::MemoryPort &memory)
    : impl_(std::make_unique<Impl>(memory, *this)) {}

UndoStack::~UndoStack() = default;

std::expected<void, Error> UndoStack::RegisterErased(
    std::string_view name, bool named, std::uint64_t merge_id,
    std::size_t bytes, const detail::ReversalOps *ops,
    detail::ConstructReversal construct, void *source) {
  if (named && !detail::IsUndoName(name)) {
    return std::unexpected(Error::kOutOfRange);
  }
  const auto registered =
      RegisterInto(impl_->steps, name, bytes, ops, construct, source,
                   detail::StepOptions{.merge_id = merge_id});
  if (registered && !impl_->steps.Running()) {
    // A step of the app's own ends every run of the stand-ins' (R46, R51);
    // what Undo and Redo register is the opposite step, not new work.
    impl_->Break();
  }
  return registered;
}

std::expected<void, Error> UndoStack::BeginGroup() {
  return impl_->steps.BeginGroup();
}

std::expected<void, Error> UndoStack::EndGroup() {
  return impl_->steps.EndGroup();
}

void UndoStack::Pause() { impl_->steps.Pause(); }

std::expected<void, Error> UndoStack::Resume() { return impl_->steps.Resume(); }

std::expected<void, Error> UndoStack::SetLimit(std::size_t limit) {
  return impl_->steps.SetLimit(limit);
}

void UndoStack::SetByteLimit(std::size_t bytes) {
  impl_->steps.SetByteLimit(bytes);
}

std::size_t UndoStack::HeldBytes() const { return impl_->steps.HeldBytes(); }

std::expected<void, Error> UndoStack::Undo() { return impl_->Run(false); }

std::expected<void, Error> UndoStack::Redo() { return impl_->Run(true); }

std::expected<void, Error> UndoStack::RemoveAll() {
  const auto removed = impl_->steps.RemoveAll();
  if (removed) {
    impl_->Break();
  }
  return removed;
}

std::expected<void, Error> UndoStack::SetClean() {
  const auto marked = impl_->steps.SetClean();
  if (marked) {
    // A save separates two runs of typing (R46).
    impl_->Break();
  }
  return marked;
}

bool UndoStack::IsClean() const { return impl_->steps.IsClean(); }

bool UndoStack::CanUndo() const { return impl_->steps.CanUndo(); }

bool UndoStack::CanRedo() const { return impl_->steps.CanRedo(); }

std::string UndoStack::UndoName() const {
  return std::string(impl_->steps.UndoName());
}

std::string UndoStack::RedoName() const {
  return std::string(impl_->steps.RedoName());
}

void UndoStack::EndTurn() {
  impl_->steps.EndTurn();
  if (impl_->steps.TakeChanged() && impl_->on_changed) {
    // A copy, as the handler may set another in its place.
    const auto handler = impl_->on_changed;
    handler();
  }
}

void UndoStack::OnChanged(std::function<void()> handler) {
  impl_->on_changed = std::move(handler);
}

void UndoStack::OnAsked(std::function<void(bool redo)> handler) {
  impl_->on_asked = std::move(handler);
}

void UndoStack::AskUndo() {
  if (impl_->on_asked) {
    impl_->on_asked(false);
    return;
  }
  // An error is dropped, the step staying for a later try.
  [[maybe_unused]] const auto dropped = Undo();
}

void UndoStack::AskRedo() {
  if (impl_->on_asked) {
    impl_->on_asked(true);
    return;
  }
  [[maybe_unused]] const auto dropped = Redo();
}

class StandIns &UndoStack::StandIns() { return impl_->stand_ins; }

std::expected<void, Error> StandIns::RegisterErased(
    std::string_view name, StepKey key, std::size_t bytes,
    const detail::ReversalOps *ops, detail::ConstructReversal construct,
    void *source) {
  if (!detail::IsUndoName(name)) {
    return std::unexpected(Error::kOutOfRange);
  }
  return RegisterInto(
      stack_->impl_->steps, name, bytes, ops, construct, source,
      detail::StepOptions{
          .key = detail::StepKey{.owner = key.owner, .detail = key.detail},
          .standalone = true});
}

void StandIns::DropWhere(bool (*match)(const void *, const StepKey &),
                         const void *context) {
  stack_->impl_->steps.DropIf([match, context](const detail::StepKey &key) {
    return match(context, StepKey{.owner = key.owner, .detail = key.detail});
  });
}

bool StandIns::Restore(StepKey key) {
  return stack_->impl_->steps.Restore(
      detail::StepKey{.owner = key.owner, .detail = key.detail});
}

void StandIns::MarkDirty() { stack_->impl_->steps.MarkDirty(); }

void StandIns::LoseClean() { stack_->impl_->steps.LoseClean(); }

void StandIns::OnBreak(std::function<void()> handler) {
  stack_->impl_->on_break = std::move(handler);
}

memory::MemoryPort &StandIns::Memory() const {
  return stack_->impl_->steps.Memory();
}

bool StandIns::Fits(std::size_t bytes) const {
  return stack_->impl_->steps.Fits(bytes);
}

void StandIns::Reset() {
  stack_->impl_->steps.DropIf([](const detail::StepKey &) { return true; });
  stack_->impl_->on_break = nullptr;
}

}  // namespace solibre::undo
