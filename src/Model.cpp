#include "macropp/Model.hpp"
#include <algorithm>
#include <sstream>

namespace macropp {
namespace {
std::string FormatLocation(int line, int column) {
  if (line <= 0) {
    return {};
  }
  std::ostringstream out;
  out << line;
  if (column > 0) {
    out << ':' << column;
  }
  out << ": ";
  return out.str();
}
} // namespace

MacroError::MacroError(std::string message, int line, int column):
  std::runtime_error(FormatLocation(line, column) + message),
  line_(line),
  column_(column)
{}

Scope::Scope(Scope * parent): parent_(parent) {}

void Scope::addRule(std::shared_ptr<Rule> rule, bool allowShadow) {
  addVariants( {std::move(rule)}, allowShadow);
}

void Scope::addVariants(std::vector<std::shared_ptr<Rule>> variants, bool allowShadow) {
  if (variants.empty()) {
    return;
  }
  const std::string name = variants.front()->name;
  for (const auto & rule : variants) {
    if (rule->name != name) {
      throw MacroError("rule variants must share one macro name");
    }
  }

  const auto existing = byName_.find(name);
  if (existing != byName_.end() && !allowShadow) {
    const auto & old = existing->second.front();
    std::ostringstream message;
    message << "macro '" << name << "' already defined";
    if (!old->file.empty()) {
      message << " at " << old->file;
    }
    message << ":" << old->line;
    message << "; use --allow-shadow to replace it";
    throw MacroError(message.str(), variants.front()->line);
  }

  if (existing != byName_.end()) {
    rules_.erase(
      std::remove_if(
        rules_.begin(),
        rules_.end(),
        [&](const auto & rule) {
          return rule->name == name;
        }
      ),
      rules_.end()
    );
  }

  byName_[name] = variants;
  for (auto & rule : variants) {
    rules_.push_back(std::move(rule));
  }
}

std::shared_ptr<Rule> Scope::find(const std::string & name) const {
  const auto it = byName_.find(name);
  return it == byName_.end() || it->second.empty()? nullptr: it->second.front();
}
} // namespace macropp
