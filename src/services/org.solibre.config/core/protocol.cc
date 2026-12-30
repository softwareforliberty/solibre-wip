#include "protocol.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "names.h"
#include "schema.h"
#include "types.h"

namespace solibre::config {

const char *RefusalName(WireRefusal refusal) {
  switch (refusal) {
    case WireRefusal::kUnsupportedVersion:
      return "unsupported-version";
    case WireRefusal::kInvalidName:
      return "invalid-name";
    case WireRefusal::kInvalidSchema:
      return "invalid-schema";
    case WireRefusal::kNotPermitted:
      return "not-permitted";
    case WireRefusal::kLimit:
      break;
  }
  return "limit";
}

namespace {

// The kinds of message: the client's from 1 and the service's from 0x81.
constexpr std::uint16_t kHello = 1;
constexpr std::uint16_t kOpen = 2;
constexpr std::uint16_t kWrite = 3;
constexpr std::uint16_t kClose = 4;
constexpr std::uint16_t kWelcome = 0x81;
constexpr std::uint16_t kRefused = 0x82;
constexpr std::uint16_t kOpened = 0x83;
constexpr std::uint16_t kWritten = 0x84;
constexpr std::uint16_t kChanged = 0x85;

// The tags of a value, which an element tag takes up to `kColourTag` of.
constexpr std::uint8_t kBoolTag = 0;
constexpr std::uint8_t kIntTag = 1;
constexpr std::uint8_t kDoubleTag = 2;
constexpr std::uint8_t kStringTag = 3;
constexpr std::uint8_t kColourTag = 4;
constexpr std::uint8_t kListTag = 5;

// The tags of a migration operation.
constexpr std::uint8_t kMoveTag = 1;
constexpr std::uint8_t kDropTag = 2;
constexpr std::uint8_t kMapEnumTag = 3;
constexpr std::uint8_t kConvertTag = 4;

// What an entry's kind byte holds: 0 for a group, else the base type plus 1,
// and a bit for a list.
constexpr std::uint8_t kListBit = 0x10;
constexpr std::uint8_t kBaseMask = 0x0F;

// The flag byte of a key.
constexpr std::uint8_t kRangeFlag = 1;

// The most of each count the decoder takes.
constexpr std::size_t kMaxEntries = 512;
constexpr std::size_t kMaxEnumNames = 64;
constexpr std::size_t kMaxListCount = 256;
constexpr std::size_t kMaxKeyValues = 512;
constexpr std::size_t kMaxSteps = 8192;
constexpr std::size_t kMaxOps = 8192;

// The wire's words for the enums that have a code each.
constexpr std::array<WireScope, 3> kScopes = {
    WireScope::kEdition, WireScope::kMachine, WireScope::kUser};
constexpr std::array<WireRefusal, 5> kRefusals = {
    WireRefusal::kUnsupportedVersion, WireRefusal::kInvalidName,
    WireRefusal::kInvalidSchema, WireRefusal::kNotPermitted,
    WireRefusal::kLimit};
constexpr std::array<Conversion, 6> kConversions = {
    Conversion::kIntToDouble,    Conversion::kDoubleToInt,
    Conversion::kToString,       Conversion::kStringToInt,
    Conversion::kStringToDouble, Conversion::kToList};
constexpr std::array<Base, 6> kBases = {Base::kBool,   Base::kInt,
                                        Base::kDouble, Base::kString,
                                        Base::kEnum,   Base::kColour};

// The bits a byte, a short and an int carry.
constexpr unsigned kByteBits = 8;
constexpr unsigned kShortBits = 16;
constexpr unsigned kIntBits = 32;

bool IsNumber(Base base) { return base == Base::kInt || base == Base::kDouble; }

// ---------------------------------------------------------------------------
// Writing.

class Out {
 public:
  void U8(std::uint8_t value) {
    bytes_.push_back(static_cast<std::byte>(value));
  }
  void U16(std::uint16_t value) {
    U8(static_cast<std::uint8_t>(value));
    U8(static_cast<std::uint8_t>(value >> kByteBits));
  }
  void U32(std::uint32_t value) {
    U16(static_cast<std::uint16_t>(value));
    U16(static_cast<std::uint16_t>(value >> kShortBits));
  }
  void U64(std::uint64_t value) {
    U32(static_cast<std::uint32_t>(value));
    U32(static_cast<std::uint32_t>(value >> kIntBits));
  }
  void Str(const std::string &text) {
    U16(static_cast<std::uint16_t>(text.size()));
    for (const char c : text) {
      U8(static_cast<std::uint8_t>(c));
    }
  }
  [[nodiscard]] std::vector<std::byte> Take() { return std::move(bytes_); }

 private:
  std::vector<std::byte> bytes_;
};

void PutHeader(Out &out, std::uint16_t kind) {
  out.U16(kind);
  out.U16(0);
}

std::uint8_t ScalarTag(const Scalar &scalar) {
  switch (scalar.index()) {
    case 0:
      return kBoolTag;
    case 1:
      return kIntTag;
    case 2:
      return kDoubleTag;
    case 3:
      return kStringTag;
    default:
      return kColourTag;
  }
}

void PutPayload(Out &out, const Scalar &scalar) {
  if (const auto *flag = std::get_if<bool>(&scalar)) {
    out.U8(*flag ? 1 : 0);
  } else if (const auto *number = std::get_if<std::int64_t>(&scalar)) {
    out.U64(static_cast<std::uint64_t>(*number));
  } else if (const auto *real = std::get_if<double>(&scalar)) {
    out.U64(std::bit_cast<std::uint64_t>(*real));
  } else if (const auto *text = std::get_if<std::string>(&scalar)) {
    out.Str(*text);
  } else {
    const auto &colour = std::get<Colour>(scalar);
    out.U8(colour.red);
    out.U8(colour.green);
    out.U8(colour.blue);
    out.U8(colour.alpha);
  }
}

// Writes a value: a scalar is its tag and payload, and a list its tag, its
// element tag, its count and each element's payload.
class ValueWriter {
 public:
  explicit ValueWriter(Out *out) : out_(out) {}

  template <typename Held>
  void operator()(const Held &held) const {
    const Scalar scalar(held);
    out_->U8(ScalarTag(scalar));
    PutPayload(*out_, scalar);
  }

  void operator()(const std::vector<Scalar> &list) const {
    out_->U8(kListTag);
    out_->U8(list.empty() ? kBoolTag : ScalarTag(list.front()));
    out_->U16(static_cast<std::uint16_t>(list.size()));
    for (const Scalar &element : list) {
      PutPayload(*out_, element);
    }
  }

 private:
  Out *out_;
};

void PutValue(Out &out, const Value &value) {
  std::visit(ValueWriter(&out), value.data);
}

void PutKeyValues(Out &out, const std::vector<KeyValue> &pairs) {
  out.U16(static_cast<std::uint16_t>(pairs.size()));
  for (const KeyValue &pair : pairs) {
    out.Str(pair.path);
    PutValue(out, pair.value);
  }
}

std::uint8_t KindByte(const KeySpec &spec) {
  if (spec.is_group) {
    return 0;
  }
  return static_cast<std::uint8_t>(
      (static_cast<std::uint8_t>(spec.kind.base) + 1U) |
      (spec.kind.list ? kListBit : 0U));
}

// A key's range flag, and its bounds when it has a range of a number.
void PutRange(Out &out, const KeySpec &spec) {
  const Constraints &limits = spec.constraints;
  const bool range = limits.has_range && IsNumber(spec.kind.base);
  out.U8(range ? kRangeFlag : 0);
  if (range && spec.kind.base == Base::kInt) {
    out.U64(static_cast<std::uint64_t>(limits.int_min));
    out.U64(static_cast<std::uint64_t>(limits.int_max));
  } else if (range) {
    out.U64(std::bit_cast<std::uint64_t>(limits.min));
    out.U64(std::bit_cast<std::uint64_t>(limits.max));
  }
}

void PutEntry(Out &out, const KeySpec &spec) {
  out.U8(static_cast<std::uint8_t>(spec.depth));
  out.U8(KindByte(spec));
  out.Str(spec.name);
  if (spec.is_group) {
    return;
  }
  const Constraints &limits = spec.constraints;
  PutRange(out, spec);
  if (spec.kind.base == Base::kString) {
    out.U32(limits.max_length);
  }
  if (spec.kind.list) {
    out.U16(static_cast<std::uint16_t>(limits.max_count));
  }
  if (spec.kind.base == Base::kEnum) {
    out.U16(static_cast<std::uint16_t>(limits.enum_names.size()));
    for (const std::string &name : limits.enum_names) {
      out.Str(name);
    }
  }
  PutValue(out, spec.default_value);
}

void PutOp(Out &out, const MigrationOp &op) {
  if (const auto *move = std::get_if<MoveOp>(&op)) {
    out.U8(kMoveTag);
    out.Str(move->from);
    out.Str(move->to);
  } else if (const auto *drop = std::get_if<DropOp>(&op)) {
    out.U8(kDropTag);
    out.Str(drop->path);
  } else if (const auto *map = std::get_if<MapEnumOp>(&op)) {
    out.U8(kMapEnumTag);
    out.Str(map->path);
    out.U16(static_cast<std::uint16_t>(map->map.size()));
    for (const auto &[from, to] : map->map) {
      out.Str(from);
      out.Str(to);
    }
  } else {
    const auto &convert = std::get<ConvertOp>(op);
    out.U8(kConvertTag);
    out.Str(convert.path);
    out.U8(static_cast<std::uint8_t>(convert.conversion));
  }
}

void PutSchema(Out &out, const SchemaTree &tree) {
  out.U16(static_cast<std::uint16_t>(tree.version));
  out.U16(static_cast<std::uint16_t>(tree.entries.size()));
  out.U16(static_cast<std::uint16_t>(tree.steps.size()));
  for (const KeySpec &spec : tree.entries) {
    PutEntry(out, spec);
  }
  for (const MigrationStep &step : tree.steps) {
    out.U16(static_cast<std::uint16_t>(step.from));
    out.U16(static_cast<std::uint16_t>(step.ops.size()));
    for (const MigrationOp &op : step.ops) {
      PutOp(out, op);
    }
  }
}

// ---------------------------------------------------------------------------
// Reading. The first thing wrong is kept, and nothing after it reads on: every
// read then gives zero, so a decoder runs to its end without a check at each
// step and the reason is read once.

class In {
 public:
  explicit In(std::span<const std::byte> bytes) : bytes_(bytes) {}

  [[nodiscard]] bool Ok() const { return reason_.empty(); }
  [[nodiscard]] const std::string &Reason() const { return reason_; }
  [[nodiscard]] bool AtEnd() const { return at_ == bytes_.size(); }

  void Fail(const char *reason) {
    if (Ok()) {
      reason_ = reason;
    }
  }

  std::uint8_t U8() {
    if (!Ok() || at_ >= bytes_.size()) {
      Fail("truncated");
      return 0;
    }
    return static_cast<std::uint8_t>(bytes_[at_++]);
  }
  std::uint16_t U16() {
    const std::uint16_t low = U8();
    return static_cast<std::uint16_t>(low | (U8() << kByteBits));
  }
  std::uint32_t U32() {
    const std::uint32_t low = U16();
    return low | (static_cast<std::uint32_t>(U16()) << kShortBits);
  }
  std::uint64_t U64() {
    const std::uint64_t low = U32();
    return low | (static_cast<std::uint64_t>(U32()) << kIntBits);
  }
  std::string Str() {
    const std::size_t length = U16();
    if (!Ok() || bytes_.size() - at_ < length) {
      Fail("truncated");
      return {};
    }
    std::string text(length, '\0');
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    std::memcpy(text.data(), bytes_.data() + at_, length);
    at_ += length;
    if (!IsUtf8(text)) {
      Fail("not UTF-8");
      return {};
    }
    return text;
  }
  // A count that is at most `most`.
  std::size_t Count(std::size_t most) {
    const std::size_t count = U16();
    if (count > most) {
      Fail("count past a limit");
      return 0;
    }
    return count;
  }

 private:
  std::span<const std::byte> bytes_;
  std::size_t at_ = 0;
  std::string reason_;
};

Scalar GetPayload(In &in, std::uint8_t tag) {
  switch (tag) {
    case kBoolTag: {
      const std::uint8_t flag = in.U8();
      if (flag > 1) {
        in.Fail("unknown tag");
      }
      return flag == 1;
    }
    case kIntTag:
      return static_cast<std::int64_t>(in.U64());
    case kDoubleTag:
      return std::bit_cast<double>(in.U64());
    case kStringTag:
      return in.Str();
    case kColourTag: {
      const std::uint8_t red = in.U8();
      const std::uint8_t green = in.U8();
      const std::uint8_t blue = in.U8();
      const std::uint8_t alpha = in.U8();
      return Colour::Rgba(red, green, blue, alpha);
    }
    default:
      in.Fail("unknown tag");
      return false;
  }
}

// A scalar as a value.
Value ValueOf(const Scalar &scalar) {
  return std::visit([](const auto &held) { return Value{held}; }, scalar);
}

Value GetValue(In &in) {
  const std::uint8_t tag = in.U8();
  if (tag != kListTag) {
    return ValueOf(GetPayload(in, tag));
  }
  const std::uint8_t element = in.U8();
  const std::size_t count = in.Count(kMaxListCount);
  std::vector<Scalar> list;
  for (std::size_t i = 0; i < count && in.Ok(); ++i) {
    list.push_back(GetPayload(in, element));
  }
  return Value::List(std::move(list));
}

std::vector<KeyValue> GetKeyValues(In &in) {
  const std::size_t count = in.Count(kMaxKeyValues);
  std::vector<KeyValue> pairs;
  for (std::size_t i = 0; i < count && in.Ok(); ++i) {
    std::string path = in.Str();
    pairs.push_back(KeyValue{.path = std::move(path), .value = GetValue(in)});
  }
  return pairs;
}

// The kind an entry's kind byte says, for a key; flags a byte that says none.
Kind GetKind(In &in, std::uint8_t byte) {
  const std::size_t base =
      (byte & kBaseMask) == 0 ? kBases.size() : (byte & kBaseMask) - 1U;
  if ((byte & ~(kBaseMask | kListBit)) != 0 || base >= kBases.size()) {
    in.Fail("unknown tag");
    return Kind{};
  }
  return Kind{.base = kBases.at(base), .list = (byte & kListBit) != 0};
}

// The constraints and default of a key, after its name.
void GetKeyFields(In &in, KeySpec &spec) {
  Constraints &limits = spec.constraints;
  const std::uint8_t flags = in.U8();
  if ((flags & ~kRangeFlag) != 0) {
    in.Fail("unknown tag");
  }
  if ((flags & kRangeFlag) != 0) {
    if (!IsNumber(spec.kind.base)) {
      in.Fail("bad structure");
    }
    limits.has_range = true;
    if (spec.kind.base == Base::kInt) {
      limits.int_min = static_cast<std::int64_t>(in.U64());
      limits.int_max = static_cast<std::int64_t>(in.U64());
    } else {
      limits.min = std::bit_cast<double>(in.U64());
      limits.max = std::bit_cast<double>(in.U64());
    }
  }
  if (spec.kind.base == Base::kString) {
    limits.max_length = in.U32();
  }
  if (spec.kind.list) {
    limits.max_count = in.U16();
  }
  if (spec.kind.base == Base::kEnum) {
    const std::size_t count = in.Count(kMaxEnumNames);
    for (std::size_t i = 0; i < count && in.Ok(); ++i) {
      limits.enum_names.push_back(in.Str());
    }
  }
  spec.default_value = GetValue(in);
}

// The entries of a schema in preorder, each with its depth: a depth is at
// most that of the entry before, or one more when that was a group.
void GetEntries(In &in, SchemaTree &tree, std::size_t count) {
  std::vector<std::string> open_groups;
  for (std::size_t i = 0; i < count && in.Ok(); ++i) {
    KeySpec spec;
    spec.depth = in.U8();
    const std::uint8_t kind = in.U8();
    spec.name = in.Str();
    if (!in.Ok()) {
      return;
    }
    if (spec.depth > open_groups.size()) {
      in.Fail("bad structure");
      return;
    }
    open_groups.resize(spec.depth);
    spec.path =
        spec.depth == 0 ? spec.name : open_groups.back() + '/' + spec.name;
    spec.is_group = kind == 0;
    if (spec.is_group) {
      open_groups.push_back(spec.path);
    } else {
      spec.kind = GetKind(in, kind);
      GetKeyFields(in, spec);
    }
    tree.Add(std::move(spec));
  }
}

MigrationOp GetOp(In &in) {
  const std::uint8_t tag = in.U8();
  switch (tag) {
    case kMoveTag: {
      std::string from = in.Str();
      std::string to = in.Str();
      return MoveOp{.from = std::move(from), .to = std::move(to)};
    }
    case kDropTag:
      return DropOp{in.Str()};
    case kMapEnumTag: {
      MapEnumOp map{.path = in.Str(), .map = {}};
      const std::size_t count = in.Count(kMaxOps);
      for (std::size_t i = 0; i < count && in.Ok(); ++i) {
        std::string from = in.Str();
        map.map.emplace_back(std::move(from), in.Str());
      }
      return map;
    }
    case kConvertTag: {
      std::string path = in.Str();
      const std::size_t conversion = in.U8();
      const bool known = conversion < kConversions.size();
      if (!known) {
        in.Fail("unknown tag");
      }
      return ConvertOp{.path = std::move(path),
                       .conversion = known ? kConversions.at(conversion)
                                           : kConversions.front()};
    }
    default:
      in.Fail("unknown tag");
      return DropOp{};
  }
}

SchemaTree GetSchema(In &in) {
  SchemaTree tree;
  tree.version = in.U16();
  const std::size_t entries = in.Count(kMaxEntries);
  const std::size_t steps = in.Count(kMaxSteps);
  GetEntries(in, tree, entries);
  for (std::size_t i = 0; i < steps && in.Ok(); ++i) {
    MigrationStep step;
    step.from = in.U16();
    const std::size_t ops = in.Count(kMaxOps);
    for (std::size_t k = 0; k < ops && in.Ok(); ++k) {
      step.ops.push_back(GetOp(in));
    }
    tree.steps.push_back(std::move(step));
  }
  return tree;
}

// Reads the header and checks its flags, giving the message kind.
std::uint16_t GetHeader(In &in) {
  const std::uint16_t kind = in.U16();
  if (in.U16() != 0) {
    in.Fail("nonzero flags");
  }
  return kind;
}

// The decoders' end: a message is what they read when all of the bytes went.
template <typename Message>
std::expected<Message, Rejection> Finish(In &in, Message message) {
  if (in.Ok() && !in.AtEnd()) {
    in.Fail("trailing bytes");
  }
  if (!in.Ok()) {
    return std::unexpected(Rejection{in.Reason()});
  }
  return message;
}

Refused GetRefused(In &in) {
  const std::size_t code = in.U8();
  Refused refused;
  if (code < 1 || code > kRefusals.size()) {
    in.Fail("unknown tag");
  } else {
    refused.refusal = kRefusals.at(code - 1);
  }
  return refused;
}

Opened GetOpened(In &in) {
  Opened opened;
  opened.handle = in.U32();
  const std::size_t count = in.Count(kMaxKeyValues);
  for (std::size_t i = 0; i < count && in.Ok(); ++i) {
    opened.values.push_back(GetValue(in));
  }
  return opened;
}

// The start of both decoders: a message is no longer than the limit, and begins
// with its header, whose kind this gives.
std::expected<std::uint16_t, Rejection> ReadKind(In &in, std::size_t size) {
  if (size > kMaxMessageBytes) {
    return std::unexpected(Rejection{"message too long"});
  }
  const std::uint16_t kind = GetHeader(in);
  if (!in.Ok()) {
    return std::unexpected(Rejection{in.Reason()});
  }
  return kind;
}

// Both decoders: the start of a message, then what its kind makes of the rest.
template <typename Message, typename Body>
std::expected<Message, Rejection> DecodeWith(std::span<const std::byte> bytes,
                                             Body body) {
  In in(bytes);
  const auto kind = ReadKind(in, bytes.size());
  if (!kind.has_value()) {
    return std::unexpected(kind.error());
  }
  return body(in, *kind);
}

std::vector<std::byte> EncodeHello(const Hello &hello) {
  Out out;
  PutHeader(out, kHello);
  out.U16(hello.lowest);
  out.U16(hello.highest);
  out.Str(hello.app);
  return out.Take();
}

std::vector<std::byte> EncodeOpen(const Open &open) {
  Out out;
  PutHeader(out, kOpen);
  out.U8(static_cast<std::uint8_t>(open.scope));
  out.Str(open.name);
  PutSchema(out, open.schema);
  return out.Take();
}

std::vector<std::byte> EncodeKeys(std::uint16_t kind, std::uint32_t handle,
                                  const std::vector<KeyValue> &pairs) {
  Out out;
  PutHeader(out, kind);
  out.U32(handle);
  PutKeyValues(out, pairs);
  return out.Take();
}

std::vector<std::byte> EncodeOpened(const Opened &opened) {
  Out out;
  PutHeader(out, kOpened);
  out.U32(opened.handle);
  out.U16(static_cast<std::uint16_t>(opened.values.size()));
  for (const Value &value : opened.values) {
    PutValue(out, value);
  }
  return out.Take();
}

}  // namespace

std::vector<std::byte> Encode(const ClientMessage &message) {
  struct Encoder {
    std::vector<std::byte> operator()(const Hello &hello) const {
      return EncodeHello(hello);
    }
    std::vector<std::byte> operator()(const Open &open) const {
      return EncodeOpen(open);
    }
    std::vector<std::byte> operator()(const Write &write) const {
      return EncodeKeys(kWrite, write.handle, write.keys);
    }
    std::vector<std::byte> operator()(const Close &close) const {
      Out out;
      PutHeader(out, kClose);
      out.U32(close.handle);
      return out.Take();
    }
  };
  return std::visit(Encoder{}, message);
}

std::vector<std::byte> Encode(const ServiceMessage &message) {
  struct Encoder {
    std::vector<std::byte> operator()(const Welcome &welcome) const {
      Out out;
      PutHeader(out, kWelcome);
      out.U16(welcome.version);
      return out.Take();
    }
    std::vector<std::byte> operator()(const Refused &refused) const {
      Out out;
      PutHeader(out, kRefused);
      out.U8(static_cast<std::uint8_t>(refused.refusal));
      return out.Take();
    }
    std::vector<std::byte> operator()(const Opened &opened) const {
      return EncodeOpened(opened);
    }
    std::vector<std::byte> operator()(const Written &written) const {
      return EncodeKeys(kWritten, written.handle, written.rejected);
    }
    std::vector<std::byte> operator()(const Changed &changed) const {
      return EncodeKeys(kChanged, changed.handle, changed.changed);
    }
  };
  return std::visit(Encoder{}, message);
}

std::expected<ClientMessage, Rejection> DecodeClient(
    std::span<const std::byte> bytes) {
  return DecodeWith<ClientMessage>(
      bytes,
      [](In &in,
         std::uint16_t kind) -> std::expected<ClientMessage, Rejection> {
        switch (kind) {
          case kHello: {
            Hello hello;
            hello.lowest = in.U16();
            hello.highest = in.U16();
            hello.app = in.Str();
            return Finish<ClientMessage>(in, std::move(hello));
          }
          case kOpen: {
            Open open;
            const std::size_t scope = in.U8();
            if (scope >= kScopes.size()) {
              in.Fail("unknown tag");
            } else {
              open.scope = kScopes.at(scope);
            }
            open.name = in.Str();
            open.schema = GetSchema(in);
            return Finish<ClientMessage>(in, std::move(open));
          }
          case kWrite: {
            Write write;
            write.handle = in.U32();
            write.keys = GetKeyValues(in);
            return Finish<ClientMessage>(in, std::move(write));
          }
          case kClose: {
            Close close;
            close.handle = in.U32();
            return Finish<ClientMessage>(in, close);
          }
          default:
            return std::unexpected(Rejection{"unknown kind"});
        }
      });
}

std::expected<ServiceMessage, Rejection> DecodeService(
    std::span<const std::byte> bytes) {
  return DecodeWith<ServiceMessage>(
      bytes,
      [](In &in,
         std::uint16_t kind) -> std::expected<ServiceMessage, Rejection> {
        switch (kind) {
          case kWelcome: {
            Welcome welcome;
            welcome.version = in.U16();
            return Finish<ServiceMessage>(in, welcome);
          }
          case kRefused:
            return Finish<ServiceMessage>(in, GetRefused(in));
          case kOpened:
            return Finish<ServiceMessage>(in, GetOpened(in));
          case kWritten: {
            Written written;
            written.handle = in.U32();
            written.rejected = GetKeyValues(in);
            return Finish<ServiceMessage>(in, std::move(written));
          }
          case kChanged: {
            Changed changed;
            changed.handle = in.U32();
            changed.changed = GetKeyValues(in);
            return Finish<ServiceMessage>(in, std::move(changed));
          }
          default:
            return std::unexpected(Rejection{"unknown kind"});
        }
      });
}

}  // namespace solibre::config
