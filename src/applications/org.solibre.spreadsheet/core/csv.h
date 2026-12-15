// CSV documents (spreadsheet R28 to R30): RFC 4180 read leniently, written
// strictly. Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_CSV_H_
#define SOLIBRE_SPREADSHEET_CORE_CSV_H_

#include <cstddef>
#include <expected>
#include <span>
#include <string_view>

#include "sheet.h"
#include "sheet_memory.h"

// Accessors are named as a plain container's.
// NOLINTBEGIN(readability-identifier-naming)
namespace solibre::spreadsheet {

/// The most bytes of a cell's input (Limits, R29).
inline constexpr std::size_t kMostInputBytes = 1024;

/// Why a file wasn't read: more than 1,000 records, 26 fields in a record or
/// 1,024 bytes in a field (R29), or no memory to hold it.
enum class CsvFailure { kTooBig, kNoMemory };

/// What a file holds: each non-empty CSV field as a cell's input, in the
/// order they were read, row by row, each left to right. `Sheet::LoadAll`
/// takes the texts.
class Records {
 public:
  Records() = default;
  Records(const Records &) = delete;
  Records &operator=(const Records &) = delete;
  Records(Records &&) noexcept = default;
  Records &operator=(Records &&) noexcept = default;
  ~Records() = default;

  [[nodiscard]] std::span<InputRecord> fields() {
    return {data_.data(), size_};
  }

 private:
  friend std::expected<Records, CsvFailure> ReadCsv(std::string_view bytes,
                                                    SheetMemory &memory);
  FallibleArray<InputRecord> data_;
  std::size_t size_ = 0;
};

/// Reads a file's bytes as R28 says.
[[nodiscard]] std::expected<Records, CsvFailure> ReadCsv(std::string_view bytes,
                                                         SheetMemory &memory);

/// Where `WriteCsv` sends its bytes.
class CsvSink {
 public:
  CsvSink() = default;
  CsvSink(const CsvSink &) = delete;
  CsvSink &operator=(const CsvSink &) = delete;
  CsvSink(CsvSink &&) = delete;
  CsvSink &operator=(CsvSink &&) = delete;
  virtual ~CsvSink() = default;
  virtual void Write(std::string_view bytes) = 0;
};

/// Writes the sheet as R30 says.
void WriteCsv(const Sheet &sheet, CsvSink &sink);

}  // namespace solibre::spreadsheet
// NOLINTEND(readability-identifier-naming)

#endif  // SOLIBRE_SPREADSHEET_CORE_CSV_H_
