#include <solibre/toolkit/undo_stack.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/memory/memory.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/menu.h>

#include "core/desktop_port.h"
#include "core/events.h"
#include "core/typing_steps.h"
#include "core/undo_steps.h"
#include "core_access.h"
#include "undo_registry.h"

namespace solibre::toolkit {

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

// The active stack's Undo or Redo, which drops an error, the step staying.
void AskActive(Application &application, bool redo) {
  if (detail::StackEvents *active =
          detail::CoreAccess::ActiveStack(application)) {
    active->UndoAsked(redo);
  }
}

}  // namespace

// The stack's state, kept out of the interface. Hidden, as the rest of the
// library's internals are, even though its class is exported. Its members are
// the stack's own, which no other code reaches.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct __attribute__((visibility("hidden"))) UndoStack::Impl final
    : detail::StackEvents,
      detail::TextHistory {
  Impl(Application &owner, memory::MemoryPort &memory)
      : application(&owner), steps(memory), typing(steps, *this) {
    // The stack starts out as it is: nothing has changed yet.
    static_cast<void>(steps.TakeChanged());
  }
  Impl(const Impl &) = delete;
  Impl &operator=(const Impl &) = delete;
  Impl(Impl &&) = delete;
  Impl &operator=(Impl &&) = delete;
  ~Impl() override = default;

  // What the worker tells the stack (R51, R52).
  void TextStep(const detail::FieldKey &field, Change change,
                std::uint32_t serial) override {
    typing.OnReport(field, change, serial);
  }
  void Forget(const detail::FieldKey &field) override { typing.Forget(field); }
  void ForgetWindow(std::uint32_t window) override {
    typing.ForgetWindow(window);
  }
  void UndoAsked(bool redo) override {
    if (on_asked) {
      on_asked(redo);
      return;
    }
    // An error is dropped, the step staying for a later try.
    static_cast<void>(redo ? Redo() : Undo());
  }

  // What the Typing steps ask of the worker (R51). Before the application is
  // connected there is no worker, and no field to have a step.
  void UndoText(const detail::FieldKey &field, std::uint32_t serial,
                bool redo) override {
    if (detail::DesktopPort *port =
            detail::CoreAccess::Requests(*application)) {
      [[maybe_unused]] const auto sent =
          port->UndoText(field.window, field.node, serial, redo);
    }
  }
  void TextBreak(const detail::FieldKey &field, std::uint32_t serial) override {
    if (detail::DesktopPort *port =
            detail::CoreAccess::Requests(*application)) {
      [[maybe_unused]] const auto sent =
          port->TextBreak(field.window, field.node, serial);
    }
  }

  std::expected<void, Error> Undo() { return Run(false); }
  std::expected<void, Error> Redo() { return Run(true); }

  std::expected<void, Error> Run(bool redo) {
    const auto ran = redo ? steps.Redo() : steps.Undo();
    if (!ran) {
      return std::unexpected(ran.error());
    }
    return {};
  }

  /// The turn ends: what was registered joins the stack, and `OnChanged`
  /// hears of a change once.
  void EndTurn() {
    steps.EndTurn();
    if (steps.TakeChanged() && on_changed) {
      // A copy, as the handler may set another in its place.
      const auto handler = on_changed;
      handler();
    }
  }

  [[nodiscard]] detail::UndoView View() const {
    return {steps.CanUndo(), steps.CanRedo(), std::string(steps.UndoName()),
            std::string(steps.RedoName())};
  }

  Application *application;
  // Before `typing`, so that the Typing steps' reversals go (unrun) with the
  // steps after the object they name.
  detail::UndoSteps steps;
  detail::TypingSteps typing;
  std::function<void()> on_changed;
  std::function<void(bool redo)> on_asked;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

UndoStack::UndoStack(Application &application, memory::MemoryPort &memory)
    : impl_(std::make_unique<Impl>(application, memory)) {
  detail::CoreAccess::Undo(application)->Add(*this);
}

UndoStack::~UndoStack() {
  // An application being destroyed has gone already from its windows and has
  // no more to be told.
  Application &application = *impl_->application;
  if (detail::UndoRegistry *registry = detail::CoreAccess::Undo(application)) {
    registry->Remove(*this);
    detail::CoreAccess::StackGone(application, *impl_);
  }
}

std::expected<void, Error> UndoStack::RegisterErased(
    std::string_view name, bool named, std::uint64_t merge_id,
    std::size_t bytes, const detail::ReversalOps *ops,
    detail::ConstructReversal construct, void *source) {
  if (named && !detail::IsUndoName(name)) {
    return std::unexpected(Error::kOutOfRange);
  }
  Registration registration{construct, ops, source};
  const auto registered = impl_->steps.RegisterErased(
      name, bytes, detail::UndoSteps::Ops{RunHeld, DestroyHeld},
      [](void *where, void *given) {
        const auto &made = *static_cast<const Registration *>(given);
        made.construct(where, made.ops, made.source);
      },
      &registration, detail::StepOptions{.merge_id = merge_id});
  if (registered && !impl_->steps.Running()) {
    // A step of the app's own ends every joined field's typing run (R46,
    // R51); what Undo and Redo register is the opposite step, not new work.
    impl_->typing.BreakAll();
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

std::expected<void, Error> UndoStack::Undo() { return impl_->Undo(); }

std::expected<void, Error> UndoStack::Redo() { return impl_->Redo(); }

std::expected<void, Error> UndoStack::RemoveAll() {
  const auto removed = impl_->steps.RemoveAll();
  if (removed) {
    impl_->typing.BreakAll();
  }
  return removed;
}

std::expected<void, Error> UndoStack::SetClean() {
  const auto marked = impl_->steps.SetClean();
  if (marked) {
    // A save separates two typing runs (R46).
    impl_->typing.BreakAll();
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

void UndoStack::OnAsked(std::function<void(bool redo)> handler) {
  impl_->on_asked = std::move(handler);
}

void UndoStack::OnChanged(std::function<void()> handler) {
  impl_->on_changed = std::move(handler);
}

std::expected<void, Error> UndoStack::AddMenuItems(Application &application,
                                                   Menu &menu) {
  const auto undo = menu.AddItem("Undo", "Super+Z");
  if (!undo) {
    return std::unexpected(undo.error());
  }
  const auto redo = menu.AddItem("Redo", "Super+Shift+Z");
  if (!redo) {
    return std::unexpected(redo.error());
  }
  MenuItem &undo_item = undo->get();
  MenuItem &redo_item = redo->get();
  // Both items start disabled: there is no step yet. The application outlives
  // its menus, which it owns.
  for (MenuItem *item : {&undo_item, &redo_item}) {
    if (const auto disabled = item->SetEnabled(false); !disabled) {
      return disabled;
    }
  }
  undo_item.OnPicked([&application] { AskActive(application, false); });
  redo_item.OnPicked([&application] { AskActive(application, true); });
  detail::CoreAccess::Undo(application)->AddItems(menu, undo_item, redo_item);
  return {};
}

detail::StackEvents &detail::CoreAccess::EventsOf(UndoStack &stack) {
  return *stack.impl_;
}

void detail::CoreAccess::EndTurn(UndoStack &stack) { stack.impl_->EndTurn(); }

detail::UndoView detail::CoreAccess::ViewOf(const StackEvents &stack) {
  // Only an `Impl` is ever given as a stack's events.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
  return static_cast<const UndoStack::Impl &>(stack).View();
}

}  // namespace solibre::toolkit
