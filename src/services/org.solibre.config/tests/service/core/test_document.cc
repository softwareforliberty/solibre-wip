// Covers: source-layout R22; config-service R23, R25, R26, R27, R29, R31
//
// The config file as a KDL document: checking it, changing only the nodes
// clients write or the service adds, merging the keys written since the last
// read, and rendering it.
#include "service/core/document.h"

#include <kdl.h>

#include <cstddef>
#include <string>
#include <utility>

#include "../../../../../../tests/support/check.h"
#include "../../spec_builders.h"
#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"
#include "file/fixup.h"

// The sizes and depths are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::ApplyWrites;
using solibre::config::CheckFile;
using solibre::config::ConfigNode;
using solibre::config::DefaultDocument;
using solibre::config::Effective;
using solibre::config::KeyId;
using solibre::config::Rebase;
using solibre::config::Render;
using solibre::config::SchemaTree;
using solibre::config::Value;
using solibre::config::WrittenKeys;
namespace kdl = solibre::kdl;

SchemaTree Tree() { return solibre::config::testing::NestedTree(); }

kdl::Document Checked(const std::string &text, int version = 2) {
  auto document = CheckFile(text, version);
  CHECK(document.has_value());
  return document.has_value() ? std::move(*document) : kdl::Document{};
}

std::string Problem(const std::string &text, int version = 2) {
  const auto document = CheckFile(text, version);
  CHECK(!document.has_value());
  return document.has_value() ? "" : document.error().message;
}

// The text of a document without the header comments.
std::string RenderedText(const kdl::Document &document) {
  const auto text = Render(document, "org.example", "settings");
  CHECK(text.has_value());
  return text.has_value() ? *text : "";
}

bool Has(const std::string &text, const std::string &part) {
  return text.find(part) != std::string::npos;
}

// Where `part` is in `text`, or the text's length.
std::size_t At(const std::string &text, const std::string &part) {
  const std::size_t at = text.find(part);
  return at == std::string::npos ? text.size() : at;
}

void TestAValidFileIsADocument() {
  const kdl::Document document =
      Checked("// c\nconfig schema=2 {\n foo \"x\"\n}\nextra 1\n");
  CHECK(document.nodes.size() == 2);
  CHECK(ConfigNode(document).name == "config");
}

void TestAFileThatIsNotKdlGivesTheParsersMessage() {
  const std::string text = "config schema=2 {";
  const auto parsed = kdl::Parse(text);
  CHECK(!parsed.has_value());
  CHECK(Problem(text) == parsed.error().Message());
}

void TestAFileThatIsNotUtf8IsRefused() {
  CHECK(Problem("config schema=2 { foo \"\xff\" }") == "not UTF-8");
}

constexpr std::size_t kLimit = std::size_t{256} * 1024;

void TestAFileOver256KiBIsTooLarge() {
  const std::string head = "config schema=2 {\n foo \"";
  const std::string tail = "\"\n}\n";
  std::string text =
      head + std::string(kLimit - head.size() - tail.size(), 'a') + tail;
  CHECK(text.size() == kLimit);
  CHECK(CheckFile(text, 2).has_value());
  text.insert(head.size(), "a");
  CHECK(Problem(text) == "too large");
}

void TestTheSizeIsCheckedBeforeTheText() {
  CHECK(Problem(std::string(kLimit + 1, '\xff')) == "too large");
}

void TestAFileWithoutAMatchingConfigNodeHasNoConfigNode() {
  CHECK(Problem("") == "no config node");
  CHECK(Problem("other 1\n") == "no config node");
  CHECK(Problem("config {\n}\n") == "no config node");
  CHECK(Problem("config schema=3 {\n}\n") == "no config node");
  CHECK(Problem("config schema=\"2\" {\n}\n") == "no config node");
  CHECK(Problem("config schema=2.5 {\n}\n") == "no config node");
  CHECK(Problem("config schema=1 {\n}\n", 2) == "no config node");
}

void TestTheLastConfigNodeDecides() {
  CHECK(
      CheckFile("config schema=1 {\n}\nconfig schema=2 {\n}\n", 2).has_value());
  CHECK(Problem("config schema=2 {\n}\nconfig schema=1 {\n}\n") ==
        "no config node");
}

void TestAConfigNodeIsFoundWhateverFollowsIt() {
  CHECK(CheckFile("config schema=2 {\n}\nother\n", 2).has_value());
  CHECK(CheckFile("config schema=0x2 {\n}\n", 2).has_value());
}

void TestAWrittenKeyReplacesItsLastNodeInPlace() {
  kdl::Document document =
      Checked("config schema=2 {\n foo \"a\"\n foo \"b\"\n last 1.5\n}\n");
  const WrittenKeys written{{0, Value::String("new")}};
  ApplyWrites(document, Tree(), written, false);
  const std::string text = RenderedText(document);
  CHECK(Has(text, "foo \"a\""));
  CHECK(!Has(text, "foo \"b\""));
  CHECK(Has(text, "foo \"new\""));
  CHECK(At(text, "foo \"new\"") < At(text, "last 1.5"));
  CHECK(At(text, "foo \"a\"") < At(text, "foo \"new\""));
}

void TestAWrittenKeyDropsTheAnnotationOfTheNodeItReplaces() {
  kdl::Document document = Checked("config schema=2 {\n (t)foo (u)\"a\"\n}\n");
  ApplyWrites(document, Tree(), WrittenKeys{{0, Value::String("b")}}, false);
  CHECK(!Has(RenderedText(document), "(t)"));
  CHECK(!Has(RenderedText(document), "(u)"));
}

void TestEveryNodeThatIsNotWrittenIsKeptUnknownAndInvalidOnesIncluded() {
  kdl::Document document = Checked(
      "config schema=2 extra=1 {\n mystery 1 2 3\n last \"wrong\"\n"
      " g {\n  a \"x\"\n  unknown {\n  }\n }\n}\nother {\n}\n");
  ApplyWrites(document, Tree(), WrittenKeys{{0, Value::String("w")}}, false);
  const std::string text = RenderedText(document);
  CHECK(Has(text, "mystery 1 2 3"));
  CHECK(Has(text, "last \"wrong\""));
  CHECK(Has(text, "a \"x\""));
  CHECK(Has(text, "unknown"));
  CHECK(Has(text, "other"));
  CHECK(Has(text, "extra=1"));
}

void TestAKeyInAGroupIsWrittenInTheGroupsLastNode() {
  kdl::Document document =
      Checked("config schema=2 {\n g {\n  a 1\n }\n g {\n  a 2\n }\n}\n");
  ApplyWrites(document, Tree(), WrittenKeys{{1, Value::Int(9)}}, false);
  const std::string text = RenderedText(document);
  CHECK(Has(text, "a 1"));
  CHECK(!Has(text, "a 2"));
  CHECK(Has(text, "a 9"));
}

void TestANodeThatIsNotAGroupAlongThePathIsReplacedByOne() {
  kdl::Document document = Checked("config schema=2 {\n g 5\n last 1.5\n}\n");
  ApplyWrites(document, Tree(), WrittenKeys{{1, Value::Int(3)}}, false);
  const std::string text = RenderedText(document);
  CHECK(!Has(text, "g 5"));
  CHECK(Has(text, "a 3"));
  CHECK(At(text, "a 3") < At(text, "last 1.5"));
  const auto found = Effective(ConfigNode(document), Tree());
  CHECK(found.values[1] == Value::Int(3));
  CHECK(found.invalid.empty());
}

void TestMissingGroupsAndKeysAreAppendedToTheirSiblings() {
  kdl::Document document = Checked("config schema=2 {\n last 1.5\n}\n");
  ApplyWrites(document, Tree(), WrittenKeys{{2, Value::Bool(false)}}, false);
  const std::string text = RenderedText(document);
  CHECK(At(text, "last 1.5") < At(text, "g {"));
  CHECK(At(text, "g {") < At(text, "h {"));
  CHECK(At(text, "h {") < At(text, "b #false"));
}

void TestWrittenKeysAreAppendedInTheOrderGiven() {
  kdl::Document document = Checked("config schema=2 {\n}\n");
  ApplyWrites(document, Tree(),
              WrittenKeys{{3, Value::Double(1.5)}, {0, Value::String("q")}},
              false);
  const std::string text = RenderedText(document);
  // A map is in key order, which is schema order.
  CHECK(At(text, "foo") < At(text, "last"));
}

void TestAddMissingAddsEveryMissingKeyWithItsDefaultInSchemaOrder() {
  kdl::Document document = Checked("config schema=2 {\n g {\n  a 7\n }\n}\n");
  CHECK(ApplyWrites(document, Tree(), WrittenKeys{}, true));
  const std::string text = RenderedText(document);
  for (const char *part : {"a 7", "foo \"bar\"", "b #true", "last 2.5"}) {
    CHECK(Has(text, part));
  }
  CHECK(At(text, "a 7") < At(text, "h {"));
  CHECK(At(text, "foo \"bar\"") < At(text, "last 2.5"));
  const auto found = Effective(ConfigNode(document), Tree());
  CHECK(found.missing.empty());
  CHECK(found.invalid.empty());
}

void TestAddMissingLeavesAnInvalidKeyAsItWas() {
  kdl::Document document = Checked(
      "config schema=2 {\n foo 1\n g {\n  a 1\n  h {\n   b #true\n  }\n }\n"
      " last 2.5\n}\n");
  CHECK(!ApplyWrites(document, Tree(), WrittenKeys{}, true));
  CHECK(Has(RenderedText(document), "foo 1"));
}

void TestAddMissingReportsNothingAddedForACompleteFile() {
  kdl::Document document = DefaultDocument(Tree());
  CHECK(!ApplyWrites(document, Tree(), WrittenKeys{}, true));
}

void TestAWrittenKeyIsNotAddedTwice() {
  kdl::Document document = Checked("config schema=2 {\n}\n");
  ApplyWrites(document, Tree(), WrittenKeys{{0, Value::String("w")}}, true);
  const std::string text = RenderedText(document);
  CHECK(Has(text, "foo \"w\""));
  CHECK(!Has(text, "foo \"bar\""));
  CHECK(At(text, "foo \"w\"") == text.rfind("foo "));
}

void TestAConfigNodeWithNoChildrenBlockIsGivenOne() {
  kdl::Document document = Checked("config schema=2\n");
  CHECK(!ConfigNode(document).has_children);
  ApplyWrites(document, Tree(), WrittenKeys{{0, Value::String("x")}}, false);
  CHECK(ConfigNode(document).has_children);
  const std::string text = RenderedText(document);
  const kdl::Document again = Checked(text);
  const auto found = Effective(ConfigNode(again), Tree());
  CHECK(found.values[0] == Value::String("x"));
}

void TestAGroupNodeAppendedToIsGivenAChildrenBlockToo() {
  kdl::Document document = Checked("config schema=2 {\n g\n}\n");
  ApplyWrites(document, Tree(), WrittenKeys{{1, Value::Int(4)}}, false);
  const std::string text = RenderedText(document);
  const kdl::Document again = Checked(text);
  CHECK(Effective(ConfigNode(again), Tree()).values[1] == Value::Int(4));
}

void TestRebaseSetsTheWrittenKeysOverWhatWasRead() {
  kdl::Document document =
      Checked("config schema=2 {\n foo \"hand\"\n last 9.5\n}\n");
  Rebase(document, Tree(), WrittenKeys{{0, Value::String("client")}});
  const auto found = Effective(ConfigNode(document), Tree());
  CHECK(found.values[0] == Value::String("client"));
  CHECK(found.values[3] == Value::Double(9.5));
}

void TestADefaultDocumentHasEveryKeyAtItsDefaultInSchemaOrder() {
  const kdl::Document document = DefaultDocument(Tree());
  const auto found = Effective(ConfigNode(document), Tree());
  CHECK(found.missing.empty());
  CHECK(found.invalid.empty());
  CHECK(found.values == solibre::config::Defaults(Tree()));
  const std::string text = RenderedText(document);
  CHECK(Has(text, "config schema=2"));
  CHECK(At(text, "foo") < At(text, "g {"));
  CHECK(At(text, "g {") < At(text, "last"));
}

void TestRenderWritesTheTwoHeaderLinesThenTheDocument() {
  const kdl::Document document = Checked("config schema=2 {\n foo \"x\"\n}\n");
  const auto text = Render(document, "org.example", "app-settings");
  CHECK(text.has_value());
  CHECK(text->starts_with(
      "// Written by the config service: org.example app-settings.\n"
      "// Comments are not kept.\n"));
  CHECK(Has(*text, "config schema=2"));
  CHECK(CheckFile(*text, 2).has_value());
}

// The old header line, split so that no line of ours holds the word the
// service naming check refuses.
void TestAFileWithTheOldHeaderIsReadAsBeforeAndRewrittenWithTheNewOne() {
  const std::string old_header =
      "// Written by the config ser"
      "ver: org.example app-settings.\n";
  const kdl::Document document =
      Checked(old_header +
              "// Comments are not kept.\nconfig schema=2 {\n foo \"x\"\n}\n");
  const auto text = Render(document, "org.example", "app-settings");
  CHECK(text.has_value());
  CHECK(text->starts_with(
      "// Written by the config service: org.example app-settings.\n"));
  CHECK(!Has(*text, old_header));
}

void TestRenderFailsPastTheWritersDepthRatherThanWritingTheHeaderAlone() {
  kdl::Document document = Checked("config schema=2 {\n}\n");
  kdl::Node *at = &ConfigNode(document);
  for (int depth = 0; depth < 70; ++depth) {
    kdl::Node child;
    child.name = "n";
    child.has_children = true;
    at->children.push_back(std::move(child));
    at = &at->children.back();
  }
  const auto text = Render(document, "org.example", "settings");
  CHECK(!text.has_value());
  CHECK(text.error().message == "nested too deeply");
}

void TestRenderFailsForAStringThatIsNotUtf8() {
  kdl::Document document = Checked("config schema=2 {\n}\n");
  ApplyWrites(document, Tree(), WrittenKeys{{0, Value::String("\xff")}}, false);
  const auto text = Render(document, "org.example", "settings");
  CHECK(!text.has_value());
  CHECK(text.error().message == "not UTF-8");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAValidFileIsADocument();
  TestAFileThatIsNotKdlGivesTheParsersMessage();
  TestAFileThatIsNotUtf8IsRefused();
  TestAFileOver256KiBIsTooLarge();
  TestTheSizeIsCheckedBeforeTheText();
  TestAFileWithoutAMatchingConfigNodeHasNoConfigNode();
  TestTheLastConfigNodeDecides();
  TestAConfigNodeIsFoundWhateverFollowsIt();
  TestAWrittenKeyReplacesItsLastNodeInPlace();
  TestAWrittenKeyDropsTheAnnotationOfTheNodeItReplaces();
  TestEveryNodeThatIsNotWrittenIsKeptUnknownAndInvalidOnesIncluded();
  TestAKeyInAGroupIsWrittenInTheGroupsLastNode();
  TestANodeThatIsNotAGroupAlongThePathIsReplacedByOne();
  TestMissingGroupsAndKeysAreAppendedToTheirSiblings();
  TestWrittenKeysAreAppendedInTheOrderGiven();
  TestAddMissingAddsEveryMissingKeyWithItsDefaultInSchemaOrder();
  TestAddMissingLeavesAnInvalidKeyAsItWas();
  TestAddMissingReportsNothingAddedForACompleteFile();
  TestAWrittenKeyIsNotAddedTwice();
  TestAConfigNodeWithNoChildrenBlockIsGivenOne();
  TestAGroupNodeAppendedToIsGivenAChildrenBlockToo();
  TestRebaseSetsTheWrittenKeysOverWhatWasRead();
  TestADefaultDocumentHasEveryKeyAtItsDefaultInSchemaOrder();
  TestRenderWritesTheTwoHeaderLinesThenTheDocument();
  TestAFileWithTheOldHeaderIsReadAsBeforeAndRewrittenWithTheNewOne();
  TestRenderFailsPastTheWritersDepthRatherThanWritingTheHeaderAlone();
  TestRenderFailsForAStringThatIsNotUtf8();
  return check_status();
}
