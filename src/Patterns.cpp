#include "macropp/Patterns.hpp"
#include <algorithm>
#include <cctype>
#include <optional>
#include <set>
#include <sstream>
#include <unordered_set>
#include "macropp/Lexer.hpp"
#include "macropp/Template.hpp"

namespace macropp {
namespace {
const std::vector<std::string> kDefaultLevels = {"atom", "postfix", "unary", "mul", "add", "mixfix", "cmp", "assign",};

const std::unordered_set<std::string> kBuiltinClasses = {
  "ident",
  "number",
  "string",
  "punct",
  "op",
  "expr",
  "any",
  "block",
  "list",
  "exprlist",
};

const std::unordered_set<std::string> kFixities = {"prefix", "postfix", "infixl", "infixr", "infixn", "mixfix", "stmt",};

const std::unordered_set<std::string> kFilters = {"paren", "norm", "trim", "join", "expand",};

struct Definition {
  std::string name;
  std::optional<std::string> fixity;
  std::optional<std::string> level;
  std::string patternText;
  std::string templateText;
};

struct PatternToken {
  std::string text;
  bool quoted = false;
};

bool IsName(const std::string & text) {
  if (text.empty() ||(std::isalpha(static_cast<unsigned char>(text[0])) == 0 && text[0] != '_')) {
    return false;
  }
  for (const char ch : text) {
    if (std::isalnum(static_cast<unsigned char>(ch)) == 0 && ch != '_') {
      return false;
    }
  }
  return true;
}

std::string Trim(std::string_view text) {
  std::size_t begin = 0;
  std::size_t end = text.size();
  while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
    ++begin;
  }
  while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
    --end;
  }
  return std::string(text.substr(begin, end - begin));
}

std::string Unescape(std::string_view text) {
  std::string result;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\\' && i + 1 < text.size()) {
      const char next = text[i + 1];
      if (next == 'n') {
        result.push_back('\n');
      } else if (next == 't') {
        result.push_back('\t');
      } else if (next == 'r') {
        result.push_back('\r');
      } else {
        result.push_back(next);
      }
      ++i;
    } else {
      result.push_back(text[i]);
    }
  }
  return result;
}

std::size_t FindArrow(std::string_view text) {
  std::size_t i = 0;
  std::optional<char> quote;
  while (i < text.size()) {
    const char ch = text[i];
    if (quote.has_value()) {
      if (ch == '\\') {
        i += 2;
        continue;
      }
      if (ch == *quote) {
        quote.reset();
      }
      ++i;
      continue;
    }
    if (ch == '"' || ch == '\'') {
      quote = ch;
      ++i;
      continue;
    }
    if (i + 1 < text.size() && text[i] == '=' && text[i + 1] == '>') {
      return i;
    }
    ++i;
  }
  return std::string::npos;
}

bool IsAllDigits(const std::string & text) {
  return
    !text.empty() && std::all_of(
      text.begin(),
      text.end(),
      [](char ch) {
        return std::isdigit(static_cast<unsigned char>(ch)) != 0;
      }
    );
}

int ResolveLevel(const LevelTable & levels, const std::optional<std::string> & level) {
  if (!level.has_value()) {
    return 0;
  }
  if (IsAllDigits(*level)) {
    return std::stoi(*level);
  }
  return levels.resolve(*level);
}

std::vector<PatternToken> TokenizePattern(const std::string & text) {
  std::vector<PatternToken> tokens;
  std::size_t i = 0;
  while (i < text.size()) {
    if (std::isspace(static_cast<unsigned char>(text[i])) != 0) {
      ++i;
      continue;
    }
    const char ch = text[i];
    if (ch == '"' || ch == '\'') {
      const char quote = ch;
      const std::size_t start = i + 1;
      ++i;
      while (i < text.size()) {
        if (text[i] == '\\') {
          i += 2;
          continue;
        }
        if (text[i] == quote) {
          break;
        }
        ++i;
      }
      if (i >= text.size()) {
        throw MacroError("unterminated quoted literal in pattern");
      }
      tokens.push_back(PatternToken{Unescape(std::string_view(text).substr(start, i - start)), true});
      ++i;
      continue;
    }
    if (ch == ':') {
      const std::size_t start = i;
      ++i;
      int depth = 0;
      std::optional<char> quote;
      while (i < text.size()) {
        const char current = text[i];
        if (quote.has_value()) {
          if (current == '\\') {
            i += 2;
            continue;
          }
          if (current == *quote) {
            quote.reset();
          }
          ++i;
          continue;
        }
        if (current == '"' || current == '\'') {
          quote = current;
          ++i;
          continue;
        }
        if (current == '(') {
          ++depth;
          ++i;
          continue;
        }
        if (current == ')') {
          if (depth > 0) {
            --depth;
            ++i;
            continue;
          }
          break;
        }
        if (std::isspace(static_cast<unsigned char>(current)) != 0 && depth == 0) {
          break;
        }
        ++i;
      }
      tokens.push_back(PatternToken{text.substr(start, i - start), false});
      continue;
    }
    if (ch == '(' || ch == ')' || ch == '|') {
      tokens.push_back(PatternToken{std::string(1, ch), false});
      ++i;
      continue;
    }
    const std::size_t start = i;
    while (
      i < text.size() && std::isspace(static_cast<unsigned char>(text[i])) == 0 && text[i] != '(' && text[i] != ')'
        && text[i] != '|' && text[i] != '"' && text[i] != '\''
    ) {
      ++i;
    }
    tokens.push_back(PatternToken{text.substr(start, i - start), false});
  }
  return tokens;
}

PatternPtr MakeLiteral(const std::string & text) {
  auto item = std::make_shared<PatternItem>();
  item->kind = PatternItem::Kind::literal;
  item->text = text;
  return item;
}

PatternPtr MakeCapture(const std::string & name, const std::string & constraint) {
  auto item = std::make_shared<PatternItem>();
  item->kind = PatternItem::Kind::capture;
  item->text = name;
  item->constraint = constraint;
  return item;
}

PatternPtr MakeSeq(std::vector<PatternPtr> items) {
  auto item = std::make_shared<PatternItem>();
  item->kind = PatternItem::Kind::seq;
  item->items = std::move(items);
  return item;
}

PatternPtr MakeAlt(std::vector<PatternPtr> options) {
  auto item = std::make_shared<PatternItem>();
  item->kind = PatternItem::Kind::alt;
  item->items = std::move(options);
  return item;
}

PatternPtr MakeRepeat(PatternPtr inner, int minCount, int maxCount = -1, std::optional<std::string> separator = std::nullopt) {
  auto repeat = std::make_shared<PatternItem>();
  repeat->kind = PatternItem::Kind::repeat;
  repeat->item = std::move(inner);
  repeat->minCount = minCount;
  repeat->maxCount = maxCount;
  repeat->separator = std::move(separator);
  return repeat;
}

PatternPtr ParseCaptureToken(const std::string & token) {
  std::string body = token.substr(1);
  std::optional<std::string> separator;
  std::optional<std::string> quantifier;

  if (!body.empty() && body.back() == ')' && body.find('(') != std::string::npos) {
    const std::size_t open = body.rfind('(');
    const std::string before = body.substr(0, open);
    const std::string inside = body.substr(open + 1, body.size() - open - 2);
    for (const std::string suffix : {"...", "*", "+"}) {
      if (before.size() >= suffix.size() && before.compare(before.size() - suffix.size(), suffix.size(), suffix) == 0) {
        quantifier = suffix;
        body = before.substr(0, before.size() - suffix.size());
        std::string sep = Trim(inside);
        if (sep.size() >= 2 &&((sep.front() == '"' && sep.back() == '"') ||(sep.front() == '\'' && sep.back() == '\''))) {
          sep = Unescape(std::string_view(sep).substr(1, sep.size() - 2));
        }
        separator = Trim(sep);
        break;
      }
    }
  }

  if (!quantifier.has_value()) {
    for (const std::string suffix : {"...", "*", "+", "?"}) {
      if (body.size() >= suffix.size() && body.compare(body.size() - suffix.size(), suffix.size(), suffix) == 0) {
        quantifier = suffix;
        body = body.substr(0, body.size() - suffix.size());
        break;
      }
    }
  }

  const auto colon = body.find(':');
  const std::string name = colon == std::string::npos? body: body.substr(0, colon);
  const std::string constraint = colon == std::string::npos? std::string(): Trim(body.substr(colon + 1));
  if (!IsName(name)) {
    throw MacroError("invalid capture name '" + name + "'");
  }

  PatternPtr capture = MakeCapture(name, constraint);
  if (!quantifier.has_value()) {
    return capture;
  }
  if (*quantifier == "?") {
    if (separator.has_value()) {
      throw MacroError("optional captures cannot have a repetition separator");
    }
    auto repeat = std::make_shared<PatternItem>();
    repeat->kind = PatternItem::Kind::repeat;
    repeat->item = capture;
    repeat->minCount = 0;
    repeat->maxCount = 1;
    return repeat;
  }
  auto repeat = std::make_shared<PatternItem>();
  repeat->kind = PatternItem::Kind::repeat;
  repeat->item = capture;
  repeat->minCount = *quantifier == "+"? 1: 0;
  repeat->separator = separator;
  return repeat;
}

class PatternParser {
  public:
  explicit PatternParser(std::vector<PatternToken> tokens): tokens_(std::move(tokens)) {}

  PatternPtr parse() {
    PatternPtr item = parseAlt(nullptr);
    if (index_ != tokens_.size()) {
      throw MacroError("unexpected pattern token '" + tokens_[index_].text + "'");
    }
    return item;
  }

  private:
  const PatternToken * peek() const {
    return index_ < tokens_.size()? &tokens_[index_]: nullptr;
  }

  PatternToken take() {
    if (index_ >= tokens_.size()) {
      throw MacroError("unexpected end of pattern");
    }
    return tokens_[index_++];
  }

  PatternPtr parseAlt(const std::string * stop) {
    std::vector<PatternPtr> options;
    options.push_back(parseSeq(stop));
    while (true) {
      const auto * token = peek();
      if (token == nullptr || token->quoted || token->text != "|") {
        break;
      }
      take();
      options.push_back(parseSeq(stop));
    }
    if (options.size() == 1) {
      return options.front();
    }
    return MakeAlt(std::move(options));
  }

  PatternPtr parseSeq(const std::string * stop) {
    std::vector<PatternPtr> items;
    while (true) {
      const auto * token = peek();
      if (token == nullptr) {
        break;
      }
      if (!token->quoted) {
        if (token->text == "|") {
          break;
        }
        if (stop != nullptr && token->text == *stop) {
          break;
        }
      }
      items.push_back(parseItem());
    }
    return MakeSeq(std::move(items));
  }

  PatternPtr parseItem() {
    const auto * token = peek();
    if (token == nullptr) {
      throw MacroError("unexpected end of pattern");
    }

    if (!token->quoted && token->text == "(") {
      take();
      const std::string closeToken = ")";
      PatternPtr inner = parseAlt(&closeToken);
      const auto * closing = peek();
      if (closing == nullptr || closing->quoted || closing->text != ")") {
        throw MacroError("unterminated pattern group");
      }
      take();

      const auto * quantifier = peek();
      if (
        quantifier != nullptr && !quantifier->quoted && (
          quantifier->text == "..." || quantifier->text == "*" || quantifier->text == "+" || quantifier->text == "?"
        )
      ) {
        const std::string text = quantifier->text;
        take();
        if (text == "?") {
          return MakeRepeat(std::move(inner), 0, 1);
        }
        if (text == "*") {
          return MakeRepeat(std::move(inner), 0);
        }
        if (text == "+") {
          return MakeRepeat(std::move(inner), 1);
        }
        std::optional<std::string> separator;
        const auto * maybeOpen = peek();
        if (maybeOpen != nullptr && !maybeOpen->quoted && maybeOpen->text == "(") {
          separator = parseSeparatorLiteral();
        }
        return MakeRepeat(std::move(inner), 0, -1, std::move(separator));
      }
      return inner;
    }

    if (!token->quoted &&(token->text == ")" || token->text == "|")) {
      throw MacroError("unexpected pattern token '" + token->text + "'");
    }

    take();
    if (token->quoted) {
      return MakeLiteral(token->text);
    }
    if (!token->text.empty() && token->text[0] == ':') {
      return ParseCaptureToken(token->text);
    }
    return MakeLiteral(token->text);
  }

  std::string parseSeparatorLiteral() {
    take(); // (
    const auto * token = peek();
    if (token == nullptr ||(!token->quoted &&(token->text == "(" || token->text == ")" || token->text == "|"))) {
      throw MacroError("expected a literal repetition separator");
    }
    take();
    const std::string separator = Trim(token->text);
    const auto * closing = peek();
    if (closing == nullptr || closing->quoted || closing->text != ")") {
      throw MacroError("repetition separator must be a single literal token");
    }
    take();
    if (separator.empty()) {
      throw MacroError("empty repetition separator");
    }
    return separator;
  }

  std::vector<PatternToken> tokens_;
  std::size_t index_ = 0;
};

std::vector<PatternPtr> ParsePattern(const std::string & text) {
  PatternParser parser(TokenizePattern(text));
  PatternPtr item = parser.parse();
  if (item->kind == PatternItem::Kind::seq) {
    if (item->items.empty()) {
      throw MacroError("empty pattern");
    }
    return item->items;
  }
  return {item};
}

std::vector<std::string> SplitWhitespace(const std::string & text) {
  std::vector<std::string> parts;
  std::istringstream stream(text);
  std::string part;
  while (stream >> part) {
    parts.push_back(part);
  }
  return parts;
}

Definition ParseDefinition(const std::string & content, int line, const std::string & file) {
  (void) file;
  const std::size_t arrow = FindArrow(content);
  if (arrow == std::string::npos) {
    throw MacroError("macro definition is missing '=>'", line);
  }
  const std::string left = Trim(std::string_view(content).substr(0, arrow));
  const std::string templateText = Trim(std::string_view(content).substr(arrow + 2));
  if (left.empty()) {
    throw MacroError("macro definition is missing a name", line);
  }
  if (templateText.empty()) {
    throw MacroError("macro definition has an empty template", line);
  }

  const auto nameEnd = left.find_first_of(" \t\r\n");
  const std::string name = nameEnd == std::string::npos? left: left.substr(0, nameEnd);
  if (!IsName(name)) {
    throw MacroError("invalid macro name '" + name + "'", line);
  }
  std::string rest = nameEnd == std::string::npos? std::string(): Trim(left.substr(nameEnd));

  Definition definition;
  definition.name = name;
  definition.templateText = templateText;
  definition.patternText = rest;

  if (!rest.empty() && rest.front() == '[') {
    const auto end = rest.find(']');
    if (end == std::string::npos) {
      throw MacroError("unterminated macro metadata", line);
    }
    const auto meta = Trim(std::string_view(rest).substr(1, end - 1));
    definition.patternText = Trim(rest.substr(end + 1));
    const auto parts = SplitWhitespace(meta);
    if (!parts.empty()) {
      if (kFixities.count(parts[0]) != 0) {
        definition.fixity = parts[0];
        if (parts.size() > 1) {
          definition.level = parts[1];
        }
        if (parts.size() > 2) {
          throw MacroError("metadata accepts at most a fixity and a precedence level", line);
        }
      } else if (parts.size() == 1) {
        definition.level = parts[0];
      } else {
        throw MacroError("unknown fixity '" + parts[0] + "'", line);
      }
    }
  }

  if (definition.patternText.empty()) {
    throw MacroError("macro definition has an empty pattern", line);
  }
  return definition;
}

struct TemplateTag {
  std::string name;
  std::string arg;
};

struct TemplateToken {
  bool isTag = false;
  TemplatePart part;
  TemplateTag tag;
};

std::vector<std::string> SplitComma(const std::string & text) {
  std::vector<std::string> parts;
  std::size_t start = 0;
  while (start <= text.size()) {
    const auto end = text.find(',', start);
    parts.push_back(Trim(std::string_view(text).substr(start, end == std::string::npos? std::string::npos: end - start)));
    if (end == std::string::npos) {
      break;
    }
    start = end + 1;
  }
  return parts;
}

std::string ParseCaptureReference(const std::string & text) {
  const auto value = Trim(text);
  if (value.size() < 2 || value[0] != ':' || !IsName(value.substr(1))) {
    throw MacroError("expected a :capture reference, got '" + value + "'");
  }
  return value.substr(1);
}

std::pair<std::string, bool> ParseCondition(const std::string & arg) {
  auto value = Trim(arg);
  bool negated = false;
  if (value.rfind("not ", 0) == 0) {
    negated = true;
    value = Trim(value.substr(4));
  }
  if (value.size() < 2 || value[0] != ':' || !IsName(value.substr(1))) {
    throw MacroError("template if condition must be :capture or 'not :capture'");
  }
  return {value.substr(1), negated};
}

std::vector<TemplateToken> TokenizeTemplate(const std::string & text) {
  std::vector<TemplateToken> tokens;
  std::string literal;
  std::size_t i = 0;

  auto flush = [&] {
    if (!literal.empty()) {
      TemplateToken token;
      token.part.kind = TemplatePart::Kind::text;
      token.part.text = literal;
      tokens.push_back(std::move(token));
      literal.clear();
    }
  };

  while (i < text.size()) {
    const char ch = text[i];
    if (ch == '\\') {
      if (i + 1 < text.size()) {
        const char next = text[i + 1];
        if (next == 'n') {
          literal.push_back('\n');
        } else if (next == 't') {
          literal.push_back('\t');
        } else if (next == 'r') {
          literal.push_back('\r');
        } else {
          literal.push_back(next);
        }
        i += 2;
      } else {
        literal.push_back('\\');
        ++i;
      }
      continue;
    }
    if (i + 1 < text.size() && text[i] == '{' && text[i + 1] == '%') {
      const auto end = text.find("%}", i + 2);
      if (end == std::string::npos) {
        throw MacroError("unterminated template tag");
      }
      const auto tag = Trim(std::string_view(text).substr(i + 2, end - i - 2));
      if (tag.empty()) {
        throw MacroError("empty template tag");
      }
      const auto space = tag.find_first_of(" \t\r\n");
      const std::string name = space == std::string::npos? tag: tag.substr(0, space);
      const std::string arg = space == std::string::npos? std::string(): Trim(tag.substr(space));
      flush();
      TemplateToken token;
      token.isTag = true;
      token.tag = TemplateTag{name, arg};
      tokens.push_back(std::move(token));
      i = end + 2;
      continue;
    }
    if (ch == ':' && i + 1 < text.size() &&(std::isalpha(static_cast<unsigned char>(text[i + 1])) != 0 || text[i + 1] == '_')) {
      std::size_t j = i + 1;
      while (j < text.size() &&(std::isalnum(static_cast<unsigned char>(text[j])) != 0 || text[j] == '_')) {
        ++j;
      }
      TemplatePart part;
      part.kind = TemplatePart::Kind::subst;
      part.name = text.substr(i + 1, j - i - 1);
      i = j;
      while (i < text.size() && text[i] == '|') {
        ++i;
        const std::size_t filterStart = i;
        while (i < text.size() &&(std::isalnum(static_cast<unsigned char>(text[i])) != 0 || text[i] == '_')) {
          ++i;
        }
        const std::string filterName = text.substr(filterStart, i - filterStart);
        if (filterName.empty()) {
          throw MacroError("empty template filter");
        }
        std::optional<std::string> argument;
        if (i < text.size() && text[i] == '(') {
          int depth = 1;
          ++i;
          std::string buffer;
          std::optional<char> quote;
          while (i < text.size() && depth > 0) {
            const char current = text[i];
            if (quote.has_value()) {
              buffer.push_back(current);
              if (current == '\\' && i + 1 < text.size()) {
                buffer.push_back(text[i + 1]);
                i += 2;
                continue;
              }
              if (current == *quote) {
                quote.reset();
              }
              ++i;
              continue;
            }
            if (current == '"' || current == '\'') {
              quote = current;
              buffer.push_back(current);
              ++i;
              continue;
            }
            if (current == '(') {
              ++depth;
              buffer.push_back(current);
              ++i;
              continue;
            }
            if (current == ')') {
              --depth;
              if (depth == 0) {
                ++i;
                break;
              }
              buffer.push_back(current);
              ++i;
              continue;
            }
            buffer.push_back(current);
            ++i;
          }
          if (depth != 0) {
            throw MacroError("unterminated filter argument");
          }
          std::string arg = Trim(buffer);
          if (arg.size() >= 2 &&((arg.front() == '"' && arg.back() == '"') ||(arg.front() == '\'' && arg.back() == '\''))) {
            arg = arg.substr(1, arg.size() - 2);
          }
          argument = arg;
        }
        part.filters.push_back(TemplateFilter{filterName, argument});
      }
      flush();
      TemplateToken token;
      token.part = std::move(part);
      tokens.push_back(std::move(token));
      continue;
    }
    literal.push_back(ch);
    ++i;
  }
  flush();
  return tokens;
}

Template ParseTemplateParts(
  const std::vector<TemplateToken> & tokens,
  std::size_t & index,
  const std::set<std::string> & stopTags,
  std::string & stop
);

TemplatePart ParseForTag(const std::string & arg, const std::vector<TemplateToken> & tokens, std::size_t & index) {
  const auto inPos = arg.find(" in ");
  if (inPos == std::string::npos) {
    throw MacroError("template for tag must look like 'for item in :xs' or 'for a, b in zip(:xs, :ys)'");
  }
  const auto namesText = Trim(std::string_view(arg).substr(0, inPos));
  const auto listsText = Trim(std::string_view(arg).substr(inPos + 4));
  auto names = SplitComma(namesText);
  std::vector<std::string> listNames;
  if (listsText.rfind("zip(", 0) == 0 && listsText.back() == ')') {
    const auto inside = Trim(std::string_view(listsText).substr(4, listsText.size() - 5));
    for (const auto & part : SplitComma(inside)) {
      listNames.push_back(ParseCaptureReference(part));
    }
  } else {
    listNames.push_back(ParseCaptureReference(listsText));
  }
  if (listNames.empty()) {
    throw MacroError("template for tag needs at least one capture list");
  }

  std::optional<std::string> indexName;
  std::vector<std::string> itemNames;
  if (listNames.size() == 1) {
    if (names.size() == 1) {
      itemNames = names;
    } else if (names.size() == 2) {
      indexName = names[0];
      itemNames = {names[1]};
    } else {
      throw MacroError("too many loop variables for one list");
    }
  } else {
    if (names.size() == listNames.size()) {
      itemNames = names;
    } else if (names.size() == listNames.size() + 1) {
      indexName = names[0];
      itemNames.assign(names.begin() + 1, names.end());
    } else {
      throw MacroError("loop variable count does not match zip() list count");
    }
  }

  std::string stop;
  const auto body = ParseTemplateParts(tokens, index, {"endfor"}, stop);
  if (stop != "endfor") {
    throw MacroError("unterminated {% for %} block");
  }

  TemplatePart part;
  part.kind = TemplatePart::Kind::forBlock;
  part.itemNames = std::move(itemNames);
  part.listNames = std::move(listNames);
  part.indexName = std::move(indexName);
  part.bodyTemplate = std::make_shared<Template>(body);
  return part;
}

Template ParseTemplateParts(
  const std::vector<TemplateToken> & tokens,
  std::size_t & index,
  const std::set<std::string> & stopTags,
  std::string & stop
) {
  Template result;
  while (index < tokens.size()) {
    const auto & token = tokens[index];
    if (!token.isTag) {
      result.parts.push_back(token.part);
      ++index;
      continue;
    }

    if (stopTags.count(token.tag.name) != 0) {
      stop = token.tag.name;
      ++index;
      return result;
    }

    if (token.tag.name == "if") {
      const auto[name, negated] = ParseCondition(token.tag.arg);
      ++index;
      std::string innerStop;
      auto thenTemplate = ParseTemplateParts(tokens, index, {"else", "endif"}, innerStop);
      Template elseTemplate;
      if (innerStop == "else") {
        elseTemplate = ParseTemplateParts(tokens, index, {"endif"}, innerStop);
      }
      if (innerStop != "endif") {
        throw MacroError("unterminated {% if %} block");
      }
      TemplatePart part;
      part.kind = TemplatePart::Kind::ifBlock;
      part.name = name;
      part.negated = negated;
      part.thenTemplate = std::make_shared<Template>(std::move(thenTemplate));
      part.elseTemplate = std::make_shared<Template>(std::move(elseTemplate));
      result.parts.push_back(std::move(part));
      continue;
    }

    if (token.tag.name == "for") {
      ++index;
      result.parts.push_back(ParseForTag(token.tag.arg, tokens, index));
      continue;
    }

    throw MacroError("unexpected template tag '" + token.tag.name + "'");
  }
  return result;
}

Template ParseTemplate(const std::string & text) {
  const auto tokens = TokenizeTemplate(text);
  std::size_t index = 0;
  std::string stop;
  auto result = ParseTemplateParts(tokens, index, {}, stop);
  if (!stop.empty() || index != tokens.size()) {
    throw MacroError("could not parse template");
  }
  return result;
}

std::unordered_set<std::string> CaptureNames(const std::vector<PatternPtr> & items) {
  std::unordered_set<std::string> names;
  for (const auto & item : items) {
    if (item->kind == PatternItem::Kind::capture) {
      names.insert(item->text);
    } else if (item->kind == PatternItem::Kind::repeat && item->item) {
      for (const auto & name : CaptureNames( {item->item})) {
        names.insert(name);
      }
    } else if (item->kind == PatternItem::Kind::seq || item->kind == PatternItem::Kind::alt) {
      for (const auto & name : CaptureNames(item->items)) {
        names.insert(name);
      }
    }
  }
  return names;
}

std::optional<std::set<std::string>> FirstLiteralOptions(const PatternPtr & item) {
  if (!item) {
    return std::nullopt;
  }
  if (item->kind == PatternItem::Kind::literal) {
    return std::set<std::string>{item->text};
  }
  if (item->kind == PatternItem::Kind::capture) {
    return std::nullopt;
  }
  if (item->kind == PatternItem::Kind::seq) {
    if (item->items.empty()) {
      return std::nullopt;
    }
    return FirstLiteralOptions(item->items.front());
  }
  if (item->kind == PatternItem::Kind::alt) {
    std::set<std::string> options;
    for (const auto & option : item->items) {
      const auto values = FirstLiteralOptions(option);
      if (!values.has_value()) {
        return std::nullopt;
      }
      options.insert(values->begin(), values->end());
    }
    if (options.empty()) {
      return std::nullopt;
    }
    return options;
  }
  if (item->kind == PatternItem::Kind::repeat) {
    std::set<std::string> options;
    if (item->separator.has_value()) {
      options.insert(*item->separator);
    }
    if (const auto inner = FirstLiteralOptions(item->item); inner.has_value()) {
      options.insert(inner->begin(), inner->end());
    }
    if (options.empty()) {
      return std::nullopt;
    }
    return options;
  }
  return std::nullopt;
}

std::vector<PatternPtr> FlattenPlainSeqs(const std::vector<PatternPtr> & items) {
  std::vector<PatternPtr> result;
  for (const auto & item : items) {
    if (item->kind == PatternItem::Kind::seq) {
      const auto nested = FlattenPlainSeqs(item->items);
      result.insert(result.end(), nested.begin(), nested.end());
    } else {
      result.push_back(item);
    }
  }
  return result;
}

std::vector<std::vector<PatternPtr>> ExpandLeadingAlternatives(const std::vector<PatternPtr> & input) {
  const auto items = FlattenPlainSeqs(input);
  for (std::size_t index = 0; index < items.size(); ++index) {
    const auto & item = items[index];
    if (item->kind == PatternItem::Kind::capture) {
      continue;
    }
    if (item->kind == PatternItem::Kind::alt) {
      if (FirstLiteralOptions(item).has_value()) {
        return {items};
      }
      std::vector<std::vector<PatternPtr>> expanded;
      for (const auto & option : item->items) {
        const auto optionItems = FlattenPlainSeqs( {option});
        std::vector<PatternPtr> combined;
        combined.insert(combined.end(), items.begin(), items.begin() + static_cast<std::ptrdiff_t>(index));
        combined.insert(combined.end(), optionItems.begin(), optionItems.end());
        combined.insert(combined.end(), items.begin() + static_cast<std::ptrdiff_t>(index + 1), items.end());
        const auto nested = ExpandLeadingAlternatives(combined);
        expanded.insert(expanded.end(), nested.begin(), nested.end());
      }
      return expanded;
    }
    return {items};
  }
  return {items};
}

void ConfigureCapture(PatternItem & item, int derived, const LevelTable & levels, bool isLeading) {
  if (item.kind == PatternItem::Kind::capture) {
    int constraintBp = 0;
    if (!item.constraint.empty()) {
      if (IsAllDigits(item.constraint)) {
        constraintBp = std::stoi(item.constraint);
      } else if (kBuiltinClasses.count(item.constraint) == 0) {
        constraintBp = levels.resolve(item.constraint);
      }
    }
    if (isLeading) {
      item.minBp = constraintBp;
    } else if (
      item.constraint == "expr" || item.constraint == "any" || item.constraint == "list" || item.constraint == "exprlist"
    ) {
      item.minBp = 0;
    } else {
      item.minBp = std::max(derived, constraintBp);
    }
    return;
  }
  if (item.kind == PatternItem::Kind::repeat && item.item) {
    ConfigureCapture(*item.item, derived, levels, false);
    return;
  }
  if (item.kind == PatternItem::Kind::seq || item.kind == PatternItem::Kind::alt) {
    for (auto & child : item.items) {
      ConfigureCapture(*child, derived, levels, false);
    }
  }
}
} // namespace

LevelTable::LevelTable() {
  setLevels(kDefaultLevels);
}

void LevelTable::setLevels(const std::vector<std::string> & names) {
  std::vector<std::string> cleaned;
  for (const auto & name : names) {
    const auto value = Trim(name);
    if (!value.empty()) {
      cleaned.push_back(value);
    }
  }
  if (cleaned.empty()) {
    throw MacroError("at least one precedence level is required");
  }
  order_ = cleaned;
  bp_.clear();
  for (std::size_t i = 0; i < order_.size(); ++i) {
    if (bp_.count(order_[i]) != 0) {
      throw MacroError("duplicate precedence level '" + order_[i] + "'");
    }
    bp_[order_[i]] = static_cast<int>((order_.size() - i) * 10);
  }
  atomBp_ = 0;
  for (const auto & [name, value] : bp_) {
    atomBp_ = std::max(atomBp_, value);
  }
  atomBp_ += 100;
}

int LevelTable::resolve(const std::string & level) const {
  const auto it = bp_.find(level);
  if (it != bp_.end()) {
    return it->second;
  }
  if (level == "atom") {
    return atomBp_;
  }
  throw MacroError("unknown precedence level '" + level + "'");
}

bool LevelTable::has(const std::string & level) const {
  return bp_.count(level) != 0;
}

namespace {
std::shared_ptr<
  Rule
> CompileSequence(
  const Definition & definition,
  const std::vector<PatternPtr> & items,
  const Template & templ,
  const LevelTable & levels,
  int order,
  const std::string & file,
  int line
) {
  std::size_t triggerIndex = 0;
  std::size_t leadingCount = 0;
  std::optional<std::set<std::string>> triggerOptions;
  for (std::size_t i = 0; i < items.size(); ++i) {
    if (items[i]->kind == PatternItem::Kind::capture) {
      ++leadingCount;
      continue;
    }
    if (items[i]->kind == PatternItem::Kind::repeat) {
      throw MacroError("a repetition cannot be the trigger of a macro", line);
    }
    triggerIndex = i;
    triggerOptions = FirstLiteralOptions(items[i]);
    if (!triggerOptions.has_value()) {
      throw MacroError("a macro trigger must begin with a literal token or a literal alternation", line);
    }
    break;
  }
  if (!triggerOptions.has_value()) {
    throw MacroError("macro pattern has no trigger token", line);
  }

  std::vector<PatternPtr> afterItems(items.begin() + static_cast<std::ptrdiff_t>(triggerIndex + 1), items.end());
  const bool hasAfter = !CaptureNames(afterItems).empty();

  std::string fixity;
  if (definition.fixity.has_value()) {
    fixity = *definition.fixity;
  } else if (triggerIndex == 0) {
    fixity = "prefix";
  } else {
    fixity = hasAfter? "infixl": "postfix";
  }

  if (kFixities.count(fixity) == 0) {
    throw MacroError("unknown fixity '" + fixity + "'", line);
  }
  if (fixity == "prefix" || fixity == "stmt") {
    if (triggerIndex != 0) {
      throw MacroError(fixity + " macro must start with its trigger", line);
    }
  } else {
    if (leadingCount != 1 || triggerIndex != 1) {
      throw MacroError(fixity + " macro must have exactly one leading capture", line);
    }
    if (fixity == "postfix" && hasAfter) {
      throw MacroError("postfix macro cannot have captures after its trigger", line);
    }
    if (fixity != "postfix" && !hasAfter) {
      throw MacroError(fixity + " macro needs at least one right-hand capture", line);
    }
  }

  const int bp = ResolveLevel(levels, definition.level);
  int derived = 0;
  if (fixity == "prefix") {
    derived = bp;
  } else if (fixity == "stmt") {
    derived = 0;
  } else if (fixity == "infixl" || fixity == "infixn" || fixity == "mixfix") {
    derived = bp + 1;
  } else if (fixity == "infixr") {
    derived = bp;
  }
  for (const auto & trigger : *triggerOptions) {
    if (trigger == "(" || trigger == "[" || trigger == "{") {
      derived = 0;
      break;
    }
  }

  for (std::size_t i = 0; i < items.size(); ++i) {
    ConfigureCapture(*items[i], derived, levels, i < triggerIndex);
  }

  auto rule = std::make_shared<Rule>();
  rule->name = definition.name;
  rule->fixity = fixity;
  rule->level = definition.level.value_or("0");
  rule->levelBp = bp;
  rule->pattern = items;
  rule->templ = templ;
  rule->triggers.assign(triggerOptions->begin(), triggerOptions->end());
  for (std::size_t i = 0; i < rule->triggers.size(); ++i) {
    if (i > 0) {
      rule->trigger += " | ";
    }
    rule->trigger += rule->triggers[i];
  }
  rule->triggerIndex = triggerIndex;
  for (std::size_t i = 0; i < triggerIndex; ++i) {
    if (items[i]->kind == PatternItem::Kind::capture) {
      rule->leading.push_back(items[i]->text);
    }
  }
  rule->order = order;
  rule->file = file;
  rule->line = line;
  return rule;
}

void ValidateTemplateParts(
  const Template & templ,
  const std::unordered_set<std::string> & names,
  const std::unordered_set<std::string> & locals,
  int line,
  const FilterRegistry * filters
) {
  for (const auto & part : templ.parts) {
    if (part.kind == TemplatePart::Kind::text) {
      continue;
    }
    if (part.kind == TemplatePart::Kind::subst) {
      if (names.count(part.name) == 0 && locals.count(part.name) == 0) {
        throw MacroError("template references unknown capture '" + part.name + "'", line);
      }
      for (const auto & filter : part.filters) {
        if (kFilters.count(filter.name) == 0 &&(filters == nullptr || !filters->contains(filter.name))) {
          throw MacroError("unknown template filter '" + filter.name + "'", line);
        }
        if (filter.name == "join" && !filter.argument.has_value()) {
          throw MacroError("join filter requires a separator argument", line);
        }
        if (filter.name == "expand" && filter.argument.has_value()) {
          throw MacroError("expand filter does not take an argument", line);
        }
      }
      continue;
    }
    if (part.kind == TemplatePart::Kind::ifBlock) {
      if (names.count(part.name) == 0 && locals.count(part.name) == 0) {
        throw MacroError("template condition references unknown capture '" + part.name + "'", line);
      }
      if (part.thenTemplate) {
        ValidateTemplateParts(*part.thenTemplate, names, locals, line, filters);
      }
      if (part.elseTemplate) {
        ValidateTemplateParts(*part.elseTemplate, names, locals, line, filters);
      }
      continue;
    }
    if (part.kind == TemplatePart::Kind::forBlock) {
      for (const auto & listName : part.listNames) {
        if (names.count(listName) == 0 && locals.count(listName) == 0) {
          throw MacroError("template loop references unknown capture '" + listName + "'", line);
        }
      }
      auto loopLocals = locals;
      loopLocals.insert(part.itemNames.begin(), part.itemNames.end());
      if (part.indexName.has_value()) {
        loopLocals.insert(*part.indexName);
      }
      if (part.bodyTemplate) {
        ValidateTemplateParts(*part.bodyTemplate, names, loopLocals, line, filters);
      }
    }
  }
}

void ValidateTemplate(
  const Template & templ,
  const std::unordered_set<std::string> & names,
  int line,
  const FilterRegistry * filters
) {
  ValidateTemplateParts(templ, names, {}, line, filters);
}
} // namespace

std::vector<
  std::shared_ptr<Rule>
> CompileRules(
  const std::string & content,
  Scope & scope,
  const LevelTable & levels,
  int order,
  const std::string & file,
  int line,
  const FilterRegistry * filters
) {
  (void) scope;
  const Definition definition = ParseDefinition(content, line, file);
  const auto rawItems = ParsePattern(definition.patternText);
  const auto items = FlattenPlainSeqs(rawItems);
  const auto sequences = ExpandLeadingAlternatives(items);
  const auto templ = ParseTemplate(definition.templateText);

  std::vector<std::shared_ptr<Rule>> variants;
  std::unordered_set<std::string> names;
  for (const auto & sequence : sequences) {
    auto rule = CompileSequence(definition, sequence, templ, levels, order, file, line);
    const auto captureNames = CaptureNames(rule->pattern);
    names.insert(captureNames.begin(), captureNames.end());
    variants.push_back(std::move(rule));
  }
  ValidateTemplate(templ, names, line, filters);
  return variants;
}

std::shared_ptr<
  Rule
> CompileRule(
  const std::string & content,
  Scope & scope,
  const LevelTable & levels,
  int order,
  const std::string & file,
  int line,
  const FilterRegistry * filters
) {
  auto variants = CompileRules(content, scope, levels, order, file, line, filters);
  if (variants.size() != 1) {
    throw MacroError("pattern expands to multiple macro variants; use CompileRules", line);
  }
  return std::move(variants.front());
}
} // namespace macropp
