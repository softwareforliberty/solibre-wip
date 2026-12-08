// Covers: text-editor R2, R10
//
// The check that bytes are a text (valid UTF-8, no NUL), by every path the
// machine can run: the scalar one, the lookup validator over plain C++, and the
// vector ones, against a reference decoder, on random bytes, with a bad byte at
// every offset of a block, with sequences across every block edge, and with
// every short combination of the bytes that matter.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "scene/text_check.h"

// The bytes below are test data.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace scene = solibre::display::scene;
using scene::IsText;
using scene::TextCheckPath;
using scene::TextCheckRuns;
using solibre::testing::Expect;

constexpr std::size_t kBlock = 16;

/// The standard's table of well-formed UTF-8 byte sequences, read as it is
/// printed, with a NUL refused.
class Reference {
 public:
  explicit Reference(std::string_view bytes) : bytes_(bytes) {}

  [[nodiscard]] bool Holds() {
    while (at_ < bytes_.size()) {
      if (!Sequence()) {
        return false;
      }
    }
    return true;
  }

 private:
  [[nodiscard]] std::uint8_t At(std::size_t index) const {
    return index < bytes_.size() ? static_cast<std::uint8_t>(bytes_[index]) : 0;
  }
  [[nodiscard]] bool In(std::size_t index, int low, int high) const {
    return index < bytes_.size() && At(index) >= low && At(index) <= high;
  }
  [[nodiscard]] bool Continues(std::size_t from, std::size_t count) const {
    for (std::size_t i = 0; i < count; ++i) {
      if (!In(from + i, 0x80, 0xBF)) {
        return false;
      }
    }
    return true;
  }
  /// Takes one well-formed sequence, or gives false.
  bool Sequence() {
    const std::uint8_t lead = At(at_);
    std::size_t length = 0;
    bool good = false;
    if (lead >= 0x01 && lead <= 0x7F) {
      length = 1;
      good = true;
    } else if (lead >= 0xC2 && lead <= 0xDF) {
      length = 2;
      good = Continues(at_ + 1, 1);
    } else if (lead == 0xE0) {
      length = 3;
      good = In(at_ + 1, 0xA0, 0xBF) && Continues(at_ + 2, 1);
    } else if ((lead >= 0xE1 && lead <= 0xEC) || lead == 0xEE || lead == 0xEF) {
      length = 3;
      good = Continues(at_ + 1, 2);
    } else if (lead == 0xED) {
      length = 3;
      good = In(at_ + 1, 0x80, 0x9F) && Continues(at_ + 2, 1);
    } else if (lead == 0xF0) {
      length = 4;
      good = In(at_ + 1, 0x90, 0xBF) && Continues(at_ + 2, 2);
    } else if (lead >= 0xF1 && lead <= 0xF3) {
      length = 4;
      good = Continues(at_ + 1, 3);
    } else if (lead == 0xF4) {
      length = 4;
      good = In(at_ + 1, 0x80, 0x8F) && Continues(at_ + 2, 2);
    }
    at_ += length;
    return good;
  }

  std::string_view bytes_;
  std::size_t at_ = 0;
};

bool Expected(std::string_view bytes) { return Reference(bytes).Holds(); }

const std::vector<TextCheckPath> &Paths() {
  static const std::vector<TextCheckPath> kPaths = [] {
    std::vector<TextCheckPath> paths;
    for (const TextCheckPath path :
         {TextCheckPath::kScalar, TextCheckPath::kPlainLookup,
          TextCheckPath::kNeon, TextCheckPath::kSsse3}) {
      if (TextCheckRuns(path)) {
        paths.push_back(path);
      }
    }
    return paths;
  }();
  return kPaths;
}

/// Checks that every path, and the default, agree with the reference on the
/// bytes; the bytes are named in a failure.
void ExpectAllAgree(const std::string &bytes) {
  const bool expected = Expected(bytes);
  for (const TextCheckPath path : Paths()) {
    if (IsText(bytes, path) != expected) {
      std::string what =
          "path " + std::to_string(static_cast<int>(path)) + " is wrong for:";
      for (const char byte : bytes) {
        what += " " + std::to_string(static_cast<std::uint8_t>(byte));
      }
      Expect(false, what);
      return;
    }
  }
  Expect(IsText(bytes) == expected);
}

/// A deterministic source of numbers.
class Numbers {
 public:
  explicit Numbers(std::uint64_t seed) : state_(seed) {}
  std::size_t Below(std::size_t limit) {
    state_ ^= state_ << 13U;
    state_ ^= state_ >> 7U;
    state_ ^= state_ << 17U;
    return static_cast<std::size_t>(state_ % limit);
  }

 private:
  std::uint64_t state_;
};

/// One code point as UTF-8.
std::string Encoded(std::uint32_t code) {
  std::string out;
  if (code < 0x80) {
    out += static_cast<char>(code);
  } else if (code < 0x800) {
    out += static_cast<char>(0xC0U | (code >> 6U));
    out += static_cast<char>(0x80U | (code & 0x3FU));
  } else if (code < 0x10000) {
    out += static_cast<char>(0xE0U | (code >> 12U));
    out += static_cast<char>(0x80U | ((code >> 6U) & 0x3FU));
    out += static_cast<char>(0x80U | (code & 0x3FU));
  } else {
    out += static_cast<char>(0xF0U | (code >> 18U));
    out += static_cast<char>(0x80U | ((code >> 12U) & 0x3FU));
    out += static_cast<char>(0x80U | ((code >> 6U) & 0x3FU));
    out += static_cast<char>(0x80U | (code & 0x3FU));
  }
  return out;
}

/// A valid text of `count` random code points.
std::string RandomText(Numbers &source, std::size_t count) {
  static const std::array<std::uint32_t, 5> kLimits = {0x7F, 0x7FF, 0xD7FF,
                                                       0xFFFF, 0x10FFFF};
  std::string text;
  for (std::size_t i = 0; i < count; ++i) {
    std::uint32_t code = 0;
    while (code == 0 || (code >= 0xD800 && code <= 0xDFFF)) {
      code = static_cast<std::uint32_t>(
          source.Below(kLimits.at(source.Below(5)) + std::size_t{1}));
    }
    text += Encoded(code);
  }
  return text;
}

void TestTheReferenceAcceptsWhatTheStandardSaysAndNothingElse() {
  Expect(Expected(""));
  Expect(Expected("abc\n"));
  Expect(Expected("\xC3\xA9"));
  Expect(Expected("\xE0\xA0\x80"));
  Expect(Expected("\xED\x9F\xBF"));
  Expect(Expected("\xF0\x90\x80\x80"));
  Expect(Expected("\xF4\x8F\xBF\xBF"));
  for (const std::string &bad : std::vector<std::string>{
           std::string(1, '\0'), std::string("\x80"), std::string("\xC0\x80"),
           std::string("\xC1\xBF"), std::string("\xE0\x80\x80"),
           std::string("\xED\xA0\x80"), std::string("\xF0\x80\x80\x80"),
           std::string("\xF4\x90\x80\x80"), std::string("\xF5\x80\x80\x80"),
           std::string("\xFF"), std::string("\xC3"), std::string("\xE2\x82"),
           std::string("a\0b", 3)}) {
    Expect(!Expected(bad));
  }
}

void TestEveryPathAgreesOnTheKnownCases() {
  const std::vector<std::string> cases = {
      "",
      "a",
      "plain ascii, a little longer than one block of sixteen bytes\n",
      "h\xC3\xA9llo w\xC3\xB6rld \xE6\x97\xA5\xE6\x9C\xAC \xF0\x9F\x98\x80",
      std::string("with a nul\0inside", 17),
      "\xC3",
      "\xE2\x82",
      "\xF0\x9F\x98",
      "aaaaaaaaaaaaaaa\xC3",
      "aaaaaaaaaaaaaaaa\xC3",
      "\x80",
      "\xC0\xAF",
      "\xED\xA0\x80",
      "\xF4\x90\x80\x80",
  };
  for (const std::string &bytes : cases) {
    ExpectAllAgree(bytes);
  }
}

void TestEveryPathAgreesOnRandomValidText() {
  Numbers source(11);
  for (std::size_t round = 0; round < 400; ++round) {
    const std::string text = RandomText(source, source.Below(70));
    Expect(Expected(text));
    ExpectAllAgree(text);
  }
}

void TestEveryPathAgreesOnRandomBytes() {
  Numbers source(12);
  for (std::size_t round = 0; round < 6000; ++round) {
    std::string bytes(source.Below(100), 'a');
    const std::size_t spread = round % 3 == 0 ? 256 : 4;
    for (char &byte : bytes) {
      // The bytes that matter, more often than a uniform draw gives them.
      static const std::array<std::uint8_t, 15> kLikely = {
          0x00, 0x7F, 0x80, 0xBF, 0xC0, 0xC2, 0xDF, 0xE0,
          0xED, 0xEF, 0xF0, 0xF4, 0xF5, 0xFF, 0x61};
      byte = static_cast<char>(spread == 256 ? source.Below(256)
                                             : kLikely.at(source.Below(15)));
    }
    ExpectAllAgree(bytes);
  }
}

void TestABadByteAtEveryOffsetOfABlockIsFound() {
  Numbers source(13);
  const std::string text = RandomText(source, 40);
  for (std::size_t length = 1; length <= text.size() && length <= 80;
       ++length) {
    for (std::size_t offset = 0; offset < length; ++offset) {
      for (const int bad : {0x00, 0x80, 0xBF, 0xC0, 0xC1, 0xF5, 0xFF}) {
        std::string broken = text.substr(0, length);
        broken[offset] = static_cast<char>(bad);
        ExpectAllAgree(broken);
      }
    }
  }
}

void TestATextCutAtEveryLengthIsFoundIncompleteOrWhole() {
  Numbers source(14);
  for (int round = 0; round < 20; ++round) {
    const std::string text = RandomText(source, 30);
    for (std::size_t length = 0; length <= text.size(); ++length) {
      ExpectAllAgree(text.substr(0, length));
    }
  }
}

void TestASequenceAcrossEveryBlockEdgeIsCheckedWhole() {
  const std::vector<std::string> sequences = {
      "\xC3\xA9",         "\xE2\x82\xAC",
      "\xF0\x9F\x98\x80", "\xC0\x80",
      "\xE0\x80\x80",     "\xED\xA0\x80",
      "\xF0\x80\x80\x80", "\xF4\x90\x80\x80",
      "\xF5\x80\x80\x80", "\xC3",
      "\xE2\x82",         "\xF0\x9F\x98",
      "\x80\x80",         "\xC3\xC3",
      "\xE2\x82\x61"};
  for (const std::string &sequence : sequences) {
    for (std::size_t offset = 0; offset < 3 * kBlock; ++offset) {
      for (const std::size_t after : {std::size_t{0}, std::size_t{1}, kBlock}) {
        const std::string bytes =
            std::string(offset, 'a') + sequence + std::string(after, 'b');
        ExpectAllAgree(bytes);
      }
    }
  }
}

void TestANulAtEveryOffsetOfAnAsciiAndOfAMixedTextIsFound() {
  for (std::size_t length = 1; length <= 3 * kBlock; ++length) {
    for (std::size_t offset = 0; offset < length; ++offset) {
      std::string ascii(length, 'x');
      ascii[offset] = '\0';
      ExpectAllAgree(ascii);
      std::string mixed = "\xC3\xA9" + std::string(length, 'x');
      mixed[2 + offset] = '\0';
      ExpectAllAgree(mixed);
    }
  }
}

void TestEveryShortCombinationOfTheBytesThatMatterIsAgreedOn() {
  const std::vector<std::uint8_t> bytes = {
      0x00, 0x41, 0x7F, 0x80, 0x8F, 0x90, 0x9F, 0xA0, 0xBF, 0xC0, 0xC1,
      0xC2, 0xDF, 0xE0, 0xE1, 0xED, 0xEE, 0xF0, 0xF1, 0xF4, 0xF5, 0xFF};
  for (const std::size_t padding :
       {std::size_t{0}, std::size_t{13}, std::size_t{14}, std::size_t{15}}) {
    for (const std::uint8_t first : bytes) {
      for (const std::uint8_t second : bytes) {
        for (const std::uint8_t third : bytes) {
          std::string text(padding, 'a');
          text += static_cast<char>(first);
          text += static_cast<char>(second);
          text += static_cast<char>(third);
          ExpectAllAgree(text);
          ExpectAllAgree(text + "z");
        }
      }
    }
  }
}

void TestEveryPairOfBytesAgreesAfterEveryPadding() {
  for (const std::size_t padding :
       {std::size_t{0}, std::size_t{14}, std::size_t{15}, kBlock}) {
    for (int first = 0; first < 256; ++first) {
      for (int second = 0; second < 256; ++second) {
        std::string text(padding, 'a');
        text += static_cast<char>(first);
        text += static_cast<char>(second);
        ExpectAllAgree(text);
      }
    }
  }
}

void TestALongTextIsCheckedAsWell() {
  Numbers source(15);
  const std::string text = RandomText(source, 100000);
  ExpectAllAgree(text);
  std::string broken = text;
  broken[broken.size() / 2] = '\0';
  ExpectAllAgree(broken);
  Expect(Paths().size() >= 2);
}

}  // namespace

int main() {
  TestTheReferenceAcceptsWhatTheStandardSaysAndNothingElse();
  TestEveryPathAgreesOnTheKnownCases();
  TestEveryPathAgreesOnRandomValidText();
  TestEveryPathAgreesOnRandomBytes();
  TestABadByteAtEveryOffsetOfABlockIsFound();
  TestATextCutAtEveryLengthIsFoundIncompleteOrWhole();
  TestASequenceAcrossEveryBlockEdgeIsCheckedWhole();
  TestANulAtEveryOffsetOfAnAsciiAndOfAMixedTextIsFound();
  TestEveryShortCombinationOfTheBytesThatMatterIsAgreedOn();
  TestEveryPairOfBytesAgreesAfterEveryPadding();
  TestALongTextIsCheckedAsWell();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
