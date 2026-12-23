// The toolkit's stock icons: the icons of the entry kinds, which an icon theme
// holds (file-libraries R31, R32).
#ifndef SOLIBRE_TOOLKIT_STOCK_ICON_H_
#define SOLIBRE_TOOLKIT_STOCK_ICON_H_

#include <cstdint>

namespace solibre::toolkit {

/// A stock icon: a kind icon the icon theme holds, named by a value so that a
/// misspelled icon is a compile error. `Image::SetStockIcon` shows one.
enum class StockIcon : std::uint8_t {
  kFolder,
  kDocument,
  kText,
  kImage,
  kPdf,
  kAudio,
  kVideo,
  kArchive,
  kTrash,
  kSidebar,
  kMenu,
  kSearch,
  kChevronRight,
  kChevronDown,
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_STOCK_ICON_H_
