// Covers: image-editor R36, R37, R38, Q2
//
// The PNG codec over every color type and bit depth, interlaced files, tRNS,
// the size limit, truncated and corrupt files and failing allocations.
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "png/editor_png.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "tests/png/codec_rig.h"
#include "tests/png/png_files.h"

// The sizes and samples are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::imageeditor::testing::Append;
using solibre::imageeditor::testing::Bytes;
using solibre::imageeditor::testing::Channels;
using solibre::imageeditor::testing::Chunk;
using solibre::imageeditor::testing::Decode;
using solibre::imageeditor::testing::IhdrData;
using solibre::imageeditor::testing::kSignature;
using solibre::imageeditor::testing::MakePng;
using solibre::imageeditor::testing::Memory;
using solibre::imageeditor::testing::Picture;
using solibre::imageeditor::testing::PngSpec;
using solibre::imageeditor::testing::Stored;
using solibre::testing::Expect;

constexpr std::uint32_t kLimit = 4096;

std::uint32_t Px(unsigned r, unsigned g, unsigned b, unsigned a) {
  return (r << 24) | (g << 16) | (b << 8) | a;
}

// Decodes `spec`'s file and gives its picture, which is expected to open.
Picture Open(const PngSpec &spec) {
  Memory memory;
  Picture picture;
  const auto status = Decode(MakePng(spec), kLimit, memory, picture);
  Expect(status == EDITOR_PNG_OK);
  Expect(memory.live == 0);
  return picture;
}

Bytes Head(const PngSpec &spec) {
  Bytes file(kSignature.begin(), kSignature.end());
  Append(file, Chunk("IHDR", IhdrData(spec)));
  return file;
}

void TestRgbaOf8BitsOpensAsStored() {
  PngSpec s;
  s.width = 2;
  s.height = 2;
  s.samples = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 255, 254, 253, 0};
  const Picture p = Open(s);
  Expect(p.width == 2 && p.height == 2);
  Expect(p.At(0, 0) == Px(1, 2, 3, 4) && p.At(1, 0) == Px(5, 6, 7, 8));
  Expect(p.At(0, 1) == Px(9, 10, 11, 12) && p.At(1, 1) == Px(255, 254, 253, 0));
}

void TestRgbWithoutAlphaOpensOpaque() {
  PngSpec s;
  s.width = 2;
  s.height = 1;
  s.color_type = 2;
  s.samples = {10, 20, 30, 40, 50, 60};
  const Picture p = Open(s);
  Expect(p.At(0, 0) == Px(10, 20, 30, 255) && p.At(1, 0) == Px(40, 50, 60, 255));
}

void TestGrayAndGrayAlphaOpenAsEqualChannels() {
  PngSpec s;
  s.width = 2;
  s.height = 1;
  s.color_type = 0;
  s.samples = {7, 200};
  Picture p = Open(s);
  Expect(p.At(0, 0) == Px(7, 7, 7, 255) && p.At(1, 0) == Px(200, 200, 200, 255));
  s.color_type = 4;
  s.samples = {7, 100, 200, 0};
  p = Open(s);
  Expect(p.At(0, 0) == Px(7, 7, 7, 100) && p.At(1, 0) == Px(200, 200, 200, 0));
}

void TestLowBitGrayScalesToEightBits() {
  for (const int depth : {1, 2, 4}) {
    const std::uint32_t top = (1U << depth) - 1;
    PngSpec s;
    s.width = top + 1;
    s.height = 1;
    s.depth = depth;
    s.color_type = 0;
    for (std::uint32_t v = 0; v <= top; ++v) {
      s.samples.push_back(v);
    }
    const Picture p = Open(s);
    for (std::uint32_t v = 0; v <= top; ++v) {
      const auto want = static_cast<unsigned>(std::lround(v * 255.0 / top));
      Expect(p.At(v, 0) == Px(want, want, want, 255));
    }
  }
}

void TestSixteenBitSamplesScaleAsRoundVTimes255Over65535() {
  PngSpec s;
  s.width = 256;
  s.height = 256;
  s.depth = 16;
  s.color_type = 0;
  for (std::uint32_t v = 0; v < 65536; ++v) {
    s.samples.push_back(v);
  }
  const Picture p = Open(s);
  int wrong = 0;
  for (std::uint32_t v = 0; v < 65536; ++v) {
    const auto want = static_cast<unsigned>(std::lround(v * 255.0 / 65535.0));
    wrong += p.At(v % 256, v / 256) == Px(want, want, want, 255) ? 0 : 1;
  }
  Expect(wrong == 0);
}

void TestSixteenBitRgbAndRgbaOpen() {
  PngSpec s;
  s.width = 1;
  s.height = 1;
  s.depth = 16;
  s.color_type = 6;
  s.samples = {65535, 0, 32768, 257};
  Picture p = Open(s);
  Expect(p.At(0, 0) == Px(255, 0, 128, 1));
  s.color_type = 2;
  s.samples = {65535, 0, 257};
  p = Open(s);
  Expect(p.At(0, 0) == Px(255, 0, 1, 255));
  s.color_type = 4;
  s.samples = {257 * 40, 257 * 90};
  p = Open(s);
  Expect(p.At(0, 0) == Px(40, 40, 40, 90));
}

void TestPaletteOpensByItsEntriesAtEveryDepthWithTrns() {
  for (const int depth : {1, 2, 4, 8}) {
    PngSpec s;
    s.depth = depth;
    s.color_type = 3;
    const std::uint32_t count = std::min<std::uint32_t>(1U << depth, 4);
    s.width = count;
    s.height = 1;
    for (std::uint32_t i = 0; i < count; ++i) {
      s.palette.push_back(static_cast<std::uint8_t>(10 * (i + 1)));
      s.palette.push_back(static_cast<std::uint8_t>(20 * (i + 1)));
      s.palette.push_back(static_cast<std::uint8_t>(30 * (i + 1)));
      s.samples.push_back(i);
    }
    s.trns = {0, 128};
    const Picture p = Open(s);
    Expect(p.At(0, 0) == Px(10, 20, 30, 0));
    Expect(p.At(1, 0) == Px(20, 40, 60, 128));
    if (count > 2) {
      Expect(p.At(2, 0) == Px(30, 60, 90, 255));
    }
  }
}

void TestTheOneKeyOfGrayOrRgbIsTransparent() {
  PngSpec s;
  s.width = 2;
  s.height = 1;
  s.color_type = 0;
  s.samples = {9, 50};
  s.trns = {0, 9};
  Picture p = Open(s);
  Expect(p.At(0, 0) == Px(9, 9, 9, 0) && p.At(1, 0) == Px(50, 50, 50, 255));
  s.color_type = 2;
  s.samples = {1, 2, 3, 1, 2, 4};
  s.trns = {0, 1, 0, 2, 0, 3};
  p = Open(s);
  Expect(p.At(0, 0) == Px(1, 2, 3, 0) && p.At(1, 0) == Px(1, 2, 4, 255));
  s.depth = 16;
  s.samples = {257, 514, 771, 257, 514, 772};
  s.trns = {1, 1, 2, 2, 3, 3};
  p = Open(s);
  Expect(p.At(0, 0) == Px(1, 2, 3, 0) && p.At(1, 0) == Px(1, 2, 3, 255));
}

void TestInterlacedFilesOpenAsTheSamePixels() {
  for (const auto &[w, h, color, depth] :
       {std::array<int, 4>{13, 11, 6, 8}, std::array<int, 4>{9, 9, 3, 4},
        std::array<int, 4>{1, 1, 6, 8}, std::array<int, 4>{5, 3, 0, 16},
        std::array<int, 4>{2, 17, 2, 8}}) {
    PngSpec flat;
    flat.width = static_cast<std::uint32_t>(w);
    flat.height = static_cast<std::uint32_t>(h);
    flat.color_type = color;
    flat.depth = depth;
    if (color == 3) {
      for (int i = 0; i < 16; ++i) {
        flat.palette.insert(flat.palette.end(),
                            {static_cast<std::uint8_t>(i * 16),
                             static_cast<std::uint8_t>(255 - i * 16),
                             static_cast<std::uint8_t>(i)});
      }
    }
    const auto channels = static_cast<std::uint32_t>(Channels(color));
    const std::uint32_t top = (1U << depth) - 1;
    const std::uint32_t range = color == 3 ? 16 : top + 1;
    for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(w * h) * channels; ++i) {
      flat.samples.push_back((i * 37 + 5) % range);
    }
    PngSpec woven = flat;
    woven.interlaced = true;
    const Picture a = Open(flat);
    const Picture b = Open(woven);
    Expect(a.rgba == b.rgba);
    Expect(!a.rgba.empty());
  }
}

void TestAFileThatIsNotAPngIsRefused() {
  Memory memory;
  Picture p;
  Expect(Decode({}, kLimit, memory, p) == EDITOR_PNG_NOT_PNG);
  Expect(Decode({0x89, 'P', 'N'}, kLimit, memory, p) == EDITOR_PNG_NOT_PNG);
  Expect(Decode({0xff, 0xd8, 0xff, 0xe0, 0, 16, 'J', 'F', 'I', 'F'}, kLimit,
                memory, p) == EDITOR_PNG_NOT_PNG);
  PngSpec one;
  one.samples = {1, 2, 3, 4};
  Bytes wrong = MakePng(one);
  wrong[1] = 'p';
  Expect(Decode(wrong, kLimit, memory, p) == EDITOR_PNG_NOT_PNG);
  Expect(p.sizes == 0 && memory.live == 0);
}

void TestASideOverTheLimitIsTooLargeWithNoPixelDecoded() {
  for (const auto &[w, h] :
       {std::pair<std::uint32_t, std::uint32_t>{4097, 1},
        {1, 4097},
        {100000, 100000},
        {0x7fffffff, 1},
        {0xffffffffU, 1}}) {
    PngSpec s;
    s.width = w;
    s.height = h;
    Memory memory;
    Picture p;
    Expect(Decode(Head(s), kLimit, memory, p) == EDITOR_PNG_TOO_LARGE);
    Expect(p.sizes == 0);
    Expect(memory.live == 0);
  }
  PngSpec ok;
  ok.width = 4096;
  ok.height = 1;
  ok.samples.assign(4096 * 4, 7);
  Expect(Open(ok).width == 4096);
}

void TestEveryTruncationIsDamaged() {
  PngSpec s;
  s.width = 20;
  s.height = 20;
  s.samples.assign(20 * 20 * 4, 77);
  const Bytes whole = MakePng(s);
  for (std::size_t n = 8; n < whole.size(); ++n) {
    Memory memory;
    Picture p;
    const Bytes cut(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(n));
    const auto status = Decode(cut, kLimit, memory, p);
    Expect(status == EDITOR_PNG_DAMAGED, "a truncation at " + std::to_string(n));
    Expect(memory.live == 0);
  }
}

void TestACorruptCriticalChunkIsDamaged() {
  PngSpec s;
  s.width = 4;
  s.height = 4;
  s.samples.assign(4 * 4 * 4, 77);
  const Bytes whole = MakePng(s);
  // The IHDR's CRC, and a byte inside IDAT's data.
  for (const std::size_t at :
       {std::size_t{8 + 8 + 13}, std::size_t{8 + 25 + 8 + 6}}) {
    Bytes bad = whole;
    bad[at] ^= 0x55;
    Memory memory;
    Picture p;
    Expect(Decode(bad, kLimit, memory, p) == EDITOR_PNG_DAMAGED);
    Expect(memory.live == 0);
  }
}

void TestAnUnknownCriticalChunkIsDamagedAndAnAncillaryOneIsSkipped() {
  PngSpec s;
  s.width = 1;
  s.height = 1;
  s.samples = {1, 2, 3, 4};
  Bytes tail = Chunk("IDAT", Stored({0, 1, 2, 3, 4}));
  Append(tail, Chunk("IEND", {}));
  for (const std::string &type : {"zzZz", "ZZZZ", "gAMA", "tEXt", "iCCP", "pHYs"}) {
    Bytes file = Head(s);
    Append(file, Chunk(type, {1, 2, 3, 4}));
    Append(file, tail);
    Memory memory;
    Picture p;
    const auto status = Decode(file, kLimit, memory, p);
    const bool critical = type[0] >= 'A' && type[0] <= 'Z';
    Expect(status == (critical ? EDITOR_PNG_DAMAGED : EDITOR_PNG_OK), type);
    Expect(memory.live == 0);
  }
}

void TestARefusedSizeOrMemoryIsNoMemoryAtEveryStep() {
  PngSpec s;
  s.width = 40;
  s.height = 30;
  s.interlaced = true;
  s.depth = 8;
  s.color_type = 3;
  for (int i = 0; i < 256; ++i) {
    s.palette.insert(s.palette.end(), {1, 2, 3});
  }
  s.samples.assign(40 * 30, 9);
  const Bytes file = MakePng(s);
  Picture refused;
  refused.refuse_size = true;
  Memory plenty;
  Expect(Decode(file, kLimit, plenty, refused) == EDITOR_PNG_NO_MEMORY);
  Expect(plenty.live == 0);
  bool opened = false;
  for (std::size_t budget = 0; budget < 200 && !opened; ++budget) {
    Memory memory;
    memory.budget = budget;
    Picture p;
    const auto status = Decode(file, kLimit, memory, p);
    Expect(status == EDITOR_PNG_NO_MEMORY || status == EDITOR_PNG_OK,
           "budget " + std::to_string(budget));
    Expect(memory.live == 0, "a leak at budget " + std::to_string(budget));
    opened = status == EDITOR_PNG_OK;
  }
  Expect(opened);
}

struct Source {
  std::uint32_t width;
  std::uint32_t height;
  std::vector<std::uint8_t> pixels;
};

void CopyRow(void *context, std::uint32_t y, std::uint8_t *row) {
  const auto *source = static_cast<const Source *>(context);
  std::copy_n(source->pixels.begin() +
                  static_cast<std::ptrdiff_t>(y * source->width * 4),
              source->width * 4, row);
}

std::vector<std::string> ChunkTypes(const Bytes &file) {
  std::vector<std::string> types;
  for (std::size_t at = 8; at + 8 <= file.size();) {
    const std::size_t length = (std::size_t{file[at]} << 24) |
                               (std::size_t{file[at + 1]} << 16) |
                               (std::size_t{file[at + 2]} << 8) | file[at + 3];
    types.emplace_back(file.begin() + static_cast<std::ptrdiff_t>(at + 4),
                       file.begin() + static_cast<std::ptrdiff_t>(at + 8));
    at += 12 + length;
  }
  return types;
}

void TestSaveThenOpenGivesTheSamePixelsAndOnlyThreeKindsOfChunk() {
  Source source{37, 19, {}};
  source.pixels.resize(37 * 19 * 4);
  for (std::size_t i = 0; i < source.pixels.size(); ++i) {
    source.pixels[i] = static_cast<std::uint8_t>(i * 31 + 7);
  }
  Memory memory;
  const editor_png_memory port = memory.Port();
  std::uint8_t *out = nullptr;
  std::size_t size = 0;
  const auto status = editor_png_encode(source.width, source.height, &source,
                                        CopyRow, &port, &out, &size);
  Expect(status == EDITOR_PNG_OK);
  const Bytes file(out, out + size);
  port.release(port.context, out);
  Expect(memory.live == 0);
  Expect(std::equal(kSignature.begin(), kSignature.end(), file.begin()));
  const auto types = ChunkTypes(file);
  Expect(types.front() == "IHDR" && types.back() == "IEND");
  for (const std::string &t : types) {
    Expect(t == "IHDR" || t == "IDAT" || t == "IEND");
  }
  Memory memory2;
  Picture p;
  Expect(Decode(file, kLimit, memory2, p) == EDITOR_PNG_OK);
  Expect(p.width == 37 && p.height == 19 && p.rgba == source.pixels);
  // The header says 8-bit RGBA, not interlaced.
  Expect(file[8 + 8 + 8] == 8 && file[8 + 8 + 9] == 6 && file[8 + 8 + 12] == 0);
}

void TestAFailingAllocationWhileSavingGivesNoMemoryAndLeaksNothing() {
  Source source{64, 64, std::vector<std::uint8_t>(64 * 64 * 4, 9)};
  bool wrote = false;
  for (std::size_t budget = 0; budget < 400 && !wrote; ++budget) {
    Memory memory;
    memory.budget = budget;
    const editor_png_memory port = memory.Port();
    std::uint8_t *out = nullptr;
    std::size_t size = 0;
    const auto status = editor_png_encode(64, 64, &source, CopyRow, &port, &out, &size);
    Expect(status == EDITOR_PNG_NO_MEMORY || status == EDITOR_PNG_OK,
           "budget " + std::to_string(budget));
    if (status == EDITOR_PNG_OK) {
      port.release(port.context, out);
      wrote = true;
    }
    Expect(memory.live == 0, "a leak at budget " + std::to_string(budget));
  }
  Expect(wrote);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestRgbaOf8BitsOpensAsStored();
  TestRgbWithoutAlphaOpensOpaque();
  TestGrayAndGrayAlphaOpenAsEqualChannels();
  TestLowBitGrayScalesToEightBits();
  TestSixteenBitSamplesScaleAsRoundVTimes255Over65535();
  TestSixteenBitRgbAndRgbaOpen();
  TestPaletteOpensByItsEntriesAtEveryDepthWithTrns();
  TestTheOneKeyOfGrayOrRgbIsTransparent();
  TestInterlacedFilesOpenAsTheSamePixels();
  TestAFileThatIsNotAPngIsRefused();
  TestASideOverTheLimitIsTooLargeWithNoPixelDecoded();
  TestEveryTruncationIsDamaged();
  TestACorruptCriticalChunkIsDamaged();
  TestAnUnknownCriticalChunkIsDamagedAndAnAncillaryOneIsSkipped();
  TestARefusedSizeOrMemoryIsNoMemoryAtEveryStep();
  TestSaveThenOpenGivesTheSamePixelsAndOnlyThreeKindsOfChunk();
  TestAFailingAllocationWhileSavingGivesNoMemoryAndLeaksNothing();
  return check_status();
}
