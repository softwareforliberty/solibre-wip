// What the demo's coverage test reads of the toolkit's public headers: the
// classes each declares at the top of its namespace, their bases, and which of
// them are public widget classes (toolkit-showcase R34).
#ifndef TESTS_ORG_SOLIBRE_DEMO_RENDER_CLASS_SCAN_H_
#define TESTS_ORG_SOLIBRE_DEMO_RENDER_CLASS_SCAN_H_

#include <cstddef>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace solibre::demo::testing {

// A class a header declares: its name, whether it is `final`, and the names of
// its bases.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct ScannedClass {
  std::string name;
  bool final_class = false;
  std::vector<std::string> bases;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

namespace scan_detail {

// The words of a declaration, split at spaces and commas, with `:` kept apart.
inline std::vector<std::string> Words(const std::string &declaration) {
  std::vector<std::string> words;
  std::string word;
  const auto flush = [&words, &word] {
    if (!word.empty()) {
      words.push_back(word);
      word.clear();
    }
  };
  for (const char character : declaration) {
    if (character == ' ' || character == ',' || character == '\t') {
      flush();
    } else {
      word += character;
    }
  }
  flush();
  return words;
}

// The name of a base, without its namespaces or template arguments.
inline std::string BaseName(std::string word) {
  if (const auto open = word.find('<'); open != std::string::npos) {
    word.erase(open);
  }
  if (const auto colons = word.rfind("::"); colons != std::string::npos) {
    word.erase(0, colons + 2);
  }
  return word;
}

// The class a declaration (`class [EXPORT] Name [final] [: public Base, ...]`)
// says.
inline ScannedClass Parse(const std::string &declaration) {
  const std::vector<std::string> words = Words(declaration);
  ScannedClass found;
  std::size_t at = 1;
  while (at < words.size() &&
         words.at(at).find("EXPORT") != std::string::npos) {
    ++at;
  }
  if (at < words.size()) {
    found.name = words.at(at++);
  }
  if (at < words.size() && words.at(at) == "final") {
    found.final_class = true;
    ++at;
  }
  for (; at < words.size(); ++at) {
    const std::string &word = words.at(at);
    if (word != ":" && word != "public" && word != "private" &&
        word != "protected") {
      found.bases.push_back(BaseName(word));
    }
  }
  return found;
}

}  // namespace scan_detail

// The classes `text`, a header, declares at the start of a line outside any
// `detail` namespace; forward declarations and nested classes are not among
// them.
inline std::vector<ScannedClass> ClassesDeclaredIn(const std::string &text) {
  std::vector<ScannedClass> found;
  std::istringstream lines(text);
  std::string line;
  std::string pending;
  bool in_detail = false;
  while (std::getline(lines, line)) {
    if (line.starts_with("namespace detail {")) {
      in_detail = true;
    } else if (line.starts_with("}  // namespace detail")) {
      in_detail = false;
    } else if (!pending.empty() || (!in_detail && line.starts_with("class "))) {
      pending += " " + line;
      const auto end = pending.find_first_of("{;");
      if (end != std::string::npos) {
        if (pending.at(end) == '{') {
          found.push_back(scan_detail::Parse(pending.substr(0, end)));
        }
        pending.clear();
      }
    }
  }
  return found;
}

// The names of the public widget classes among `classes`: each `final` class
// that derives, through any of its bases, from `Widget` or `Dialog`.
inline std::set<std::string> WidgetClassesAmong(
    const std::vector<ScannedClass> &classes) {
  std::map<std::string, std::vector<std::string>> bases;
  for (const ScannedClass &one : classes) {
    bases[one.name] = one.bases;
  }
  const auto derives = [&bases](const std::string &name) {
    std::set<std::string> seen;
    std::vector<std::string> todo{name};
    while (!todo.empty()) {
      const std::string current = todo.back();
      todo.pop_back();
      if (current == "Widget" || current == "Dialog") {
        return true;
      }
      if (seen.insert(current).second && bases.contains(current)) {
        const auto &next = bases.at(current);
        todo.insert(todo.end(), next.begin(), next.end());
      }
    }
    return false;
  };
  std::set<std::string> widgets;
  for (const ScannedClass &one : classes) {
    if (one.final_class && derives(one.name)) {
      widgets.insert(one.name);
    }
  }
  return widgets;
}

}  // namespace solibre::demo::testing

#endif  // TESTS_ORG_SOLIBRE_DEMO_RENDER_CLASS_SCAN_H_
