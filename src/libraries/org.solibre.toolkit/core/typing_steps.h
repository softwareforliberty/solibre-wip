// The Typing steps of an undo stack (toolkit-parts R46, R47, R48, R51, R52,
// ADR 0025): each step a joined field's worker history reports as `added` is
// stood in the stack by one step named `Typing`, whose undo and redo ask the
// worker to undo or redo that serial. The worker's reports come in one
// ordered stream; this keeps the stack in step with them. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_TYPING_STEPS_H_
#define SOLIBRE_TOOLKIT_CORE_TYPING_STEPS_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

#include <solibre/memory/memory.h>
#include <solibre/undo/stand_ins.h>
#include <solibre/undo/undo_stack.h>

#include "protocol/app.h"
#include "typing_record.h"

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

/// What the toolkit asks of the model of a field or area (file-tracking R40):
/// put an edit on its text, or take it off again.
class TextModel {
 public:
  TextModel() = default;
  TextModel(const TextModel &) = delete;
  TextModel &operator=(const TextModel &) = delete;
  TextModel(TextModel &&) = delete;
  TextModel &operator=(TextModel &&) = delete;
  virtual ~TextModel() = default;
  /// Applies `change` to `field`'s model, or reverses it when `reverse`; the
  /// views in `change` last only for the call.
  virtual void Apply(const FieldKey &field, const TextChange &change,
                     bool reverse) = 0;
};

/// What the text input gives the steps of an undo stack: each edit of a
/// field or area, and the end of a field's steps.
class EditSteps {
 public:
  EditSteps() = default;
  EditSteps(const EditSteps &) = delete;
  EditSteps &operator=(const EditSteps &) = delete;
  EditSteps(EditSteps &&) = delete;
  EditSteps &operator=(EditSteps &&) = delete;
  virtual ~EditSteps() = default;
  /// `field`'s model took `change`, sent as change `serial` at `time`
  /// milliseconds; false when the step can't be held.
  [[nodiscard]] virtual bool OnEdit(const FieldKey &field,
                                    const TextChange &change,
                                    std::uint32_t serial,
                                    std::int64_t time) = 0;
  /// `field`'s steps and key go.
  virtual void Forget(const FieldKey &field) = 0;
};

/// The steps of a window with no undo stack, or of a field that joins none:
/// it keeps nothing, and every edit is "held" by not being undoable.
class NoSteps final : public EditSteps {
 public:
  [[nodiscard]] bool OnEdit(const FieldKey & /*field*/,
                            const TextChange & /*change*/,
                            std::uint32_t /*serial*/,
                            std::int64_t /*time*/) override {
    return true;
  }
  void Forget(const FieldKey & /*field*/) override {}
};

class TypingSteps final : public EditSteps {
 public:
  /// The Typing steps of `stack` over the models `model` holds, which
  /// outlives it; the stack's stand-ins' `OnBreak` ends each field's run.
  /// Steps come from `OnEdit`, not `OnReport`.
  TypingSteps(undo::UndoStack &stack, TextModel &model)
      : stand_ins_(&stack.StandIns()),
        model_(&model),
        fields_(stand_ins_->Memory()) {
    stand_ins_->OnBreak([this] { BreakAll(); });
  }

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
  /// The Typing steps of `stack` of both kinds: those of `OnReport`, which ask
  /// `worker`, and those of `OnEdit`, which `model` carries out. All outlive
  /// it. A step of the model's is no concern of the worker's: a break or a
  /// forgotten window tells the worker only of fields it reported.
  TypingSteps(undo::UndoStack &stack, TextHistory &worker, TextModel &model)
      : stand_ins_(&stack.StandIns()),
        worker_(&worker),
        model_(&model),
        fields_(stand_ins_->Memory()) {
    stand_ins_->OnBreak([this] { BreakAll(); });
  }
  TypingSteps(const TypingSteps &) = delete;
  TypingSteps &operator=(const TypingSteps &) = delete;
  TypingSteps(TypingSteps &&) = delete;
  TypingSteps &operator=(TypingSteps &&) = delete;
  ~TypingSteps() override = default;

  /// A report from the worker about `field`'s step `serial`, in the order it
  /// came. An `added` step the stack can't hold is not on the stack and the
  /// stack is never clean over it (R47); the worker answers `stale` for it
  /// later.
  void OnReport(const FieldKey &field,
                display::protocol::app::UndoChange change,
                std::uint32_t serial);

  /// `field`'s model took `change`, sent as change `serial`, made at `time`
  /// milliseconds: a Typing step, or a join to the field's open one when
  /// both are printable insertions at the caret within a second and no break
  /// came (R40, R51). False when the step can't be held: the field's older
  /// steps go and the stack is never clean again (R47).
  [[nodiscard]] bool OnEdit(const FieldKey &field, const TextChange &change,
                            std::uint32_t serial, std::int64_t time) override;

  /// The worker refused every change after `after`: the field's steps made
  /// after it go, and its next typing starts a step of its own (R40).
  void Dropped(const FieldKey &field, std::uint32_t after);

  /// An app registered a step of its own, or the stack was marked clean: the
  /// next typing in every field that has steps starts a step of its own
  /// (R46, R51).
  void BreakAll();

  /// The field was removed, or a text field lost keyboard focus: its steps
  /// and its key go whatever the worker reports (R51).
  void Forget(const FieldKey &field) override;

  /// The window moves to another stack: each of its fields' steps and keys go
  /// as a removal's do, and the next typing in each starts a step of its own.
  void ForgetWindow(std::uint32_t window);

  /// Steps the stack could not hold since the start.
  [[nodiscard]] std::size_t Unheld() const { return unheld_; }

 private:
  static constexpr unsigned kWindowShift = 32;
  struct Field {
    FieldKey key;
    /// The worker's newest step, or the last change of the model's run.
    std::uint32_t serial = 0;
    /// The model's open run: its record, which a break ends, and its first
    /// change's serial.
    std::shared_ptr<TypingRecord> record;
    std::uint32_t first = 0;
    bool open = false;
  };
  /// A Typing step's reversal: asks the worker to undo or redo `serial` of
  /// `field`, and registers the opposite.
  class Reverse {
   public:
    Reverse(TypingSteps *typing, const FieldKey &field, std::uint32_t serial,
            bool redo, std::shared_ptr<TypingRecord> record = nullptr)
        : typing_(typing),
          field_(field),
          serial_(serial),
          redo_(redo),
          record_(std::move(record)) {}
    undo::UndoResult operator()() const;

   private:
    TypingSteps *typing_;
    FieldKey field_;
    std::uint32_t serial_;
    bool redo_;
    /// The model's change, when the step is of the model and not the worker.
    std::shared_ptr<TypingRecord> record_;
  };

  /// A field's key's owner: its window above its node.
  [[nodiscard]] static std::uint64_t Owner(const FieldKey &field) {
    return (std::uint64_t{field.window} << kWindowShift) | field.node;
  }
  [[nodiscard]] Field *Find(const FieldKey &field);
  void Add(const FieldKey &field, std::uint32_t serial);
  void Drop(const FieldKey &field);
  /// A step of `field` the stack can't hold: its older steps go and the
  /// stack is never clean again.
  void Lose(const FieldKey &field);

  undo::StandIns *stand_ins_;
  TextHistory *worker_ = nullptr;
  TextModel *model_ = nullptr;
  memory::FallibleVector<Field> fields_;
  std::size_t unheld_ = 0;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TYPING_STEPS_H_
