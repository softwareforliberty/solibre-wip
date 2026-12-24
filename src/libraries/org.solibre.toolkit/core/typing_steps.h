// The Typing steps of an undo stack (toolkit-parts R46, R47, R48, R51, R52,
// ADR 0025): each step a joined field's worker history reports as `added` is
// stood in the stack by one step named `Typing`, whose undo and redo ask the
// worker to undo or redo that serial. The worker's reports come in one
// ordered stream; this keeps the stack in step with them. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_TYPING_STEPS_H_
#define SOLIBRE_TOOLKIT_CORE_TYPING_STEPS_H_

#include <cstddef>
#include <cstdint>

#include <solibre/memory/memory.h>
#include <solibre/undo/stand_ins.h>
#include <solibre/undo/undo_stack.h>

#include "protocol/app.h"

namespace solibre::toolkit::detail {

/// A joined field or text area: the window it is in and its node there.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct FieldKey {
  std::uint32_t window = 0;
  std::uint32_t node = 0;
  friend bool operator==(const FieldKey &, const FieldKey &) = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What the toolkit asks of a worker: undo or redo one step of a field, and
/// stop the next typing joining the field's step `serial`.
class TextHistory {
 public:
  TextHistory() = default;
  TextHistory(const TextHistory &) = delete;
  TextHistory &operator=(const TextHistory &) = delete;
  TextHistory(TextHistory &&) = delete;
  TextHistory &operator=(TextHistory &&) = delete;
  virtual ~TextHistory() = default;
  virtual void UndoText(const FieldKey &field, std::uint32_t serial,
                        bool redo) = 0;
  virtual void TextBreak(const FieldKey &field, std::uint32_t serial) = 0;
};

class TypingSteps {
 public:
  /// The Typing steps of `stack`, asking `worker` to undo and redo them; both
  /// outlive it. They are the stack's stand-ins, whose `OnBreak` ends each
  /// field's run. A Typing step's reversal names this object, so whoever
  /// owns it calls the stand-ins' `Reset` before it goes.
  TypingSteps(undo::UndoStack &stack, TextHistory &worker)
      : stand_ins_(&stack.StandIns()),
        worker_(&worker),
        fields_(stand_ins_->Memory()) {
    stand_ins_->OnBreak([this] { BreakAll(); });
  }
  TypingSteps(const TypingSteps &) = delete;
  TypingSteps &operator=(const TypingSteps &) = delete;
  TypingSteps(TypingSteps &&) = delete;
  TypingSteps &operator=(TypingSteps &&) = delete;
  ~TypingSteps() = default;

  /// A report from the worker about `field`'s step `serial`, in the order it
  /// came. An `added` step the stack can't hold is not on the stack and the
  /// stack is never clean over it (R47); the worker answers `stale` for it
  /// later.
  void OnReport(const FieldKey &field,
                display::protocol::app::UndoChange change,
                std::uint32_t serial);

  /// An app registered a step of its own, or the stack was marked clean: the
  /// next typing in every field that has steps starts a step of its own
  /// (R46, R51).
  void BreakAll();

  /// The field was removed, or a text field lost keyboard focus: its steps
  /// and its key go whatever the worker reports (R51).
  void Forget(const FieldKey &field);

  /// The window moves to another stack: each of its fields' steps and keys go
  /// as a removal's do, and the next typing in each starts a step of its own.
  void ForgetWindow(std::uint32_t window);

  /// Steps the stack could not hold since the start.
  [[nodiscard]] std::size_t Unheld() const { return unheld_; }

 private:
  static constexpr unsigned kWindowShift = 32;
  struct Field {
    FieldKey key;
    std::uint32_t serial = 0;
  };
  /// A Typing step's reversal: asks the worker to undo or redo `serial` of
  /// `field`, and registers the opposite.
  class Reverse {
   public:
    Reverse(TypingSteps *typing, const FieldKey &field, std::uint32_t serial,
            bool redo)
        : typing_(typing), field_(field), serial_(serial), redo_(redo) {}
    undo::UndoResult operator()() const;

   private:
    TypingSteps *typing_;
    FieldKey field_;
    std::uint32_t serial_;
    bool redo_;
  };

  /// A field's key's owner: its window above its node.
  [[nodiscard]] static std::uint64_t Owner(const FieldKey &field) {
    return (std::uint64_t{field.window} << kWindowShift) | field.node;
  }
  [[nodiscard]] Field *Find(const FieldKey &field);
  void Add(const FieldKey &field, std::uint32_t serial);
  void Drop(const FieldKey &field);

  undo::StandIns *stand_ins_;
  TextHistory *worker_;
  memory::FallibleVector<Field> fields_;
  std::size_t unheld_ = 0;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TYPING_STEPS_H_
