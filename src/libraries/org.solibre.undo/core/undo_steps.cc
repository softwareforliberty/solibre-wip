#include "undo_steps.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include <solibre/undo/error.h>

namespace solibre::undo::detail {

namespace {

// The values are UTF-8's own, and the Unicode ranges of what a menu shows.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

// The code point of the well-formed sequence at `at` in `text`, with `at`
// moved past it, or nothing when it is not well formed: overlong, a
// surrogate, past U+10FFFF or cut short.
std::optional<std::uint32_t> NextCodePoint(std::string_view text,
                                           std::size_t &at) {
  // A sequence's lead byte says how many continuation bytes follow, which
  // bits of the lead are the code point's, and the least code point the
  // length may carry (a lower one is overlong).
  struct Lead {
    std::uint8_t first;
    std::uint8_t last;
    std::size_t extra;
    std::uint32_t mask;
    std::uint32_t lowest;
  };
  static constexpr std::array<Lead, 4> kLeads{
      Lead{.first = 0x00, .last = 0x7F, .extra = 0, .mask = 0x7F, .lowest = 0},
      Lead{.first = 0xC2,
           .last = 0xDF,
           .extra = 1,
           .mask = 0x1F,
           .lowest = 0x80},
      Lead{.first = 0xE0,
           .last = 0xEF,
           .extra = 2,
           .mask = 0x0F,
           .lowest = 0x800},
      Lead{.first = 0xF0,
           .last = 0xF4,
           .extra = 3,
           .mask = 0x07,
           .lowest = 0x10000}};
  const auto byte = static_cast<std::uint8_t>(text[at]);
  const auto *lead = std::ranges::find_if(kLeads, [byte](const Lead &each) {
    return byte >= each.first && byte <= each.last;
  });
  if (lead == kLeads.end() || text.size() - at <= lead->extra) {
    return std::nullopt;
  }
  std::uint32_t code = byte & lead->mask;
  for (std::size_t i = 1; i <= lead->extra; ++i) {
    const auto next = static_cast<std::uint8_t>(text[at + i]);
    if ((next & 0xC0U) != 0x80U) {
      return std::nullopt;
    }
    code = (code << 6U) | (next & 0x3FU);
  }
  const bool surrogate = code >= 0xD800 && code <= 0xDFFF;
  if (code < lead->lowest || code > 0x10FFFF || surrogate) {
    return std::nullopt;
  }
  at += lead->extra + 1;
  return code;
}

// Whether a code point is a control, a bidi embedding or override, or a bidi
// isolate, which a name never has.
bool IsHiddenCodePoint(std::uint32_t code) {
  struct Range {
    std::uint32_t first;
    std::uint32_t last;
  };
  static constexpr std::array<Range, 4> kHidden{
      Range{.first = 0x00, .last = 0x1F}, Range{.first = 0x7F, .last = 0x9F},
      Range{.first = 0x202A, .last = 0x202E},
      Range{.first = 0x2066, .last = 0x2069}};
  return std::ranges::any_of(kHidden, [code](const Range &each) {
    return code >= each.first && code <= each.last;
  });
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

// Whether `text` is well-formed UTF-8 without a hidden code point, which the
// toolkit's menus show as it stands.
bool IsDisplayText(std::string_view text) {
  std::size_t at = 0;
  while (at < text.size()) {
    const auto code = NextCodePoint(text, at);
    if (!code || IsHiddenCodePoint(*code)) {
      return false;
    }
  }
  return true;
}

}  // namespace

bool IsUndoName(std::string_view name) {
  return !name.empty() && name.size() <= kMostUndoNameBytes &&
         IsDisplayText(name);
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
    memory_.Free(spare_, sizeof(StepNode));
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
  const std::optional<void *> raw = memory_.Allocate(bytes);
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
  memory_.Free(node, bytes);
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
  const std::optional<void *> raw = memory_.Allocate(sizeof(StepNode));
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
  memory_.Free(step, sizeof(StepNode));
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

bool UndoSteps::OverLimit() const {
  return (limit_ != 0 && undo_.count > limit_) ||
         (byte_limit_ != 0 && memory_.Held() > byte_limit_);
}

void UndoSteps::EnforceLimit() {
  // The newest undo step stays, even alone over the byte limit; redo steps
  // are counted but never dropped (R47).
  while (undo_.oldest != undo_.newest && OverLimit()) {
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

bool UndoSteps::CanRestore(const StepNode *step, const StepKey &key,
                           bool redone) {
  return step != nullptr && !step->restored && step->redone == redone &&
         step->key == key;
}

bool UndoSteps::Restore(const StepKey &key) {
  if (running_ || key.owner == 0) {
    return false;
  }
  // The latest step undone is the next to redo; the latest redone, the top
  // step that Redo made.
  StepList &from = CanRestore(redo_.newest, key, false) ? redo_ : undo_;
  StepNode *step = from.newest;
  if (&from == &undo_ && !CanRestore(step, key, true)) {
    return false;
  }
  Unlink(from, step);
  step->restored = true;
  step->redone = false;
  Push(&from == &redo_ ? undo_ : redo_, step);
  return true;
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
  return Claimed{.node = node, .own = own};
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
    // The merged step may have grown through the memory it holds data in.
    EnforceLimit();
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

void UndoSteps::SetByteLimit(std::size_t bytes) {
  byte_limit_ = bytes;
  EnforceLimit();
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
    const std::optional<void *> raw = memory_.Allocate(r->bytes);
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
  memory_.Free(step, sizeof(StepNode));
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

}  // namespace solibre::undo::detail
