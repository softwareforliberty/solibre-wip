// A libFuzzer harness over the file Spreadsheet reads (spreadsheet Q2, R28 to
// R30): any bytes of at most 64 KiB are Too big or read into a sheet, which
// writes back to bytes that read as the same inputs in every cell.
// jscpd:ignore-start (a harness names the headers it uses)
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/memory.h>

#include "core/address.h"
#include "core/csv.h"
#include "core/sheet.h"
// jscpd:ignore-end

namespace {

namespace sheets = solibre::spreadsheet;

// The most bytes of a file the harness reads.
constexpr std::size_t kMostBytes = std::size_t{64} * 1024;

// Ends the run when `holds` doesn't.
void Require(bool holds) {
  if (!holds) {
    std::abort();
  }
}

// What a write gives, kept whole.
class Collect final : public sheets::CsvSink {
 public:
  void Write(std::string_view bytes) override { text_ += bytes; }
  [[nodiscard]] const std::string &Text() const { return text_; }

 private:
  std::string text_;
};

// A sheet read from `records`, which it takes.
sheets::Sheet Loaded(sheets::Records &records) {
  auto sheet = sheets::Sheet::Create(solibre::toolkit::HeapMemory());
  Require(sheet.has_value());
  Require(sheet->LoadAll(records.fields()).has_value());
  return std::move(*sheet);
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  if (size > kMostBytes) {
    return 0;
  }
  // The bytes are a file's, which the reader takes as a view of chars.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const std::string_view bytes(reinterpret_cast<const char *>(data), size);
  auto records = sheets::ReadCsv(bytes, solibre::toolkit::HeapMemory());
  if (!records.has_value()) {
    Require(records.error() == sheets::CsvFailure::kTooBig);
    return 0;
  }
  const sheets::Sheet first = Loaded(*records);
  Collect written;
  sheets::WriteCsv(first, written);
  auto again = sheets::ReadCsv(written.Text(), solibre::toolkit::HeapMemory());
  Require(again.has_value());
  const sheets::Sheet second = Loaded(*again);
  Require(first.NonEmpty() == second.NonEmpty());
  for (int i = 0; i < sheets::kCells; ++i) {
    const sheets::Address at = sheets::AddressOfIndex(i);
    Require(first.Input(at) == second.Input(at));
  }
  return 0;
}
