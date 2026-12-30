#include "csv.h"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <string>
#include <string_view>

#include <solibre/memory/memory.h>

#include "address.h"
#include "sheet.h"

namespace solibre::spreadsheet {

namespace {

constexpr std::string_view kBom = "\xEF\xBB\xBF";

// A non-empty CSV field: its place, where its bytes lie in the file, and how
// many bytes its text has once quotes are taken off.
struct Extent {
  Address address;
  std::size_t begin = 0;
  std::size_t end = 0;
  std::size_t length = 0;
};

// The first pass: where each non-empty field lies, and whether the file fits
// the limits. It copies no text, so what is held while reading is the file's
// bytes and a small record of each field.
class Scanner {
 public:
  Scanner(std::string_view bytes, memory::FallibleVector<Extent> &extents)
      : bytes_(bytes), extents_(&extents) {}

  std::expected<void, CsvFailure> Run() {
    if (bytes_.starts_with(kBom)) {
      pos_ = kBom.size();
    }
    while (pos_ < bytes_.size()) {
      if (!ScanRecord()) {
        return std::unexpected(failure_);
      }
    }
    return {};
  }

 private:
  bool Fail(CsvFailure why) {
    failure_ = why;
    return false;
  }

  [[nodiscard]] bool AtRecordEnd() const {
    return pos_ >= bytes_.size() || bytes_[pos_] == '\r' ||
           bytes_[pos_] == '\n';
  }

  // Past a record end: CR LF, a lone CR or a lone LF.
  void SkipRecordEnd() {
    if (pos_ < bytes_.size() && bytes_[pos_] == '\r') {
      ++pos_;
      if (pos_ < bytes_.size() && bytes_[pos_] == '\n') {
        ++pos_;
      }
    } else if (pos_ < bytes_.size() && bytes_[pos_] == '\n') {
      ++pos_;
    }
  }

  bool ScanRecord() {
    if (row_ >= kRows) {
      return Fail(CsvFailure::kTooBig);
    }
    int column = 0;
    for (bool more = true; more; more = Comma()) {
      if (column >= kColumns) {
        return Fail(CsvFailure::kTooBig);
      }
      if (!ScanField(column)) {
        return false;
      }
      ++column;
    }
    SkipRecordEnd();
    ++row_;
    return true;
  }

  bool Comma() {
    if (pos_ < bytes_.size() && bytes_[pos_] == ',') {
      ++pos_;
      return true;
    }
    return false;
  }

  bool ScanField(int column) {
    const std::size_t begin = pos_;
    std::size_t length = 0;
    if (pos_ < bytes_.size() && bytes_[pos_] == '"') {
      length += ScanQuoted();
    }
    // The rest of the field is kept as it is: after a quoted part's closing
    // quote too.
    while (!AtRecordEnd() && bytes_[pos_] != ',') {
      ++length;
      ++pos_;
    }
    if (length > kMostInputBytes) {
      return Fail(CsvFailure::kTooBig);
    }
    if (length > 0 &&
        !extents_->PushBack({.address = {.row = row_, .column = column},
                             .begin = begin,
                             .end = pos_,
                             .length = length})) {
      return Fail(CsvFailure::kNoMemory);
    }
    return true;
  }

  // From the opening quote past the closing one, or to the end of the file
  // when it was left open; how many bytes of text it held.
  std::size_t ScanQuoted() {
    std::size_t length = 0;
    ++pos_;
    while (pos_ < bytes_.size()) {
      if (bytes_[pos_] == '"') {
        if (pos_ + 1 < bytes_.size() && bytes_[pos_ + 1] == '"') {
          pos_ += 2;
          ++length;
          continue;
        }
        ++pos_;
        return length;
      }
      ++pos_;
      ++length;
    }
    return length;
  }

  std::string_view bytes_;
  memory::FallibleVector<Extent> *extents_;
  std::size_t pos_ = 0;
  int row_ = 0;
  CsvFailure failure_ = CsvFailure::kNoMemory;
};

// The second pass: the text of the field at `raw`, quotes taken off, into
// `text`, which has room reserved for it.
bool Unquote(std::string_view raw, memory::FallibleText &text) {
  if (!raw.starts_with('"')) {
    return text.Append(raw);
  }
  std::size_t pos = 1;
  while (pos < raw.size()) {
    const std::size_t quote = raw.find('"', pos);
    if (quote == std::string_view::npos) {
      return text.Append(raw.substr(pos));  // a quote left open
    }
    if (!text.Append(raw.substr(pos, quote - pos))) {
      return false;
    }
    if (quote + 1 < raw.size() && raw[quote + 1] == '"') {
      if (!text.Append("\"")) {
        return false;
      }
      pos = quote + 2;
      continue;
    }
    // The closing quote; what follows it is kept as it is.
    return text.Append(raw.substr(quote + 1));
  }
  return true;
}

bool NeedsQuotes(std::string_view field, bool first) {
  if (first && field.starts_with(kBom)) {
    return true;
  }
  return field.find_first_of(",\"\r\n") != std::string_view::npos;
}

void WriteField(std::string_view field, bool first, CsvSink &sink) {
  if (!NeedsQuotes(field, first)) {
    sink.Write(field);
    return;
  }
  std::string quoted = "\"";
  for (const char c : field) {
    quoted += c;
    if (c == '"') {
      quoted += '"';
    }
  }
  quoted += '"';
  sink.Write(quoted);
}

}  // namespace

std::expected<Records, CsvFailure> ReadCsv(std::string_view bytes,
                                           memory::MemoryPort &memory) {
  memory::FallibleVector<Extent> extents(memory);
  Scanner scanner(bytes, extents);
  if (const auto scanned = scanner.Run(); !scanned) {
    return std::unexpected(scanned.error());
  }
  Records records;
  const bool built = records.data_.Build(
      memory, extents.size(), [&memory, &extents](std::size_t i) {
        return InputRecord{.address = extents[i].address,
                           .text = memory::FallibleText(memory)};
      });
  if (!built) {
    return std::unexpected(CsvFailure::kNoMemory);
  }
  records.size_ = extents.size();
  for (std::size_t i = 0; i < extents.size(); ++i) {
    const Extent &extent = extents[i];
    memory::FallibleText &text = records.data_[i].text;
    if (!text.Reserve(extent.length) ||
        !Unquote(bytes.substr(extent.begin, extent.end - extent.begin), text)) {
      return std::unexpected(CsvFailure::kNoMemory);
    }
  }
  return records;
}

void WriteCsv(const Sheet &sheet, CsvSink &sink) {
  int last_row = -1;
  int last_column = -1;
  for (int row = 0; row < kRows; ++row) {
    for (int column = 0; column < kColumns; ++column) {
      if (!sheet.Input({.row = row, .column = column}).empty()) {
        last_row = row;
        last_column = std::max(last_column, column);
      }
    }
  }
  for (int row = 0; row <= last_row; ++row) {
    for (int column = 0; column <= last_column; ++column) {
      if (column > 0) {
        sink.Write(",");
      }
      WriteField(sheet.Input({.row = row, .column = column}),
                 row == 0 && column == 0, sink);
    }
    sink.Write("\r\n");
  }
}

}  // namespace solibre::spreadsheet
