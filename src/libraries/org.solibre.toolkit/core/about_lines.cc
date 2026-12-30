#include "about_lines.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include <solibre/toolkit/types.h>

#include "display_text.h"

namespace solibre::toolkit::detail {

namespace {

// The bytes a value of each kind may have (desktop Manifest, R31).
constexpr std::size_t kMostName = 64;
constexpr std::size_t kMostIcon = 255;
constexpr std::size_t kMostVersion = 32;
constexpr std::size_t kMostDeveloper = 64;
constexpr std::size_t kMostSummary = 255;
constexpr std::size_t kMostCopyright = 128;
constexpr std::size_t kMostLicense = 64;
constexpr std::size_t kMostCredits = 512;
constexpr std::size_t kLeastLink = 9;
constexpr std::size_t kMostLink = 255;
constexpr std::string_view kScheme = "https://";

// What the window's content takes, in units: the card's padding and gap in
// the theme, the 48-unit icon, the title's and a body line's heights, and how
// many characters of body text fit a line of the window's width. The worker
// lays the text out, so the height is an estimate that errs towards room.
constexpr int kPadding = 24;
constexpr int kGap = 12;
constexpr int kIconSide = 48;
constexpr int kTitleHeight = 34;
constexpr int kBodyHeight = 20;
constexpr std::size_t kCharsPerLine = 30;

bool IsText(const std::optional<std::string> &value, std::size_t most) {
  return !value ||
         (!value->empty() && value->size() <= most && IsDisplayText(*value));
}

bool IsLink(const std::optional<std::string> &value) {
  return !value || (value->size() >= kLeastLink && value->size() <= kMostLink &&
                    value->starts_with(kScheme));
}

// The option's value if it set one, else the manifest's.
std::optional<std::string> Chosen(const std::optional<std::string> &option,
                                  const std::optional<std::string> &value) {
  return option ? option : value;
}

std::optional<std::string> Version(const std::optional<std::string> &version,
                                   const std::optional<std::string> &build) {
  if (version && build) {
    return "Version " + *version + " (" + *build + ")";
  }
  if (version || build) {
    return "Version " + (version ? *version : *build);
  }
  return std::nullopt;
}

void AddText(AboutLines &lines, const std::optional<std::string> &text) {
  if (text) {
    lines.lines.push_back(
        {.text = *text, .url = std::nullopt, .stacked = false});
  }
}

void AddLabelled(AboutLines &lines, const std::string &label,
                 const std::optional<std::string> &value) {
  if (value) {
    const bool stacked = label.size() + 1 + value->size() > kMostLinkLineChars;
    lines.lines.push_back({.text = label, .url = value, .stacked = stacked});
  }
}

void AddPrefixed(AboutLines &lines, const std::string &prefix,
                 const std::optional<std::string> &value) {
  if (value) {
    lines.lines.push_back(
        {.text = prefix + *value, .url = std::nullopt, .stacked = false});
  }
}

// The lines the text of one line wraps to.
int WrappedLines(const AboutLine &line) {
  if (line.stacked) {
    // The text on a line, then the URL, which does not wrap.
    return 2;
  }
  const std::size_t size =
      line.text.size() + (line.url ? 1 + line.url->size() : 0);
  return static_cast<int>(
      std::max<std::size_t>(1, (size + kCharsPerLine - 1) / kCharsPerLine));
}

int HeightOf(const AboutLines &lines) {
  int height = (2 * kPadding) + kIconSide + kGap;
  if (!lines.name.empty()) {
    height += kTitleHeight + kGap;
  }
  for (const AboutLine &line : lines.lines) {
    height += (WrappedLines(line) * kBodyHeight) + kGap;
  }
  return std::max(height, kLeastAboutHeight);
}

// Whether each option that is text, and not a link, is within its range.
bool OptionTextsAreValid(const AboutOptions &options) {
  return IsText(options.name, kMostName) && IsText(options.icon, kMostIcon) &&
         IsText(options.version, kMostVersion) &&
         IsText(options.build, kMostVersion) &&
         IsText(options.developer, kMostDeveloper) &&
         IsText(options.summary, kMostSummary) &&
         IsText(options.copyright, kMostCopyright) &&
         IsText(options.license, kMostLicense) &&
         IsText(options.credits, kMostCredits);
}

}  // namespace

bool AboutOptionsAreValid(const AboutOptions &options) {
  return OptionTextsAreValid(options) && IsLink(options.website) &&
         IsLink(options.support) && IsLink(options.issues);
}

AboutLines MakeAboutLines(const AboutValues &values,
                          const AboutOptions &options) {
  AboutLines lines;
  lines.name = options.name.value_or(values.name);
  lines.title = lines.name.empty() ? "About" : "About " + lines.name;
  lines.icon = Chosen(options.icon, values.icon).value_or("");
  AddText(lines, Version(Chosen(options.version, values.version),
                         Chosen(options.build, values.build)));
  AddText(lines, Chosen(options.developer, values.developer));
  AddText(lines, Chosen(options.summary, values.summary));
  if (!values.id.empty()) {
    AddText(lines, values.id);
  }
  AddText(lines, Chosen(options.copyright, values.copyright));
  AddLabelled(lines, "Website:", Chosen(options.website, values.website));
  AddLabelled(lines, "Support:", Chosen(options.support, values.support));
  AddLabelled(lines, "Report an issue:", Chosen(options.issues, values.issues));
  AddPrefixed(lines, "License: ", Chosen(options.license, values.license));
  AddPrefixed(lines, "Credits: ", Chosen(options.credits, values.credits));
  lines.height = HeightOf(lines);
  return lines;
}

}  // namespace solibre::toolkit::detail
