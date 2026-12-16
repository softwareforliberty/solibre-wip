#include "saved.h"

#include <cstddef>
#include <expected>
#include <string_view>
#include <utility>

#include <solibre/toolkit/memory.h>

#include "address.h"
#include "sheet.h"

namespace solibre::spreadsheet {

std::expected<Saved, NoMemory> Saved::Create(toolkit::MemoryPort &memory) {
  toolkit::FallibleArray<Entry> entries;
  if (!entries.Build(memory, kCells,
                     [&memory](std::size_t) { return Entry(memory); })) {
    return std::unexpected(NoMemory{});
  }
  return Saved(std::move(entries));
}

bool Saved::Hold(Address address, std::string_view before) {
  Entry &entry = entries_[address.Index()];
  if (entry.held) {
    return true;
  }
  if (!entry.text.Assign(before)) {
    return false;
  }
  entry.held = true;
  return true;
}

void Saved::Changed(Address address, std::string_view after) {
  Entry &entry = entries_[address.Index()];
  if (!entry.held) {
    return;
  }
  const bool differs = after != entry.text.view();
  differing_ += (differs ? 1 : 0) - (entry.differs ? 1 : 0);
  entry.differs = differs;
  if (!differs) {
    entry.text.Release();
    entry.held = false;
  }
}

void Saved::MarkSaved() {
  for (std::size_t i = 0; i < entries_.size(); ++i) {
    Entry &entry = entries_[i];
    if (entry.held) {
      entry.text.Release();
      entry.held = false;
      entry.differs = false;
    }
  }
  differing_ = 0;
}

}  // namespace solibre::spreadsheet
