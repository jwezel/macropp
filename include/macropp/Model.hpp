#pragma once

#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace macropp {
class MacroError : public std::runtime_error {
  public:
  explicit MacroError(std::string message, int line = 0, int column = 0);

  int line() const {
    return line_;
  }
  int column() const {
    return column_;
  }

  private:
  int line_;
  int column_;
};

struct Span {
  std::size_t start = 0;
  std::size_t end = 0;
  int line = 1;
  int column = 1;
};

enum class TokenKind { ident, number, string, op, punct, indent, dedent, eof, };

struct Token {
  TokenKind kind = TokenKind::eof;
  std::string text;
  Span span;
};

class Node;
using NodePtr = std::shared_ptr<Node>;

struct Rule;

struct Node {
  enum class Kind { token, group, rule, list, };

  Kind kind = Kind::token;
  Span span;
  int precedence = 0;
  Token token;

  const Rule * rule = nullptr;
  std::unordered_map<std::string, NodePtr> captures;

  Token openToken;
  Token closeToken;
  NodePtr inner;
  std::optional<std::string> raw;

  std::vector<NodePtr> children;
  std::string separator = ", ";
};

struct PatternItem;
using PatternPtr = std::shared_ptr<PatternItem>;

struct PatternItem {
  enum class Kind { literal, capture, seq, alt, repeat, };

  Kind kind = Kind::literal;
  std::string text;
  std::string constraint;
  int minBp = 0;

  PatternPtr item;
  int minCount = 0;
  int maxCount = -1;
  std::optional<std::string> separator;

  std::vector<PatternPtr> items;
};

struct TemplateFilter {
  std::string name;
  std::optional<std::string> argument;
};

struct Template;

struct TemplatePart {
  enum class Kind { text, subst, ifBlock, forBlock, };

  Kind kind = Kind::text;
  std::string text;
  std::string name;
  std::vector<TemplateFilter> filters;

  bool negated = false;
  std::shared_ptr<Template> thenTemplate;
  std::shared_ptr<Template> elseTemplate;

  std::vector<std::string> itemNames;
  std::vector<std::string> listNames;
  std::optional<std::string> indexName;
  std::shared_ptr<Template> bodyTemplate;
};

struct Template {
  std::vector<TemplatePart> parts;
};

struct Rule {
  std::string name;
  std::string fixity;
  std::string level;
  int levelBp = 0;
  std::vector<PatternPtr> pattern;
  Template templ;
  std::string trigger;
  std::vector<std::string> triggers;
  std::size_t triggerIndex = 0;
  std::vector<std::string> leading;
  int order = 0;
  std::size_t activationOffset = 0;
  std::size_t deactivationOffset = std::numeric_limits<std::size_t>::max();
  int scopeDepth = 0;
  std::string file;
  int line = 1;
  std::string files;
};

class Scope {
  public:
  explicit Scope(Scope * parent = nullptr);

  Scope * parent() const {
    return parent_;
  }

  void addRule(std::shared_ptr<Rule> rule, bool allowShadow = false);
  void addVariants(std::vector<std::shared_ptr<Rule>> rules, bool allowShadow = false);
  const std::vector<std::shared_ptr<Rule>> & rules() const {
    return rules_;
  }
  const std::unordered_map<std::string, std::vector<std::shared_ptr<Rule>>> & groups() const {
    return byName_;
  }
  std::shared_ptr<Rule> find(const std::string & name) const;

  private:
  Scope * parent_;
  std::vector<std::shared_ptr<Rule>> rules_;
  std::unordered_map<std::string, std::vector<std::shared_ptr<Rule>>> byName_;
};
} // namespace macropp
