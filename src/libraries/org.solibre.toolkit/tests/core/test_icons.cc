// Covers: desktop R37, R41, R42; file-libraries R31, R32
//
// The icon files of an app bundle: PAM rasters of straight RGBA read into the
// pixels the scene takes, the raster a scale needs, and the cache that reads
// each icon once.
#include "core/icons.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/stock_icon.h"

// The numbers are the icon files' limits and arbitrary values in them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::StockIcon;
using solibre::toolkit::detail::DecodePam;
using solibre::toolkit::detail::IconCache;
using solibre::toolkit::detail::kMaxIconBytes;
using solibre::toolkit::detail::kMaxIcons;
using solibre::toolkit::detail::Premultiplied;
using solibre::toolkit::detail::RasterIndexFor;
using solibre::toolkit::detail::StockIconName;
using solibre::toolkit::testing::FakeIconFiles;
using solibre::toolkit::testing::PamBytes;

// The pixels of a raster `side` across.
constexpr std::size_t Square(std::size_t side) { return side * side; }

// The data of a raster 97 pixels across and 1 high.
constexpr std::size_t kBytesOf97 = 97 * sizeof(std::uint32_t);

// The bytes of a PAM with the header text and then the data.
std::vector<std::uint8_t> Raw(const std::string &header, std::size_t data) {
  std::vector<std::uint8_t> bytes(header.begin(), header.end());
  bytes.resize(bytes.size() + data, 0x7F);
  return bytes;
}

bool Unreadable(const std::vector<std::uint8_t> &bytes) {
  const auto icon = DecodePam(bytes);
  return !icon.has_value() && icon.error() == Error::kIconUnreadable;
}

constexpr const char *kHeader =
    "P7\nWIDTH 2\nHEIGHT 1\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";

// Covers: desktop R37: the pixels come out as straight `0xAARRGGBB`, row by
// row.
void TestAPamIsReadIntoStraightPixels() {
  std::vector<std::uint8_t> bytes = Raw(kHeader, 0);
  constexpr std::array<std::uint8_t, 8> kData{0x11, 0x22, 0x33, 0x44,
                                              0xAA, 0xBB, 0xCC, 0xDD};
  bytes.insert(bytes.end(), kData.begin(), kData.end());

  const auto icon = DecodePam(bytes);

  Expect(icon.has_value());
  if (icon) {
    Expect(icon->width == 2 && icon->height == 1);
    Expect(
        (icon->pixels == std::vector<std::uint32_t>{0x44112233U, 0xDDAABBCCU}));
  }
}

// Covers: desktop R37, Icon files: another header, size or length is
// unreadable.
void TestAnyOtherHeaderSizeOrLengthIsUnreadable() {
  Expect(Unreadable({}));
  Expect(
      Unreadable(Raw("P6\nWIDTH 2\nHEIGHT 1\nDEPTH 4\nMAXVAL 255\n"
                     "TUPLTYPE RGB_ALPHA\nENDHDR\n",
                     8)));
  Expect(
      Unreadable(Raw("P7\nHEIGHT 1\nWIDTH 2\nDEPTH 4\nMAXVAL 255\n"
                     "TUPLTYPE RGB_ALPHA\nENDHDR\n",
                     8)));
  Expect(
      Unreadable(Raw("P7\nWIDTH 2\nHEIGHT 1\nDEPTH 3\nMAXVAL 255\n"
                     "TUPLTYPE RGB\nENDHDR\n",
                     6)));
  Expect(
      Unreadable(Raw("P7\nWIDTH 2\nHEIGHT 1\nDEPTH 4\nMAXVAL 65535\n"
                     "TUPLTYPE RGB_ALPHA\nENDHDR\n",
                     16)));
  Expect(
      Unreadable(Raw("P7\nWIDTH 2\nHEIGHT 1\nDEPTH 4\nMAXVAL 255\n"
                     "TUPLTYPE RGB_ALPHA\n",
                     8)));
  Expect(
      Unreadable(Raw("P7\nWIDTH x\nHEIGHT 1\nDEPTH 4\nMAXVAL 255\n"
                     "TUPLTYPE RGB_ALPHA\nENDHDR\n",
                     8)));
  Expect(
      Unreadable(Raw("P7\nWIDTH 0\nHEIGHT 1\nDEPTH 4\nMAXVAL 255\n"
                     "TUPLTYPE RGB_ALPHA\nENDHDR\n",
                     0)));
  Expect(
      Unreadable(Raw("P7\nWIDTH 2\nHEIGHT 0\nDEPTH 4\nMAXVAL 255\n"
                     "TUPLTYPE RGB_ALPHA\nENDHDR\n",
                     0)));
  Expect(
      Unreadable(Raw("P7\nWIDTH 97\nHEIGHT 1\nDEPTH 4\nMAXVAL 255\n"
                     "TUPLTYPE RGB_ALPHA\nENDHDR\n",
                     kBytesOf97)));
  // One byte short, and one over.
  Expect(Unreadable(Raw(kHeader, 7)));
  Expect(Unreadable(Raw(kHeader, 9)));
  // More than a file may hold.
  std::vector<std::uint8_t> big = PamBytes(96, 96);
  big.resize(kMaxIconBytes + 1);
  Expect(Unreadable(big));
  Expect(DecodePam(PamBytes(96, 96)).has_value());
}

// Covers: desktop R41: each colour is multiplied by the alpha, rounding to
// the nearest.
void TestPixelsArePremultipliedByTheirAlpha() {
  const std::array<std::uint32_t, 4> straight{0xFFFFFFFFU, 0x80FF0000U,
                                              0x00123456U, 0x01FF00FFU};

  const auto out = Premultiplied(straight);

  Expect(out.size() == 4);
  Expect(out.at(0) == 0xFFFFFFFFU);
  Expect(out.at(1) == 0x80800000U);
  Expect(out.at(2) == 0x00000000U);
  Expect(out.at(3) == 0x01010001U);
}

// Covers: desktop R42: the 1x raster up to a scale of 1, the 2x one above it.
void TestTheRasterForAScaleIsOneXAtOneAndTwoXAbove() {
  Expect(RasterIndexFor(0.5) == 0);
  Expect(RasterIndexFor(1.0) == 0);
  Expect(RasterIndexFor(1.25) == 1);
  Expect(RasterIndexFor(1.5) == 1);
  Expect(RasterIndexFor(2.0) == 1);
  Expect(RasterIndexFor(3.0) == 1);
}

// Covers: desktop R37, R42: both rasters are read, at the sizes the icon's
// size says.
void TestAnIconIsBothRastersAtItsSize() {
  FakeIconFiles files;
  files.AddIcon("/b", "app", 48);
  IconCache cache;

  const auto icon = cache.Load(files, "/b", "app", 48);

  Expect(icon.has_value());
  if (icon) {
    Expect((*icon)->size == 48);
    Expect((*icon)->rasters.at(0).size() == Square(48));
    Expect((*icon)->rasters.at(1).size() == Square(96));
  }
  Expect((files.reads == std::vector<std::string>{"/b/icons/app-1x.pam",
                                                  "/b/icons/app-2x.pam"}));
}

// Covers: desktop R37: a size outside 1 to 48, a name that is no file name,
// a file that is missing or another size is unreadable, and is not kept.
void TestAnIconThatCannotBeReadIsUnreadableAndNotKept() {
  FakeIconFiles files;
  files.AddIcon("/b", "app", 16);
  files.files["/b/icons/odd-1x.pam"] = PamBytes(16, 16);
  files.files["/b/icons/odd-2x.pam"] = PamBytes(33, 32);
  files.files["/b/icons/half-1x.pam"] = PamBytes(16, 16);
  IconCache cache;
  const auto unreadable = [&](const std::string &name, int size) {
    const auto icon = cache.Load(files, "/b", name, size);
    return !icon.has_value() && icon.error() == Error::kIconUnreadable;
  };

  Expect(unreadable("app", 0));
  Expect(unreadable("app", 49));
  Expect(unreadable("app", -1));
  Expect(unreadable("", 16));
  Expect(unreadable(".", 16));
  Expect(unreadable("..", 16));
  Expect(unreadable("a/b", 16));
  // Nothing was read for any of those.
  Expect(files.reads.empty());
  Expect(unreadable("missing", 16));
  Expect(unreadable("odd", 16));
  Expect(unreadable("half", 16));
  Expect(unreadable("app", 15));

  files.reads.clear();
  Expect(unreadable("odd", 16));
  Expect(!files.reads.empty());
  Expect(cache.Load(files, "/b", "app", 16).has_value());
}

// Covers: desktop R37 (D24): an icon is read once; the same name at another
// size or in another folder is another icon.
void TestAnIconIsReadOnceByItsFolderNameAndSize() {
  FakeIconFiles files;
  files.AddIcon("/b", "app", 16);
  files.AddIcon("/c", "app", 16);
  IconCache cache;

  const auto first = cache.Load(files, "/b", "app", 16);
  const auto again = cache.Load(files, "/b", "app", 16);
  Expect(first.has_value() && again.has_value());
  Expect(first.value_or(nullptr) == again.value_or(nullptr));
  Expect(files.reads.size() == 2);

  Expect(cache.Load(files, "/c", "app", 16).has_value());
  Expect(files.reads.size() == 4);
  // The same files, now at another size, are another icon.
  files.AddIcon("/b", "app", 32);
  Expect(cache.Load(files, "/b", "app", 32).has_value());
  Expect(files.reads.size() == 6);
}

// Covers: desktop R37 (D24): at most 64 icons are kept, the least recently
// used dropped.
void TestTheLeastRecentlyUsedIconIsDroppedPast64() {
  FakeIconFiles files;
  IconCache cache;
  for (std::size_t each = 0; each <= kMaxIcons; ++each) {
    files.AddIcon("/b", "icon" + std::to_string(each), 1);
  }
  for (std::size_t each = 0; each < kMaxIcons; ++each) {
    Expect(
        cache.Load(files, "/b", "icon" + std::to_string(each), 1).has_value());
  }
  // Using the first again makes the second the least recently used.
  Expect(cache.Load(files, "/b", "icon0", 1).has_value());
  files.reads.clear();

  Expect(cache.Load(files, "/b", "icon" + std::to_string(kMaxIcons), 1)
             .has_value());
  Expect(files.reads.size() == 2);
  files.reads.clear();

  Expect(cache.Load(files, "/b", "icon0", 1).has_value());
  Expect(files.reads.empty());
  Expect(cache.Load(files, "/b", "icon2", 1).has_value());
  Expect(files.reads.empty());
  Expect(cache.Load(files, "/b", "icon1", 1).has_value());
  Expect(files.reads.size() == 2);
}

// Covers: file-libraries R31: each stock icon is the file name of its kind in
// the theme.
void TestEachStockIconNamesItsFile() {
  Expect(StockIconName(StockIcon::kFolder) == "folder");
  Expect(StockIconName(StockIcon::kDocument) == "document");
  Expect(StockIconName(StockIcon::kText) == "text");
  Expect(StockIconName(StockIcon::kImage) == "image");
  Expect(StockIconName(StockIcon::kPdf) == "pdf");
  Expect(StockIconName(StockIcon::kAudio) == "audio");
  Expect(StockIconName(StockIcon::kVideo) == "video");
  Expect(StockIconName(StockIcon::kArchive) == "archive");
  Expect(StockIconName(StockIcon::kTrash) == "trash");
}

// Covers: toolkit-showcase R27: the five icons the sidebar and the select use
// name their files in the theme.
void TestTheSidebarIconsNameTheirFiles() {
  Expect(StockIconName(StockIcon::kSidebar) == "sidebar");
  Expect(StockIconName(StockIcon::kMenu) == "menu");
  Expect(StockIconName(StockIcon::kSearch) == "search");
  Expect(StockIconName(StockIcon::kChevronRight) == "chevron-right");
  Expect(StockIconName(StockIcon::kChevronDown) == "chevron-down");
}

// Covers: file-libraries R31: a stock icon is both rasters of its file in the
// theme's folder, at the sizes its size says.
void TestAStockIconIsBothRastersOfTheThemesFile() {
  FakeIconFiles files;
  files.AddThemeIcon("/theme", "folder", 16);
  IconCache cache;

  const auto icon = cache.LoadStock(files, StockIcon::kFolder, 16);

  Expect(icon.has_value());
  if (icon) {
    Expect((*icon)->size == 16);
    Expect((*icon)->rasters.at(0).size() == Square(16));
    Expect((*icon)->rasters.at(1).size() == Square(32));
  }
  Expect((files.reads == std::vector<std::string>{"/theme/folder-1x.pam",
                                                  "/theme/folder-2x.pam"}));
}

// Covers: file-libraries R31, R32: a theme that lacks either raster of a stock
// icon gives the default theme's, and the icon the theme has is its own.
void TestAThemeThatLacksAStockIconFallsBackToTheDefaultTheme() {
  FakeIconFiles files;
  files.AddThemeIcon("/default-theme", "folder", 16, 0xFF00FF00U);
  files.AddThemeIcon("/theme", "text", 16, 0xFF0000FFU);
  files.files["/theme/pdf-1x.pam"] = PamBytes(16, 16);
  files.AddThemeIcon("/default-theme", "pdf", 16, 0xFF00FF00U);
  IconCache cache;

  const auto lacking = cache.LoadStock(files, StockIcon::kFolder, 16);
  const auto half = cache.LoadStock(files, StockIcon::kPdf, 16);
  const auto own = cache.LoadStock(files, StockIcon::kText, 16);

  Expect(lacking.has_value() && half.has_value() && own.has_value());
  if (lacking && half && own) {
    Expect((*lacking)->rasters.at(0).front() == 0xFF00FF00U);
    Expect((*half)->rasters.at(0).front() == 0xFF00FF00U);
    Expect((*own)->rasters.at(0).front() == 0xFF0000FFU);
  }
}

// Covers: file-libraries R31, R32: with the theme the default theme, a file
// it lacks is read once, not twice.
void TestTheDefaultThemeIsNotReadTwiceWhenItIsTheTheme() {
  FakeIconFiles files;
  files.theme = files.default_theme;
  IconCache cache;

  const auto icon = cache.LoadStock(files, StockIcon::kFolder, 16);

  Expect(!icon.has_value() && icon.error() == Error::kIconUnreadable);
  Expect(files.reads.size() == 1);
}

// Covers: file-libraries R31: with neither theme holding the icon, or a size
// outside 1 to 48, the icon is unreadable and nothing is kept; one found is
// read once, whichever theme it came from.
void TestAStockIconThatNeitherThemeHasIsUnreadableAndOneFoundIsKept() {
  FakeIconFiles files;
  files.AddThemeIcon("/default-theme", "trash", 16);
  IconCache cache;
  const auto unreadable = [&](StockIcon icon, int size) {
    const auto loaded = cache.LoadStock(files, icon, size);
    return !loaded.has_value() && loaded.error() == Error::kIconUnreadable;
  };

  Expect(unreadable(StockIcon::kFolder, 16));
  Expect(unreadable(StockIcon::kTrash, 0));
  Expect(unreadable(StockIcon::kTrash, 49));
  Expect(unreadable(StockIcon::kTrash, 15));
  files.reads.clear();
  Expect(cache.LoadStock(files, StockIcon::kTrash, 16).has_value());
  files.reads.clear();
  Expect(cache.LoadStock(files, StockIcon::kTrash, 16).has_value());
  Expect((files.reads == std::vector<std::string>{"/theme/trash-1x.pam"}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAPamIsReadIntoStraightPixels();
  TestAnyOtherHeaderSizeOrLengthIsUnreadable();
  TestPixelsArePremultipliedByTheirAlpha();
  TestTheRasterForAScaleIsOneXAtOneAndTwoXAbove();
  TestAnIconIsBothRastersAtItsSize();
  TestAnIconThatCannotBeReadIsUnreadableAndNotKept();
  TestAnIconIsReadOnceByItsFolderNameAndSize();
  TestTheLeastRecentlyUsedIconIsDroppedPast64();
  TestEachStockIconNamesItsFile();
  TestTheSidebarIconsNameTheirFiles();
  TestAStockIconIsBothRastersOfTheThemesFile();
  TestAThemeThatLacksAStockIconFallsBackToTheDefaultTheme();
  TestTheDefaultThemeIsNotReadTwiceWhenItIsTheTheme();
  TestAStockIconThatNeitherThemeHasIsUnreadableAndOneFoundIsKept();
  return check_status();
}
