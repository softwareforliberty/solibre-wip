#include "edit_flow.h"

#include <algorithm>
#include <cstddef>
#include <string_view>
#include <utility>

#include <solibre/toolkit/memory.h>

#include "address.h"
#include "csv.h"

namespace solibre::spreadsheet {

namespace {

constexpr unsigned char kContinuationMask = 0xC0;
constexpr unsigned char kContinuation = 0x80;

// The byte `at` of `first` then `second`.
unsigned char ByteAt(std::string_view first, std::string_view second,
                     std::size_t at) {
  return static_cast<unsigned char>(
      at < first.size() ? first[at] : second[at - first.size()]);
}

// `first` then `second`, cut to a cell's 1,024 bytes on a character boundary,
// into `text`.
bool Compose(std::string_view first, std::string_view second,
             toolkit::FallibleText &text) {
  const std::size_t total = first.size() + second.size();
  std::size_t kept = std::min(total, kMostInputBytes);
  // The cut falls before the byte at `kept`, which mustn't continue a
  // character.
  while (kept < total && kept > 0 &&
         (ByteAt(first, second, kept) & kContinuationMask) == kContinuation) {
    --kept;
  }
  const std::size_t from_first = std::min(first.size(), kept);
  return text.Reserve(kept) && text.Append(first.substr(0, from_first)) &&
         text.Append(second.substr(0, kept - from_first));
}

}  // namespace

bool InputForEdit(std::string_view input, toolkit::FallibleText &text) {
  if (!text.Reserve(input.size())) {
    return false;
  }
  for (std::size_t i = 0; i < input.size(); ++i) {
    std::string_view piece = input.substr(i, 1);
    if (piece[0] == '\r' || piece[0] == '\n') {
      if (piece[0] == '\r' && i + 1 < input.size() && input[i + 1] == '\n') {
        ++i;
      }
      piece = " ";
    }
    if (!text.Append(piece)) {
      return false;
    }
  }
  return true;
}

void EditFlow::Answer(bool ok, EditSink &sink) {
  if (settling_) {
    settling_ = false;
    sink.Settled(ok);
  }
}

// A settle waits on an open edit, or on one asked to open; with neither it
// is answered.
void EditFlow::AnswerIfNothingWaits(EditSink &sink) {
  if (!open_ && !asked_) {
    Answer(true, sink);
  }
}

// An event came on `cell`: an edit asked on another cell was ignored by the
// worker, which never opens an edit but on the selected cell.
void EditFlow::Saw(Address cell, EditSink &sink) {
  selected_ = cell;
  if (asked_ && !(cell == asked_cell_)) {
    asked_ = false;
    AnswerIfNothingWaits(sink);
  }
}

void EditFlow::Ask(Address cell, bool in_bar, std::string_view text,
                   EditSink &sink) {
  asked_ = true;
  asked_cell_ = cell;
  sink.OpenEdit(in_bar, text);
}

void EditFlow::OnSelected(Address cell, EditSink &sink) {
  selected_ = cell;
  asked_ = false;  // a move ends a pending edit, and what was asked of it
  pending_ = false;
  AnswerIfNothingWaits(sink);
}

void EditFlow::OnStartEdit(Address cell, bool in_bar, EditSink &sink) {
  NoteLater();
  Saw(cell, sink);
  if (asked_ || open_) {
    return;  // the worker opens it in the bar when the bar was pressed
  }
  toolkit::FallibleText text(*memory_);
  if (!InputForEdit(sheet_->Input(cell), text)) {
    return;  // no memory: nothing is asked; typing or a move goes on from here
  }
  Ask(cell, in_bar, text.view(), sink);
}

void EditFlow::OnPending(Address cell, std::string_view /*text*/,
                         EditSink &sink) {
  NoteLater();
  Saw(cell, sink);
  pending_ = true;
  if (asked_ || open_) {
    return;
  }
  Ask(cell, false, {}, sink);  // typing began it: it holds the pending text
}

void EditFlow::OnDropped(Address cell, EditSink &sink) {
  selected_ = cell;
  asked_ = false;
  pending_ = false;
  AnswerIfNothingWaits(sink);
}

void EditFlow::OnOpened(Address cell, bool /*in_bar*/, EditSink &sink) {
  selected_ = cell;
  open_ = true;
  asked_ = false;
  pending_ = false;
  if (settling_) {
    sink.EndEdit();
  }
}

void EditFlow::Commit(Address cell, bool after_input, std::string_view text,
                      EditSink &sink) {
  toolkit::FallibleText composed(*memory_);
  const bool built = Compose(
      after_input ? sheet_->Input(cell) : std::string_view(), text, composed);
  if (built && sink.Commit(cell, composed.view())) {
    Answer(true, sink);
    return;
  }
  // R49: the text is kept, as far as there was memory for it, to open again.
  sink.ShowAgain(cell);
  failed_ = true;
  later_ = false;
  failed_cell_ = cell;
  if (built) {
    failed_text_ = std::move(composed);  // moved: it can't fail
  } else {
    failed_text_.Clear();
  }
  Answer(false, sink);
  sink.RequestPost();
}

void EditFlow::OnCommit(Address cell, bool after_input, std::string_view text,
                        EditSink &sink) {
  NoteLater();
  selected_ = cell;
  open_ = false;
  asked_ = false;
  pending_ = false;
  Commit(cell, after_input, text, sink);
}

void EditFlow::OnCancel(Address cell, EditSink &sink) {
  selected_ = cell;
  open_ = false;
  asked_ = false;
  pending_ = false;
  Answer(true, sink);
}

void EditFlow::OnClear(Address cell, EditSink &sink) {
  NoteLater();
  Saw(cell, sink);
  // R49: a clear that isn't held shows the cell as it was and goes no
  // further: no edit is reopened, for the user asked for none.
  if (sink.Commit(cell, {})) {
    Answer(true, sink);
    return;
  }
  sink.ShowAgain(cell);
  Answer(false, sink);
}

void EditFlow::OnPost(EditSink &sink) {
  if (!failed_) {
    return;
  }
  failed_ = false;
  if (later_) {
    return;  // later input stays; the failed text is lost
  }
  sink.Select(failed_cell_);
  selected_ = failed_cell_;
  Ask(failed_cell_, false, failed_text_.view(), sink);
}

void EditFlow::Settle(EditSink &sink) {
  settling_ = true;
  if (open_) {
    sink.EndEdit();
    return;
  }
  AnswerIfNothingWaits(sink);  // asked: answered at its open or its end
}

}  // namespace solibre::spreadsheet
