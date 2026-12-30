#include "text_check.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#ifdef __aarch64__
#include <arm_neon.h>
#endif
#ifdef __x86_64__
#include <cpuid.h>
#include <tmmintrin.h>
#endif

namespace solibre::display::scene {

namespace {

// The check of a text's bytes (the spec's Definitions: valid UTF-8, no NUL).
//
// ASCII goes 16 bytes at a time. Any other block goes by a lookup validator:
// three table lookups, on the high and low nibbles of a byte and of the byte
// before it, flag every way a pair of bytes can be wrong, and the continuation
// bytes that a three or four byte lead asks for are checked from the bytes two
// and three back (the method of Keiser and Lemire, "Validating UTF-8 in less
// than one instruction per byte"). NEON and SSSE3 give the lookups in one
// instruction. The algorithm is written once over a set of vector operations,
// so a plain C++ set of them runs it on any machine, which is how it is tested
// against the reference where no vector unit speaks it.

namespace text_check {

// The standard's byte ranges and the validator's tables are the data of the
// check, and a block is read by its offsets.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-bounds-constant-array-index)

constexpr std::size_t kBlock = 16;
constexpr std::uint8_t kAsciiLimit = 0x80;
constexpr std::uint8_t kLowNibble = 0x0F;
constexpr std::uint8_t kThirdLead = 0xE0;
constexpr std::uint8_t kFourthLead = 0xF0;
constexpr std::uint8_t kPad = 'a';

// What a pair of bytes can be wrong by, a bit each.
constexpr std::uint8_t kTooShort = 1U << 0;      // a lead, then a lead or ASCII
constexpr std::uint8_t kTooLong = 1U << 1;       // ASCII, then a continuation
constexpr std::uint8_t kOverlong3 = 1U << 2;     // E0 80..9F
constexpr std::uint8_t kTooLarge = 1U << 3;      // F4 90.. and F5..
constexpr std::uint8_t kSurrogate = 1U << 4;     // ED A0..BF
constexpr std::uint8_t kOverlong2 = 1U << 5;     // C0, C1
constexpr std::uint8_t kTooLarge1000 = 1U << 6;  // F5.. 80..8F
constexpr std::uint8_t kOverlong4 = 1U << 6;     // F0 80..8F
constexpr std::uint8_t kTwoConts = 1U << 7;      // a continuation, then one
constexpr std::uint8_t kCarry = kTooShort | kTooLong | kTwoConts;
constexpr std::uint8_t kBig = kCarry | kTooLarge | kTooLarge1000;

using Table = std::array<std::uint8_t, kBlock>;

// By the high nibble of the first byte of a pair.
constexpr Table kFirstHigh = {
    kTooLong,
    kTooLong,
    kTooLong,
    kTooLong,
    kTooLong,
    kTooLong,
    kTooLong,
    kTooLong,
    kTwoConts,
    kTwoConts,
    kTwoConts,
    kTwoConts,
    static_cast<std::uint8_t>(kTooShort | kOverlong2),
    kTooShort,
    static_cast<std::uint8_t>(kTooShort | kOverlong3 | kSurrogate),
    static_cast<std::uint8_t>(kTooShort | kTooLarge | kTooLarge1000 |
                              kOverlong4)};

// By the low nibble of the first byte of a pair.
constexpr Table kFirstLow = {
    static_cast<std::uint8_t>(kCarry | kOverlong3 | kOverlong2 | kOverlong4),
    static_cast<std::uint8_t>(kCarry | kOverlong2),
    kCarry,
    kCarry,
    static_cast<std::uint8_t>(kCarry | kTooLarge),
    kBig,
    kBig,
    kBig,
    kBig,
    kBig,
    kBig,
    kBig,
    kBig,
    static_cast<std::uint8_t>(kBig | kSurrogate),
    kBig,
    kBig};

// By the high nibble of the second byte of a pair.
constexpr Table kSecondHigh = {
    kTooShort,
    kTooShort,
    kTooShort,
    kTooShort,
    kTooShort,
    kTooShort,
    kTooShort,
    kTooShort,
    static_cast<std::uint8_t>(kTooLong | kOverlong2 | kTwoConts | kOverlong3 |
                              kTooLarge1000 | kOverlong4),
    static_cast<std::uint8_t>(kTooLong | kOverlong2 | kTwoConts | kOverlong3 |
                              kTooLarge),
    static_cast<std::uint8_t>(kTooLong | kOverlong2 | kTwoConts | kSurrogate |
                              kTooLarge),
    static_cast<std::uint8_t>(kTooLong | kOverlong2 | kTwoConts | kSurrogate |
                              kTooLarge),
    kTooShort,
    kTooShort,
    kTooShort,
    kTooShort};

// The least bytes that start a sequence the block doesn't finish: a lead from
// C0 in the last lane, from E0 in the one before, from F0 in the one before
// that. Another lane reaches 0xFF only by a byte that is wrong wherever it is.
constexpr Table kIncomplete = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
                               0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xF0, 0xE0, 0xC0};

// The leads of two-, three- and four-byte sequences: C0 and C1 would be
// overlong, and nothing above F4 is a code point.
constexpr std::uint32_t kSecondLead = 0xC2;
constexpr std::uint32_t kLastSecondLead = 0xDF;
constexpr std::uint32_t kLastThirdLead = 0xEF;
constexpr std::uint32_t kLastFourthLead = 0xF4;
// The bits of a lead that belong to the code point, by the sequence's length.
constexpr std::uint32_t kTwoLeadBits = 0x1F;
constexpr std::uint32_t kThreeLeadBits = 0x0F;
constexpr std::uint32_t kFourLeadBits = 0x07;
// The least code point a sequence of each length may hold, or it is overlong.
constexpr std::uint32_t kLeastOfTwo = 0x80;
constexpr std::uint32_t kLeastOfThree = 0x800;
constexpr std::uint32_t kLeastOfFour = 0x10000;
constexpr std::uint32_t kLastCodePoint = 0x10FFFF;
constexpr std::uint32_t kFirstSurrogate = 0xD800;
constexpr std::uint32_t kLastSurrogate = 0xDFFF;
// A continuation byte is 10xxxxxx and carries 6 bits.
constexpr std::uint32_t kContinuationMask = 0xC0;
constexpr std::uint32_t kContinuationBits = 0x80;
constexpr std::uint32_t kContinuationValue = 0x3F;
constexpr std::uint32_t kContinuationShift = 6;

/// What a lead byte says of its sequence: the continuation bytes that follow
/// it, the code point's bits it holds and the least code point it may make.
struct Sequence {
  std::size_t extra;
  std::uint32_t code;
  std::uint32_t lowest;
};

/// The sequence a lead byte starts, or none when it starts no well-formed one.
std::optional<Sequence> SequenceOf(std::uint32_t lead) {
  if (lead >= kSecondLead && lead <= kLastSecondLead) {
    return Sequence{
        .extra = 1, .code = lead & kTwoLeadBits, .lowest = kLeastOfTwo};
  }
  if (lead >= kThirdLead && lead <= kLastThirdLead) {
    return Sequence{
        .extra = 2, .code = lead & kThreeLeadBits, .lowest = kLeastOfThree};
  }
  if (lead >= kFourthLead && lead <= kLastFourthLead) {
    return Sequence{
        .extra = 3, .code = lead & kFourLeadBits, .lowest = kLeastOfFour};
  }
  return std::nullopt;
}

/// The code point of the sequence at `data`, whose continuation bytes follow
/// its lead; none when one isn't a continuation byte.
std::optional<std::uint32_t> DecodeContinuations(const std::uint8_t *data,
                                                 const Sequence &sequence) {
  std::uint32_t code = sequence.code;
  for (std::size_t next = 1; next <= sequence.extra; ++next) {
    const std::uint32_t byte = data[next];
    if ((byte & kContinuationMask) != kContinuationBits) {
      return std::nullopt;
    }
    code = (code << kContinuationShift) | (byte & kContinuationValue);
  }
  return code;
}

/// Whether `code`, made by a sequence that may not make less than `lowest`, is
/// a scalar value: not overlong, not past U+10FFFF, not a surrogate.
bool IsScalarValue(std::uint32_t code, std::uint32_t lowest) {
  return code >= lowest && code <= kLastCodePoint &&
         (code < kFirstSurrogate || code > kLastSurrogate);
}

/// Whether the bytes are a text, a byte at a time, by the standard's table of
/// well-formed sequences read as code point ranges.
bool Scalar(const std::uint8_t *data, std::size_t size) {
  std::size_t at = 0;
  while (at < size) {
    const std::uint32_t lead = data[at];
    if (lead == 0) {
      return false;
    }
    if (lead < kAsciiLimit) {
      ++at;
      continue;
    }
    const std::optional<Sequence> sequence = SequenceOf(lead);
    if (!sequence || size - at <= sequence->extra) {
      return false;
    }
    const std::optional<std::uint32_t> code =
        DecodeContinuations(data + at, *sequence);
    if (!code || !IsScalarValue(*code, sequence->lowest)) {
      return false;
    }
    at += sequence->extra + 1;
  }
  return true;
}

/// What the validator carries from one block to the next, in the vectors of
/// `Ops`.
template <typename Ops>
struct State {
  Ops::Vec previous;
  Ops::Vec error;
  Ops::Vec incomplete;
};

/// The lookups and tests that the validator makes of one block that isn't ASCII
/// with no NUL: the errors of its pairs, and its NUL bytes.
template <typename Ops>
[[gnu::always_inline]] inline Ops::Vec PairErrors(
    const typename Ops::Vec &previous, const typename Ops::Vec &block) {
  using Vec = Ops::Vec;
  const Vec one_back = Ops::template Behind<1>(previous, block);
  const Vec two_back = Ops::template Behind<2>(previous, block);
  const Vec three_back = Ops::template Behind<3>(previous, block);
  const Vec pairs = Ops::And(
      Ops::And(
          Ops::Lookup(Ops::Load(kFirstHigh.data()), Ops::ShiftHigh(one_back)),
          Ops::Lookup(Ops::Load(kFirstLow.data()),
                      Ops::And(one_back, Ops::Splat(kLowNibble)))),
      Ops::Lookup(Ops::Load(kSecondHigh.data()), Ops::ShiftHigh(block)));
  const Vec must_continue =
      Ops::And(Ops::Or(Ops::AtLeast(two_back, Ops::Splat(kThirdLead)),
                       Ops::AtLeast(three_back, Ops::Splat(kFourthLead))),
               Ops::Splat(kAsciiLimit));
  return Ops::Or(Ops::Xor(pairs, must_continue), Ops::EqualsZero(block));
}

/// Takes the next block into the state.
template <typename Ops>
[[gnu::always_inline]] inline void Step(State<Ops> &state,
                                        const typename Ops::Vec &block) {
  using Vec = Ops::Vec;
  // A block is plain when no byte has its high bit set and none is a NUL: the
  // two are tested in one vector.
  const Vec odd =
      Ops::Or(Ops::And(block, Ops::Splat(kAsciiLimit)), Ops::EqualsZero(block));
  if (Ops::IsZero(odd)) {
    state.error = Ops::Or(state.error, state.incomplete);
    state.incomplete = Ops::Splat(0);
  } else {
    state.error = Ops::Or(state.error, PairErrors<Ops>(state.previous, block));
    state.incomplete = Ops::AtLeast(block, Ops::Load(kIncomplete.data()));
  }
  state.previous = block;
}

/// Whether the bytes are a text, by the lookup validator over `Ops`.
template <typename Ops>
[[gnu::always_inline]] inline bool Lookup(const std::uint8_t *data,
                                          std::size_t size) {
  State<Ops> state{Ops::Splat(0), Ops::Splat(0), Ops::Splat(0)};
  std::size_t at = 0;
  for (; at + kBlock <= size; at += kBlock) {
    Step<Ops>(state, Ops::Load(data + at));
  }
  if (at < size) {
    // The tail goes as a block padded with ASCII, which makes a sequence it
    // leaves unfinished the error that a lead followed by ASCII is.
    std::array<std::uint8_t, kBlock> padded{};
    padded.fill(kPad);
    std::copy(data + at, data + size, padded.begin());
    Step<Ops>(state, Ops::Load(padded.data()));
    state.incomplete = Ops::Splat(0);
  }
  return Ops::IsZero(Ops::Or(state.error, state.incomplete));
}

/// The vector operations in plain C++, which run on any machine.
struct PlainOps {
  using Vec = std::array<std::uint8_t, kBlock>;

  static Vec Load(const std::uint8_t *bytes) {
    Vec vec{};
    std::copy(bytes, bytes + kBlock, vec.begin());
    return vec;
  }
  static Vec Splat(std::uint8_t byte) {
    Vec vec{};
    vec.fill(byte);
    return vec;
  }
  template <typename Lane>
  static Vec Each(const Vec &first, const Vec &second, Lane lane) {
    Vec vec{};
    for (std::size_t i = 0; i < kBlock; ++i) {
      vec[i] = lane(first[i], second[i]);
    }
    return vec;
  }
  static Vec And(const Vec &first, const Vec &second) {
    return Each(first, second, [](std::uint8_t a, std::uint8_t b) {
      return static_cast<std::uint8_t>(a & b);
    });
  }
  static Vec Or(const Vec &first, const Vec &second) {
    return Each(first, second, [](std::uint8_t a, std::uint8_t b) {
      return static_cast<std::uint8_t>(a | b);
    });
  }
  static Vec Xor(const Vec &first, const Vec &second) {
    return Each(first, second, [](std::uint8_t a, std::uint8_t b) {
      return static_cast<std::uint8_t>(a ^ b);
    });
  }
  static Vec ShiftHigh(const Vec &vec) {
    return Each(vec, vec, [](std::uint8_t a, std::uint8_t) {
      return static_cast<std::uint8_t>(a >> 4U);
    });
  }
  /// The byte of `table` that each lane of `index`, 0 to 15, names.
  static Vec Lookup(const Vec &table, const Vec &index) {
    return Each(table, index, [&table](std::uint8_t, std::uint8_t at) {
      return table[at & kLowNibble];
    });
  }
  /// The lanes shifted up by `count`, filled from the end of `previous`.
  template <std::size_t Count>
  static Vec Behind(const Vec &previous, const Vec &block) {
    Vec vec{};
    for (std::size_t i = 0; i < kBlock; ++i) {
      vec[i] = i < Count ? previous[kBlock - Count + i] : block[i - Count];
    }
    return vec;
  }
  /// 0xFF in each lane of `vec` that is at least the lane of `least`.
  static Vec AtLeast(const Vec &vec, const Vec &least) {
    return Each(vec, least, [](std::uint8_t a, std::uint8_t b) {
      return static_cast<std::uint8_t>(a >= b ? 0xFF : 0);
    });
  }
  static Vec EqualsZero(const Vec &vec) {
    return Each(vec, vec, [](std::uint8_t a, std::uint8_t) {
      return static_cast<std::uint8_t>(a == 0 ? 0xFF : 0);
    });
  }
  static bool IsZero(const Vec &vec) {
    return std::ranges::all_of(vec, [](std::uint8_t a) { return a == 0; });
  }
};

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-bounds-constant-array-index)

}  // namespace text_check

namespace text_check {

#ifdef __aarch64__

constexpr bool kHasNeon = true;

/// The vector operations on NEON, which every aarch64 machine has.
struct NeonOps {
  using Vec = uint8x16_t;

  static Vec Load(const std::uint8_t *bytes) { return vld1q_u8(bytes); }
  static Vec Splat(std::uint8_t byte) { return vdupq_n_u8(byte); }
  static Vec And(Vec first, Vec second) { return vandq_u8(first, second); }
  static Vec Or(Vec first, Vec second) { return vorrq_u8(first, second); }
  static Vec Xor(Vec first, Vec second) { return veorq_u8(first, second); }
  static Vec ShiftHigh(Vec vec) { return vshrq_n_u8(vec, 4); }
  static Vec Lookup(Vec table, Vec index) { return vqtbl1q_u8(table, index); }
  template <int Count>
  static Vec Behind(Vec previous, Vec block) {
    return vextq_u8(previous, block, 16 - Count);
  }
  static Vec AtLeast(Vec vec, Vec least) { return vcgeq_u8(vec, least); }
  static Vec EqualsZero(Vec vec) { return vceqzq_u8(vec); }
  static bool IsZero(Vec vec) { return vmaxvq_u8(vec) == 0; }
};

bool Neon(const std::uint8_t *data, std::size_t size) {
  return Lookup<NeonOps>(data, size);
}

#else

constexpr bool kHasNeon = false;

bool Neon([[maybe_unused]] const std::uint8_t *data,
          [[maybe_unused]] std::size_t size) {
  return false;
}

#endif  // __aarch64__

#ifdef __x86_64__

// The image is built for the SSE2 baseline, so what uses SSSE3 says so, and the
// check runs it only on a CPU whose CPUID has the feature.
#pragma clang attribute push(__attribute__((target("ssse3"))), \
                             apply_to = function)

/// The vector operations on SSSE3's `pshufb`.
struct Ssse3Ops {
  using Vec = __m128i;

  static Vec Load(const std::uint8_t *bytes) {
    return _mm_loadu_si128(reinterpret_cast<const __m128i *>(bytes));
  }
  static Vec Splat(std::uint8_t byte) {
    return _mm_set1_epi8(static_cast<char>(byte));
  }
  static Vec And(Vec first, Vec second) { return _mm_and_si128(first, second); }
  static Vec Or(Vec first, Vec second) { return _mm_or_si128(first, second); }
  static Vec Xor(Vec first, Vec second) { return _mm_xor_si128(first, second); }
  static Vec ShiftHigh(Vec vec) {
    return _mm_and_si128(_mm_srli_epi16(vec, 4), _mm_set1_epi8(0x0F));
  }
  static Vec Lookup(Vec table, Vec index) {
    return _mm_shuffle_epi8(table, index);
  }
  template <int Count>
  static Vec Behind(Vec previous, Vec block) {
    return _mm_alignr_epi8(block, previous, 16 - Count);
  }
  static Vec AtLeast(Vec vec, Vec least) {
    return _mm_cmpeq_epi8(_mm_max_epu8(vec, least), vec);
  }
  static Vec EqualsZero(Vec vec) {
    return _mm_cmpeq_epi8(vec, _mm_setzero_si128());
  }
  static bool IsZero(Vec vec) {
    return _mm_movemask_epi8(EqualsZero(vec)) == 0xFFFF;
  }
};

bool Ssse3(const std::uint8_t *data, std::size_t size) {
  return Lookup<Ssse3Ops>(data, size);
}

#pragma clang attribute pop

/// Whether this CPU has SSSE3, by its CPUID.
bool HasSsse3() {
  unsigned eax = 0;
  unsigned ebx = 0;
  unsigned ecx = 0;
  unsigned edx = 0;
  return __get_cpuid(1, &eax, &ebx, &ecx, &edx) != 0 && (ecx & bit_SSSE3) != 0;
}

#else

bool HasSsse3() { return false; }

bool Ssse3([[maybe_unused]] const std::uint8_t *data,
           [[maybe_unused]] std::size_t size) {
  return false;
}

#endif  // __x86_64__

}  // namespace text_check

}  // namespace

namespace {

/// The quickest path this machine runs.
TextCheckPath BestTextCheck() {
  for (const TextCheckPath path :
       {TextCheckPath::kNeon, TextCheckPath::kSsse3}) {
    if (TextCheckRuns(path)) {
      return path;
    }
  }
  return TextCheckPath::kScalar;
}

// Chosen when the program starts, not at the first check: a function-local
// static would ask the C++ runtime for the thread's id the first time it runs,
// with a call the sandboxed worker's allow-list does not hold.
const TextCheckPath kBestCheck = BestTextCheck();

}  // namespace

bool TextCheckRuns(TextCheckPath path) {
  switch (path) {
    case TextCheckPath::kScalar:
    case TextCheckPath::kPlainLookup:
      return true;
    case TextCheckPath::kNeon:
      return text_check::kHasNeon;
    case TextCheckPath::kSsse3:
      return text_check::HasSsse3();
  }
  return false;
}

bool IsText(std::string_view bytes, TextCheckPath path) {
  if (!TextCheckRuns(path)) {
    return false;
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto *data = reinterpret_cast<const std::uint8_t *>(bytes.data());
  switch (path) {
    case TextCheckPath::kScalar:
      return text_check::Scalar(data, bytes.size());
    case TextCheckPath::kPlainLookup:
      return text_check::Lookup<text_check::PlainOps>(data, bytes.size());
    case TextCheckPath::kNeon:
      return text_check::Neon(data, bytes.size());
    case TextCheckPath::kSsse3:
      return text_check::Ssse3(data, bytes.size());
  }
  return false;
}

bool IsText(std::string_view bytes) { return IsText(bytes, kBestCheck); }

}  // namespace solibre::display::scene
