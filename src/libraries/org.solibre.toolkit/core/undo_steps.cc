#include "undo_steps.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/memory.h>

#include "scene/menus.h"

namespace solibre::toolkit::detail {

bool IsUndoName(std::string_view name) {
  return !name.empty() && name.size() <= kMostUndoNameBytes &&
         display::scene::IsDisplayText(name);
}

namespace {

constexpr std::size_t kMostLimit = 1000;

void CopyName(StepNode &step, std::string_view name) {
  step.name_size = static_cast<std::uint8_t>(name.size());
  std::ranges::copy(name, step.name.begin());
}

}  // namespace

UndoSteps::~UndoSteps() {
  FreeReversals(pending_.reversals);
  FreePool();
  DropAll(undo_);
  DropAll(redo_);
  DropAll(waiting_);
  if (spare_ != nullptr) {
    memory_->Free(spare_, sizeof(StepNode));
  }
}

std::expected<void, Error> UndoSteps::RegisterErased(
    std::string_view name, std::size_t bytes, const Ops &ops,
    Construct construct, void *source, StepOptions options) {
  if (name.size() > kMostUndoNameBytes) {
    return std::unexpected(Error::kOutOfRange);
  }
  // While a reversal runs, the step it registers is the opposite step.
  const bool standalone = options.standalone && !running_;
  if (paused_ > 0 && !standalone) {
    return {};
  }
  const auto claimed = Claim(kHeader + bytes, standalone);
  if (!claimed) {
    return std::unexpected(claimed.error());
  }
  ReversalNode *node = claimed->node;
  construct(Held(node), source);
  node->invoke = ops.invoke;
  node->destroy = ops.destroy;
  if (standalone) {
    AddStandalone(node, claimed->own, name, options);
  } else {
    Add(node, name, options);
  }
  return {};
}

ReversalNode *UndoSteps::TakeBlock(std::size_t bytes) {
  // A block held for a running reversal's registrations, when one fits.
  for (ReversalNode **at = &pool_; *at != nullptr; at = &(*at)->next) {
    if ((*at)->bytes >= bytes) {
      ReversalNode *found = *at;
      *at = found->next;
      found->next = nullptr;
      return found;
    }
  }
  const std::optional<void *> raw = memory_->Allocate(bytes);
  if (!raw.has_value()) {
    return nullptr;
  }
  ReversalNode *node = std::construct_at(static_cast<ReversalNode *>(*raw));
  node->bytes = bytes;
  return node;
}

void UndoSteps::FreeBlock(ReversalNode *node) {
  const std::size_t bytes = node->bytes;
  node->~ReversalNode();
  memory_->Free(node, bytes);
}

void UndoSteps::FreeReversals(ReversalNode *head) {
  while (head != nullptr) {
    ReversalNode *next = head->next;
    head->destroy(head);
    FreeBlock(head);
    head = next;
  }
}

void UndoSteps::FreePool() {
  while (pool_ != nullptr) {
    ReversalNode *next = pool_->next;
    FreeBlock(pool_);
    pool_ = next;
  }
}

ReversalNode *UndoSteps::TakeSlot(std::size_t bytes) {
  if (!slot_open_ || slot_ == nullptr || bytes > slot_->bytes) {
    return nullptr;
  }
  return std::exchange(slot_, nullptr);
}

StepNode *UndoSteps::NewStep() {
  const std::optional<void *> raw = memory_->Allocate(sizeof(StepNode));
  return raw.has_value() ? ::new (*raw) StepNode() : nullptr;
}

bool UndoSteps::Reserve() {
  if (spare_ == nullptr) {
    spare_ = NewStep();
  }
  return spare_ != nullptr;
}

void UndoSteps::Add(ReversalNode *node, std::string_view name,
                    const StepOptions &options) {
  // A registration outside Undo and Redo drops every redo step (R43), now
  // that it can no longer fail.
  if (!running_) {
    DropAll(redo_);
  }
  if (!pending_open_) {
    pending_open_ = true;
    CopyName(pending_, name);
    pending_.merge_id = options.merge_id;
    pending_.key = options.key;
  }
  node->next = pending_.reversals;
  pending_.reversals = node;
}

void UndoSteps::AddStandalone(ReversalNode *node, StepNode *own,
                              std::string_view name,
                              const StepOptions &options) {
  DropAll(redo_);
  own->reversals = node;
  own->key = options.key;
  CopyName(*own, name);
  if (depth_ > 0) {
    // R44: above the open group's step, once it closes.
    Push(waiting_, own);
    return;
  }
  // R44: the turn's pending step is closed before it, and what comes next
  // starts another.
  Join(undo_, 0, false);
  Place(own);
}

void UndoSteps::Push(StepList &list, StepNode *step) {
  step->older = list.newest;
  step->newer = nullptr;
  if (list.newest != nullptr) {
    list.newest->newer = step;
  } else {
    list.oldest = step;
  }
  list.newest = step;
  ++list.count;
}

void UndoSteps::Unlink(StepList &list, StepNode *step) {
  (step->older != nullptr ? step->older->newer : list.oldest) = step->newer;
  (step->newer != nullptr ? step->newer->older : list.newest) = step->older;
  step->older = nullptr;
  step->newer = nullptr;
  --list.count;
}

void UndoSteps::LoseCleanIf(std::uint64_t id) {
  if (clean_valid_ && clean_id_ == id) {
    clean_valid_ = false;
  }
}

void UndoSteps::LoseCleanIfBetween(std::uint64_t id) {
  const std::uint64_t place = Position();
  const bool between = clean_id_ <= place ? id >= clean_id_ && id <= place
                                          : id > place && id <= clean_id_;
  if (between) {
    clean_valid_ = false;
  }
}

void UndoSteps::Destroy(StepNode *step) {
  LoseCleanIf(step->id);
  FreeReversals(step->reversals);
  step->~StepNode();
  memory_->Free(step, sizeof(StepNode));
}

void UndoSteps::DropAll(StepList &list) {
  while (list.newest != nullptr) {
    StepNode *step = list.newest;
    Unlink(list, step);
    Destroy(step);
  }
}

void UndoSteps::DropOldest() {
  StepNode *step = undo_.oldest;
  Unlink(undo_, step);
  // The empty stack is a place too, and can't be reached again (R47).
  LoseCleanIf(0);
  Destroy(step);
}

void UndoSteps::EnforceLimit() {
  while (limit_ != 0 && undo_.count > limit_) {
    DropOldest();
  }
}

void UndoSteps::DropWhere(bool (*match)(const void *, const StepKey &),
                          const void *context) {
  for (StepList *list : {&undo_, &redo_, &waiting_}) {
    for (StepNode *step = list->oldest; step != nullptr;) {
      StepNode *next = step->newer;
      if (step->key.owner != 0 && match(context, step->key)) {
        if (step->id != 0) {
          LoseCleanIfBetween(step->id);
        }
        Unlink(*list, step);
        Destroy(step);
      }
      step = next;
    }
  }
}

void UndoSteps::Place(StepNode *step) {
  step->id = next_id_++;
  Push(undo_, step);
  EnforceLimit();
}

std::expected<UndoSteps::Claimed, Error> UndoSteps::Claim(std::size_t bytes,
                                                          bool standalone) {
  // While a reversal runs, it may register one reversal no larger than
  // itself, into the block held for it (R49); nothing else is kept.
  ReversalNode *node = running_ ? TakeSlot(bytes) : TakeBlock(bytes);
  if (node == nullptr) {
    return std::unexpected(running_ ? Error::kOutOfRange : Error::kNoMemory);
  }
  // A standalone step is a node of its own; any other joins the pending one.
  StepNode *own = standalone ? NewStep() : nullptr;
  if (standalone ? own == nullptr : !Reserve()) {
    FreeBlock(node);
    return std::unexpected(Error::kNoMemory);
  }
  return Claimed{node, own};
}

bool UndoSteps::MergesIntoTop(const StepList &into) const {
  // R46: the same merge id on the top step merges into it, unless that step
  // is at the clean mark or was undone and redone.
  const StepNode *top = into.newest;
  return &into == &undo_ && !running_ && pending_.merge_id != 0 &&
         top != nullptr && top->merge_id == pending_.merge_id && !top->redone &&
         (!clean_valid_ || clean_id_ != top->id);
}

void UndoSteps::Join(StepList &into, std::uint64_t id, bool redone) {
  if (!pending_open_ || pending_.reversals == nullptr) {
    pending_open_ = false;
    return;
  }
  StepNode *step = spare_;
  spare_ = nullptr;
  if (MergesIntoTop(into)) {
    FreeReversals(pending_.reversals);
    pending_.reversals = nullptr;
    pending_open_ = false;
    spare_ = step;
    return;
  }
  ::new (step) StepNode();
  step->reversals = pending_.reversals;
  step->merge_id = pending_.merge_id;
  step->key = pending_.key;
  step->name_size = pending_.name_size;
  step->name = pending_.name;
  step->redone = redone;
  pending_.reversals = nullptr;
  pending_open_ = false;
  if (&into != &undo_) {
    step->id = id;
    Push(into, step);
  } else if (id != 0) {
    // A step Undo just ran keeps its place in the order, redone or not.
    step->id = id;
    Push(undo_, step);
    EnforceLimit();
  } else {
    Place(step);
  }
}

void UndoSteps::CloseTurn() {
  depth_ = 0;
  Join(undo_, 0, false);
  // The Typing steps that waited for the group go above its step (R44).
  while (waiting_.oldest != nullptr) {
    StepNode *step = waiting_.oldest;
    Unlink(waiting_, step);
    Place(step);
  }
}

void UndoSteps::EndTurn() {
  if (!running_) {
    CloseTurn();
  }
}

std::expected<void, Error> UndoSteps::BeginGroup() {
  if (running_) {
    return std::unexpected(Error::kOutOfRange);
  }
  ++depth_;
  return {};
}

std::expected<void, Error> UndoSteps::EndGroup() {
  if (running_ || depth_ == 0) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (depth_ == 1) {
    CloseTurn();
  } else {
    --depth_;
  }
  return {};
}

std::expected<void, Error> UndoSteps::Resume() {
  if (paused_ == 0) {
    return std::unexpected(Error::kOutOfRange);
  }
  --paused_;
  return {};
}

std::expected<void, Error> UndoSteps::SetLimit(std::size_t limit) {
  if (limit > kMostLimit) {
    return std::unexpected(Error::kOutOfRange);
  }
  limit_ = limit;
  EnforceLimit();
  return {};
}

std::expected<void, Error> UndoSteps::RemoveAll() {
  if (running_ || depth_ > 0) {
    return std::unexpected(Error::kOutOfRange);
  }
  EndTurn();
  DropAll(undo_);
  DropAll(redo_);
  DropAll(waiting_);
  clean_valid_ = false;
  return {};
}

std::expected<void, Error> UndoSteps::SetClean() {
  if (running_ || depth_ > 0) {
    return std::unexpected(Error::kOutOfRange);
  }
  EndTurn();
  clean_valid_ = true;
  clean_id_ = Position();
  return {};
}

bool UndoSteps::IsClean() const {
  return clean_valid_ && clean_id_ == Position() && !pending_open_ &&
         waiting_.count == 0;
}

void UndoSteps::MarkDirty() { LoseCleanIf(Position()); }

bool UndoSteps::HoldBlocksFor(const StepNode &step) {
  ReversalNode **tail = &pool_;
  for (const ReversalNode *r = step.reversals; r != nullptr; r = r->next) {
    const std::optional<void *> raw = memory_->Allocate(r->bytes);
    if (!raw.has_value()) {
      FreePool();
      return false;
    }
    ReversalNode *block = std::construct_at(static_cast<ReversalNode *>(*raw));
    block->bytes = r->bytes;
    *tail = block;
    tail = &block->next;
  }
  return true;
}

bool UndoSteps::RunReversals(StepNode &step) {
  bool changed = false;
  // A block is held for each reversal, so the pool lasts as long as they do.
  while (step.reversals != nullptr && pool_ != nullptr) {
    ReversalNode *r = step.reversals;
    step.reversals = r->next;
    // This reversal's own block, for the one reversal it may register.
    ReversalNode *block = pool_;
    pool_ = block->next;
    block->next = nullptr;
    slot_ = block;
    slot_open_ = true;
    const UndoOutcome outcome = r->invoke(r);
    slot_open_ = false;
    if (slot_ != nullptr) {
      FreeBlock(std::exchange(slot_, nullptr));
    }
    r->destroy(r);
    FreeBlock(r);
    if (outcome == UndoOutcome::kNothing) {
      // R48: the step goes, and nothing more of it runs; what ran before
      // keeps its redo. The stack is never clean again over it (R47).
      FreeReversals(step.reversals);
      step.reversals = nullptr;
      clean_valid_ = false;
      break;
    }
    changed = true;
  }
  return changed;
}

std::expected<UndoRan, Error> UndoSteps::Run(bool redo) {
  if (running_ || depth_ > 0) {
    return std::unexpected(Error::kOutOfRange);
  }
  EndTurn();
  StepList &from = redo ? redo_ : undo_;
  StepNode *step = from.newest;
  if (step == nullptr) {
    return UndoRan::kNothing;
  }
  // Hold, before anything changes, the room for what the reversals register:
  // a step for it and a block as big as each reversal's own (Q4).
  if (!Reserve() || !HoldBlocksFor(*step)) {
    return std::unexpected(Error::kNoMemory);
  }
  Unlink(from, step);
  CopyName(pending_, step->Name());
  pending_.merge_id = 0;
  pending_.key = step->key;
  pending_open_ = true;
  running_ = true;
  const bool changed = RunReversals(*step);
  running_ = false;
  FreePool();
  Join(redo ? undo_ : redo_, step->id, redo);
  step->~StepNode();
  memory_->Free(step, sizeof(StepNode));
  return changed ? UndoRan::kChanged : UndoRan::kNothing;
}

bool UndoSteps::TakeChanged() {
  Seen now;
  now.known = true;
  now.can_undo = CanUndo();
  now.can_redo = CanRedo();
  now.clean = IsClean();
  now.undo_size = static_cast<std::uint8_t>(UndoName().size());
  now.redo_size = static_cast<std::uint8_t>(RedoName().size());
  std::ranges::copy(UndoName(), now.undo.begin());
  std::ranges::copy(RedoName(), now.redo.begin());
  const bool changed =
      !seen_.known || now.can_undo != seen_.can_undo ||
      now.can_redo != seen_.can_redo || now.clean != seen_.clean ||
      now.undo_size != seen_.undo_size || now.redo_size != seen_.redo_size ||
      now.undo != seen_.undo || now.redo != seen_.redo;
  seen_ = now;
  return changed;
}

}  // namespace solibre::toolkit::detail
