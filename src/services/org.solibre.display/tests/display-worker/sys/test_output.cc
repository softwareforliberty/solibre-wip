// Covers: scene-workers R6, R26, R28
//
// The worker's port to the system: what it maps from the core and the app,
// the fonts it opens from the descriptors it was sent, what it sends, and
// what it draws.
#include "sys/output.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "../../standard_error.h"
#include "../../text/font_files.h"
#include "core/window_buffers.h"
#include "drawing/draw_list.h"
#include "drawing/theme.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/text_check.h"
#include "scene/text_rope.h"
#include "script.h"
#include "shared/sealed.h"
#include "sys/buffers.h"
#include "sys/core_channel.h"

// The sizes and ids are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::BufferId;
using solibre::display::Buffers;
using solibre::display::CoreChannel;
using solibre::display::Output;
using solibre::display::Theme;
using solibre::display::testing::Is;
using solibre::display::testing::MakeSocketPair;
using solibre::display::testing::MemfdOf;
using solibre::display::testing::NextToApp;
using solibre::display::testing::NextToCore;
using solibre::display::testing::SocketPair;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;

// An output over a scripted app and core.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain record of the test's own ends.
struct Rig {
  SocketPair app = MakeSocketPair();
  SocketPair core = MakeSocketPair();
  CoreChannel channel;
  Buffers buffers{channel};
  Output output;

  Rig()
      : output(std::move(app.mine),
               (channel.Use(std::move(core.mine)), channel), buffers) {}
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// A memfd of either side holding `text`, sealed against writing when asked.
template <typename Memfd>
Memfd MemfdHolding(const std::string &text, bool write_sealed) {
  Memfd memfd;
  if (write_sealed) {
    auto sealed = solibre::display::SealText(text);
    Expect(sealed.has_value());
    memfd.fd = *std::move(sealed);
  } else {
    memfd.fd = MemfdOf({text.begin(), text.end()});
  }
  memfd.bytes = static_cast<decltype(memfd.bytes)>(text.size());
  return memfd;
}

// A sealed text memfd as the core sends the theme.
worker::Memfd TextOf(const std::string &text, bool write_sealed) {
  return MemfdHolding<worker::Memfd>(text, write_sealed);
}

void TestTheCoresTextIsCopiedOnlyWhenItIsSealedAgainstWrites() {
  Rig rig;
  const auto text = rig.output.MapText(TextOf("abc", true));
  Expect(text.has_value() && *text == "abc");
  const auto unsealed = rig.output.MapText(TextOf("abc", false));
  Expect(!unsealed.has_value());
}

// An app's text memfd holding `text`, sealed against writing when asked.
app::Memfd AreaTextOf(const std::string &text, bool write_sealed) {
  return MemfdHolding<app::Memfd>(text, write_sealed);
}

// Covers: text-editor R2, R10: the text is mapped where it is, never copied,
// and the memfd must be sealed against writing.
void TestAnAreasTextIsMappedInPlaceAndOnlyWhenSealedAgainstWrites() {
  Rig rig;
  const auto mapped = rig.output.MapAreaText(AreaTextOf("abc\ndef", true));
  Expect(mapped.has_value());
  if (!mapped) {
    return;
  }
  Expect(mapped->bytes == "abc\ndef");
  Expect(mapped->keeper != nullptr);
  // A mapping starts on a page, which a copy of the bytes doesn't.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto place = reinterpret_cast<std::uintptr_t>(mapped->bytes.data());
  Expect(place % 4096 == 0);
  Expect(!rig.output.MapAreaText(AreaTextOf("abc", false)).has_value());
}

// Covers: text-editor R10: an empty text has no memfd to map.
void TestAnEmptyAreaTextMapsNothing() {
  Rig rig;
  const auto mapped = rig.output.MapAreaText(app::Memfd{});
  Expect(mapped.has_value() && mapped->bytes.empty());
}

// A sealed memfd of `bytes` declared bytes of which the first three are "abc"
// and the rest a hole.
app::Memfd SparseText(std::uint64_t bytes) {
  UniqueFd fd(::memfd_create("sparse", MFD_CLOEXEC | MFD_ALLOW_SEALING));
  Expect(fd.Valid());
  Expect(::write(fd.Get(), "abc", 3) == 3);
  Expect(::ftruncate(fd.Get(), static_cast<off_t>(bytes)) == 0);
  // fcntl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  Expect(::fcntl(fd.Get(), F_ADD_SEALS,
                 F_SEAL_SEAL | F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE) ==
         0);
  app::Memfd memfd;
  memfd.fd = std::move(fd);
  memfd.bytes = bytes;
  return memfd;
}

// Covers: text-editor R2, R10, R45: a sparse memfd declaring 16 GiB is mapped
// where it is, without being copied or read.
void TestASparseTextOf16GiBIsMappedWithoutBeingRead() {
  constexpr std::uint64_t kBytes = std::uint64_t{16} << 30;
  Rig rig;
  const auto mapped = rig.output.MapAreaText(SparseText(kBytes));
  Expect(mapped.has_value());
  if (!mapped) {
    return;
  }
  Expect(mapped->bytes.size() == kBytes);
  Expect(mapped->bytes.substr(0, 3) == "abc");
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto place = reinterpret_cast<std::uintptr_t>(mapped->bytes.data());
  Expect(place % 4096 == 0);
}

// Covers: text-editor R2, R10: a sparse text's zero bytes are not text.
void TestASparseTextsZeroBytesAreNotText() {
  Rig rig;
  const auto mapped =
      rig.output.MapAreaText(SparseText(std::uint64_t{64} * 1024));
  Expect(mapped.has_value());
  if (mapped) {
    Expect(!solibre::display::scene::IsText(mapped->bytes));
  }
}

// A text of several chunks: pieces inserted one after another.
solibre::display::scene::TextRope PiecedText() {
  auto rope = solibre::display::scene::TextRope();
  for (const char *piece : {"alpha ", "beta ", "gamma ", "delta"}) {
    const auto next = rope.Replace(rope.Size(), rope.Size(), piece);
    Expect(next.has_value());
    rope = next.value_or(rope);
  }
  return rope;
}

// Covers: text-editor R9: a rope's text is sealed into a memfd the app can
// map, whole and in order.
void TestARopesTextIsSealedIntoAMemfdTheAppCanMap() {
  Rig rig;
  const auto rope = PiecedText();
  auto memfd = rig.output.SealAreaText(rope);
  Expect(memfd.has_value());
  if (!memfd) {
    return;
  }
  Expect(memfd->bytes == rope.Size());
  const auto mapped = solibre::display::MapSealed(
      memfd->fd.Get(), rope.Size(), solibre::display::Protection::kRead,
      solibre::display::kSealWrite);
  Expect(mapped.has_value());
  if (mapped) {
    const std::string_view bytes(
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        reinterpret_cast<const char *>(mapped->Data()), mapped->Size());
    Expect(bytes == "alpha beta gamma delta");
  }
}

// Covers: text-editor R9: a message that borrows its descriptor is sent with
// it, and the borrowed descriptor stays the sender's.
void TestAnAreaEditedIsSentWithItsBorrowedMemfd() {
  Rig rig;
  const auto rope = PiecedText();
  auto memfd = rig.output.SealAreaText(rope);
  Expect(memfd.has_value());
  if (!memfd) {
    return;
  }
  app::AreaEditedOut edited;
  edited.window = 1;
  edited.node = 5;
  edited.serial = 3;
  edited.start = 2;
  edited.end = 4;
  edited.text_memfd = app::BorrowedMemfd{memfd->fd.Get(), memfd->bytes};
  Expect(rig.output.ToApp(edited));
  const auto got = NextToApp(rig.app.peer.Get());
  Expect(Is<app::AreaEdited>(got));
  if (const auto *seen = got ? std::get_if<app::AreaEdited>(&*got) : nullptr) {
    Expect(seen->serial == 3U && seen->start == 2U && seen->end == 4U);
    Expect(seen->text_memfd.bytes == rope.Size());
    Expect(seen->text_memfd.fd.Valid());
  }
  // Still the sender's to close.
  Expect(::lseek(memfd->fd.Get(), 0, SEEK_END) >= 0);
}

// A memfd of the app's of a surface 3 pixels wide and 2 high, whose rows are
// 16 bytes apart, with pixel (x, y) holding 10 * y + x.
app::Memfd SurfaceOf(std::uint32_t bytes) {
  auto sealed = solibre::display::MakeSealed(32);
  Expect(sealed.has_value());
  app::Memfd memfd;
  if (!sealed) {
    return memfd;
  }
  const std::span<std::byte> view(sealed->mapping.Data(),
                                  sealed->mapping.Size());
  for (std::uint32_t y = 0; y < 2; ++y) {
    for (std::uint32_t x = 0; x < 3; ++x) {
      view[(y * 16) + (x * 4)] = static_cast<std::byte>((10 * y) + x);
    }
  }
  memfd.fd = std::move(sealed->fd);
  memfd.bytes = bytes;
  return memfd;
}

void TestASurfacesRowsAreCopiedWithoutTheirPadding() {
  Rig rig;
  const auto pixels = rig.output.MapPixels(SurfaceOf(32), 3, 2, 16);
  Expect(pixels.has_value());
  if (!pixels) {
    return;
  }
  const std::vector<std::uint32_t> wanted{0, 1, 2, 10, 11, 12};
  Expect(**pixels == wanted);
}

void TestASurfaceThatIsTooSmallOrIsNoSurfaceIsAProblem() {
  Rig rig;
  const auto fewer = rig.output.MapPixels(SurfaceOf(20), 3, 2, 16);
  Expect(!fewer.has_value());
  Expect(!rig.output.MapPixels(SurfaceOf(32), 0, 2, 16).has_value());
  Expect(!rig.output.MapPixels(SurfaceOf(32), 3, 0, 16).has_value());
  Expect(!rig.output.MapPixels(SurfaceOf(32), 3, 2, 8).has_value());
  // A memfd shorter than it says is the sealed memory's problem, even when it
  // holds the rows the size needs.
  Expect(!rig.output.MapPixels(SurfaceOf(4096), 3, 3, 16).has_value());
  Expect(!rig.output.MapPixels(SurfaceOf(40), 3, 2, 16).has_value());
}

void TestASurfaceAsSmallAsItsSizeSaysIsTaken() {
  Rig rig;
  // One pixel; rows with no padding; memory that holds just the last row's
  // pixels (the 28 bytes of the rows 16 apart, the last row 12 long).
  const auto one = rig.output.MapPixels(SurfaceOf(32), 1, 1, 4);
  Expect(one.has_value() && (**one == std::vector<std::uint32_t>{0}));
  const auto tight = rig.output.MapPixels(SurfaceOf(32), 3, 2, 12);
  Expect(tight.has_value() && (**tight).size() == 6);
  const auto exact = rig.output.MapPixels(SurfaceOf(28), 3, 2, 16);
  Expect(exact.has_value());
  Expect(!rig.output.MapPixels(SurfaceOf(27), 3, 2, 16).has_value());
}

// A memfd holding each font file of the theme, in the order of `FontFiles`.
std::vector<UniqueFd> FontsOf(const Theme &theme) {
  std::vector<UniqueFd> fonts;
  for (const auto &ref : solibre::display::FontFiles(theme)) {
    fonts.push_back(MemfdOf(solibre::display::testing::ReadVendored(ref)));
  }
  return fonts;
}

void TestAThemeOpensItsFontsFromTheDescriptorsAndShapesText() {
  Rig rig;
  const Theme theme = solibre::display::testing::ShippedTheme();
  Expect(rig.output.UseTheme(theme, 1.0, FontsOf(theme)).has_value());
  Expect(!rig.output.Shaper().Shape(0, "Hi").glyphs.empty());
}

// Covers: file-tracking R44: the app is sent the theme's text in a memfd and a
// descriptor for each font file the theme was opened from.
void TestAThemeIsSentToTheAppWithItsFontDescriptors() {
  Rig rig;
  const Theme theme = solibre::display::testing::ShippedTheme();
  std::vector<UniqueFd> fonts = FontsOf(theme);
  const std::size_t count = fonts.size();
  Expect(rig.output.UseTheme(theme, 1.0, std::move(fonts)).has_value());
  Expect(rig.output.SendTheme("theme", app::ThemeVariant::kDark));
  const auto first = NextToApp(rig.app.peer.Get());
  Expect(Is<app::TextTheme>(first));
  if (const auto *seen =
          first ? std::get_if<app::TextTheme>(&*first) : nullptr) {
    Expect(seen->text.bytes == 5U && seen->text.fd.Valid());
    Expect(seen->variant == app::ThemeVariant::kDark);
    Expect(seen->fonts == count);
  }
  for (std::size_t file = 0; file < count; ++file) {
    const auto next = NextToApp(rig.app.peer.Get());
    Expect(Is<app::TextFont>(next));
    if (const auto *font =
            next ? std::get_if<app::TextFont>(&*next) : nullptr) {
      Expect(font->font.Valid());
    }
  }
}

void TestNoThemeIsSentBeforeOneIsOpened() {
  Rig rig;
  Expect(!rig.output.SendTheme("theme", app::ThemeVariant::kLight));
}

void TestAFontThatIsNoFontIsAProblemNamingIt() {
  Rig rig;
  const Theme theme = solibre::display::testing::ShippedTheme();
  std::vector<UniqueFd> fonts;
  for (std::size_t i = 0; i < solibre::display::FontFiles(theme).size(); ++i) {
    fonts.push_back(MemfdOf({1, 2, 3}));
  }
  const auto used = rig.output.UseTheme(theme, 1.0, std::move(fonts));
  Expect(!used.has_value());
  Expect(!used.has_value() && used.error().starts_with("font "));
}

void TestWithNoThemeTheShaperGivesNothing() {
  Rig rig;
  Expect(rig.output.Shaper().Shape(0, "Hi").glyphs.empty());
}

// Covers: toolkit-demo R34, R48: `ToApp` says whether the connection took the
// message, and a full one is `EAGAIN`, not waited for.
void TestMessagesGoToTheCoreAndTheAppAndAFullAppIsNotTaken() {
  Rig rig;
  Expect(rig.output.ToCore(worker::Hello{10, 10}) == true);
  Expect(Is<worker::Hello>(NextToCore(rig.core.peer.Get())));
  Expect(rig.output.ToApp(app::Close{4}));
  Expect(Is<app::Close>(NextToApp(rig.app.peer.Get())));
  // The app never reads: its queue fills, and the sends after that are not
  // taken, not waited for (R6).
  bool taken = true;
  for (int i = 0; i < 2000 && taken; ++i) {
    taken = rig.output.ToApp(app::Close{4});
  }
  Expect(!taken);
  Expect(!rig.output.ToApp(app::Ping{1}));
  Expect(rig.output.ExitStatus() == std::nullopt);
}

// Covers: toolkit-demo R8: the worker's clock is monotonic microseconds.
void TestTheClockNeverGoesBack() {
  Rig rig;
  const std::int64_t first = rig.output.Now();
  const std::int64_t second = rig.output.Now();
  Expect(first > 0);
  Expect(second >= first);
}

void TestABufferThatCannotBeMadeSaysSoOnTheKernelLog() {
  Rig rig;
  std::expected<BufferId, int> made;
  const std::string line =
      solibre::display::testing::WrittenToStandardError([&] {
        // Too large to map: the address space has no room for it.
        made = rig.output.MakeBuffer(1 << 30, 1 << 30);
      });
  Expect(!made.has_value());
  Expect(line.starts_with("display-worker: make a buffer: "));
}

void TestAMessageToAnAppThatIsGoneIsDroppedAndItsDescriptorClosed() {
  Rig rig;
  Expect(rig.output.AppFd() >= 0);
  rig.output.DropApp();
  Expect(rig.output.AppFd() == -1);
  // Nothing to wait for: the message is taken, and goes nowhere.
  Expect(rig.output.ToApp(app::Close{4}));
  // The app's end sees the connection closed, with nothing sent.
  char byte = 0;
  Expect(::recv(rig.app.peer.Get(), &byte, 1, MSG_DONTWAIT) == 0);
}

void TestABufferIsMadeSentAndDrawnIntoOnlyWhileItIsHeld() {
  Rig rig;
  const auto id = rig.output.MakeBuffer(16, 8);
  Expect(id.has_value());
  if (!id) {
    return;
  }
  rig.output.SendBuffer(*id, 2);
  Expect(Is<worker::Buffer>(NextToCore(rig.core.peer.Get())));
  const solibre::display::DrawList list;
  rig.output.Draw(*id, list, solibre::display::Region{});
  rig.output.DropBuffer(*id);
  // A drop is final: drawing into it does nothing.
  rig.output.Draw(*id, list, solibre::display::Region{});
  rig.output.Exit(2);
  Expect(rig.output.ExitStatus() == 2);
}

// Covers: desktop R22: a menu message to a full core channel is not taken
// and not waited for, and every other message is taken.
void TestAMenuMessageToAFullCoreChannelIsNotTaken() {
  Rig rig;
  Expect(rig.output.ToCore(worker::MenusBegin{}) == true);
  Expect(Is<worker::MenusBegin>(NextToCore(rig.core.peer.Get())));
  // The core never reads: its queue fills.
  bool taken = true;
  for (int i = 0; i < 2000 && taken; ++i) {
    taken = rig.output.ToCore(worker::MenusEnd{false, 0}) == true;
  }
  Expect(!taken);
  Expect(rig.output.ToCore(worker::MenusBegin{}) == false);
}

// Covers: debug-popup-kills-worker R6: a message the encoder refuses is
// written to standard error with the encoder's problem, and sends nothing.
void TestAMessageTheEncoderRefusesIsWrittenAndNotSent() {
  Rig rig;
  worker::Window window;
  window.window = 5;
  window.width = 100;
  window.height = 80;
  window.min_width = 0;
  window.min_height = 0;
  std::expected<bool, std::string> sent = true;
  const std::string written = solibre::display::testing::WrittenToStandardError(
      [&] { sent = rig.output.ToCore(window); });
  Expect(written ==
         "display-worker: cannot send window: min-width out of range\n");
  Expect(!sent.has_value());
  // Nothing was sent: the next message the core reads is the one after.
  Expect(rig.output.ToCore(worker::Hello{10, 10}) == true);
  Expect(Is<worker::Hello>(NextToCore(rig.core.peer.Get())));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheCoresTextIsCopiedOnlyWhenItIsSealedAgainstWrites();
  TestAnAreasTextIsMappedInPlaceAndOnlyWhenSealedAgainstWrites();
  TestARopesTextIsSealedIntoAMemfdTheAppCanMap();
  TestAnAreaEditedIsSentWithItsBorrowedMemfd();
  TestAnEmptyAreaTextMapsNothing();
  TestASparseTextOf16GiBIsMappedWithoutBeingRead();
  TestASparseTextsZeroBytesAreNotText();
  TestASurfacesRowsAreCopiedWithoutTheirPadding();
  TestASurfaceThatIsTooSmallOrIsNoSurfaceIsAProblem();
  TestASurfaceAsSmallAsItsSizeSaysIsTaken();
  TestAThemeOpensItsFontsFromTheDescriptorsAndShapesText();
  TestAThemeIsSentToTheAppWithItsFontDescriptors();
  TestNoThemeIsSentBeforeOneIsOpened();
  TestAFontThatIsNoFontIsAProblemNamingIt();
  TestWithNoThemeTheShaperGivesNothing();
  TestMessagesGoToTheCoreAndTheAppAndAFullAppIsNotTaken();
  TestAMenuMessageToAFullCoreChannelIsNotTaken();
  TestAMessageTheEncoderRefusesIsWrittenAndNotSent();
  TestAMessageToAnAppThatIsGoneIsDroppedAndItsDescriptorClosed();
  TestTheClockNeverGoesBack();
  TestABufferThatCannotBeMadeSaysSoOnTheKernelLog();
  TestABufferIsMadeSentAndDrawnIntoOnlyWhileItIsHeld();
  return check_status();
}
