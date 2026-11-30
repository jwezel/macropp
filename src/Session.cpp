#include "macropp/Session.hpp"
#include <fnmatch.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <unordered_set>
#include "macropp/Directives.hpp"
#include "macropp/Pratt.hpp"
#include "macropp/Template.hpp"

namespace macropp {
namespace {
struct Replacement {
  std::size_t start;
  std::size_t end;
  std::string text;
};

std::size_t PieceStart(const Piece & piece) {
  if (std::holds_alternative<CodePiece>(piece)) {
    return std::get<CodePiece>(piece).start;
  }
  return std::get<DirectivePiece>(piece).start;
}

int PieceLine(const Piece & piece) {
  if (std::holds_alternative<CodePiece>(piece)) {
    return std::get<CodePiece>(piece).line;
  }
  return std::get<DirectivePiece>(piece).line;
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

std::vector<std::string> ParseLevelNames(const std::string & text) {
  std::vector<std::string> names;
  if (text.find('>') != std::string::npos) {
    std::size_t start = 0;
    while (start <= text.size()) {
      const auto end = text.find('>', start);
      const auto part = Trim(std::string_view(text).substr(start, end == std::string::npos? std::string::npos: end - start));
      if (!part.empty()) {
        names.push_back(part);
      }
      if (end == std::string::npos) {
        break;
      }
      start = end + 1;
    }
    return names;
  }

  std::string normalized = text;
  std::replace(normalized.begin(), normalized.end(), ',', ' ');
  std::istringstream stream(normalized);
  std::string part;
  while (stream >> part) {
    names.push_back(part);
  }
  return names;
}

void LiteralTexts(const PatternPtr & item, std::vector<std::string> & out) {
  if (!item) {
    return;
  }
  if (item->kind == PatternItem::Kind::literal) {
    out.push_back(item->text);
    return;
  }
  if (item->kind == PatternItem::Kind::repeat) {
    if (item->separator.has_value()) {
      out.push_back(*item->separator);
    }
    LiteralTexts(item->item, out);
    return;
  }
  if (item->kind == PatternItem::Kind::seq || item->kind == PatternItem::Kind::alt) {
    for (const auto & child : item->items) {
      LiteralTexts(child, out);
    }
  }
}

void CollectMacroNodes(const NodePtr & node, std::vector<NodePtr> & out) {
  if (!node) {
    return;
  }
  if (node->kind == Node::Kind::rule) {
    out.push_back(node);
    return;
  }
  if (node->kind == Node::Kind::group && node->inner) {
    CollectMacroNodes(node->inner, out);
    return;
  }
  if (node->kind == Node::Kind::list) {
    for (const auto & child : node->children) {
      CollectMacroNodes(child, out);
    }
  }
}
} // namespace

Session::Session(
  const LexerProfile & profile,
  bool allowShadow,
  bool keepDirectives,
  bool expandBlocks,
  int expandDepth,
  bool expandFixpoint,
  std::unordered_map<std::string, LexerProfile> profiles
):
  profile_(profile),
  allowShadow_(allowShadow),
  keepDirectives_(keepDirectives),
  expandBlocks_(expandBlocks),
  expandDepth_(expandDepth),
  expandFixpoint_(expandFixpoint),
  profiles_(std::move(profiles))
{
  profiles_.emplace("c_like", CLikeProfile());
  profiles_.emplace("raw_c_like", RawCLikeProfile());
  profiles_.emplace("python", PythonProfile());
  profiles_.emplace("python_indent", PythonIndentProfile());
  profiles_.emplace("json", JsonProfile());
  profiles_[profile.name] = profile;
  profileStack_.push_back(profile);
  indentStack_.push_back(IndentState{});
  scopeFrame root;
  root.scope = std::make_unique<Scope>();
  stack_.push_back(std::move(root));
}

Scope * Session::currentScope() {
  return stack_.back().scope.get();
}

const Scope * Session::currentScope() const {
  return stack_.back().scope.get();
}

const LexerProfile & Session::currentProfile() const {
  return profileStack_.back();
}

bool Session::matchesFile(const Rule & rule) const {
  if (rule.files.empty() || currentPath_.empty()) {
    return true;
  }
  const std::string name = std::filesystem::path(currentPath_).filename().string();
  return fnmatch(rule.files.c_str(), currentPath_.c_str(), 0) == 0 || fnmatch(rule.files.c_str(), name.c_str(), 0) == 0;
}

void Session::openBlock(const DirectivePiece & directive) {
  const std::string previousProfile = currentProfile().name;
  LexerProfile nextProfile = currentProfile();
  const auto profileIt = directive.metadata.find("profile");
  if (profileIt != directive.metadata.end()) {
    const auto found = profiles_.find(profileIt->second);
    if (found == profiles_.end()) {
      throw MacroError("unknown lexer profile '" + profileIt->second + "' in block", directive.line);
    }
    nextProfile = found->second;
  }
  const bool profileChanged = nextProfile.name != previousProfile;
  scopeFrame frame;
  frame.scope = std::make_unique<Scope>(currentScope());
  frame.metadata = directive.metadata;
  stack_.push_back(std::move(frame));
  profileStack_.push_back(std::move(nextProfile));
  indentStack_.push_back(profileChanged? IndentState{}: indentStack_.back());
}

void Session::closeBlock(
  const DirectivePiece & directive,
  std::size_t exportActivation,
  std::vector<std::shared_ptr<Rule>> * regionRules
) {
  if (stack_.size() == 1) {
    throw MacroError("unmatched macro block close", directive.line);
  }
  scopeFrame frame = std::move(stack_.back());
  stack_.pop_back();
  if (profileStack_.size() > 1) {
    profileStack_.pop_back();
  }
  if (indentStack_.size() > 1) {
    indentStack_.pop_back();
  }

  const bool exported = frame.metadata.count("export") != 0 && frame.metadata.at("export") == "true";
  if (regionRules != nullptr) {
    for (const auto & [name, variants] : frame.scope->groups()) {
      (void) name;
      for (const auto & rule : variants) {
        rule->deactivationOffset = exportActivation;
      }
    }
  }

  if (exported) {
    const int parentDepth = static_cast<int>(stack_.size()) - 1;
    for (const auto & [name, variants] : frame.scope->groups()) {
      (void) name;
      std::vector<std::shared_ptr<Rule>> copies;
      const int exportOrder = order_++;
      for (const auto & rule : variants) {
        auto copy = std::make_shared<Rule>(*rule);
        copy->activationOffset = exportActivation;
        copy->deactivationOffset = std::numeric_limits<std::size_t>::max();
        copy->scopeDepth = parentDepth;
        copy->order = exportOrder;
        copies.push_back(copy);
      }
      currentScope()->addVariants(copies, true);
      if (regionRules != nullptr) {
        regionRules->insert(regionRules->end(), copies.begin(), copies.end());
      }
    }
  }
}

void Session::addRule(std::shared_ptr<Rule> rule) {
  currentScope()->addRule(std::move(rule), allowShadow_);
  ++order_;
}

void Session::addVariants(std::vector<std::shared_ptr<Rule>> rules) {
  currentScope()->addVariants(std::move(rules), allowShadow_);
  ++order_;
}

void Session::validateRuleTokens(const Rule & rule) const {
  std::vector<std::string> literals;
  for (const auto & item : rule.pattern) {
    LiteralTexts(item, literals);
  }
  for (const auto & literal : literals) {
    const auto tokens = Lex(literal, currentProfile());
    std::vector<Token> nonEof;
    for (const auto & token : tokens) {
      if (token.kind != TokenKind::eof) {
        nonEof.push_back(token);
      }
    }
    if (nonEof.size() != 1 || nonEof.front().text != literal) {
      throw
        MacroError(
          "pattern literal '" + literal + "' is not a single token in profile '" + currentProfile().name + "'",
          rule.line
        );
    }
  }
}

std::vector<std::shared_ptr<Rule>> Session::visibleRules() const {
  std::unordered_set<std::string> seen;
  std::vector<std::shared_ptr<Rule>> result;
  for (auto it = stack_.rbegin(); it != stack_.rend(); ++it) {
    for (const auto & [name, variants] : it->scope->groups()) {
      if (seen.count(name) != 0) {
        continue;
      }
      seen.insert(name);
      for (const auto & rule : variants) {
        if (matchesFile(*rule)) {
          result.push_back(rule);
        }
      }
    }
  }
  return result;
}

std::vector<std::shared_ptr<Rule>> Session::allRules() const {
  std::vector<std::shared_ptr<Rule>> result;
  for (const auto & frame : stack_) {
    for (const auto & rule : frame.scope->rules()) {
      result.push_back(rule);
    }
  }
  return result;
}

const LexerProfile * Session::profileByName(const std::string & name) const {
  for (auto it = profileStack_.rbegin(); it != profileStack_.rend(); ++it) {
    if (it->name == name) {
      return & *it;
    }
  }
  if (profile_.name == name) {
    return &profile_;
  }
  const auto found = profiles_.find(name);
  if (found != profiles_.end()) {
    return &found->second;
  }
  return nullptr;
}

std::string Session::rewriteExpanded(
  const std::string & text,
  std::size_t start,
  std::size_t end,
  const std::vector<ProfileSegment> & segments,
  const std::vector<std::shared_ptr<Rule>> & rules,
  int baseLine,
  int expandDepth
) {
  if (end > text.size()) {
    end = text.size();
  }
  if (start > end) {
    start = end;
  }

  std::vector<Token> tokens;
  std::vector<ProfileSegment> localSegments;
  std::unordered_map<std::string, IndentState> indentStates;
  bool lexedAny = false;
  int cursorLine = baseLine;
  std::size_t cursor = start;
  for (const auto & segment : segments) {
    const std::size_t segmentStart = std::max(segment.start, start);
    const std::size_t segmentEnd = std::min(segment.end, end);
    if (segmentStart >= segmentEnd) {
      continue;
    }
    for (; cursor < segmentStart; ++cursor) {
      if (text[cursor] == '\n') {
        ++cursorLine;
      }
    }
    const LexerProfile * profile = profileByName(segment.profile);
    if (profile == nullptr) {
      profile = &currentProfile();
    }
    auto & indentState = indentStates[profile->name];
    const std::string_view segmentText = std::string_view(text).substr(segmentStart, segmentEnd - segmentStart);
    auto lexed = Lex(segmentText, *profile, cursorLine, &indentState);
    for (auto & token : lexed) {
      if (token.kind == TokenKind::eof) {
        continue;
      }
      token.span.start += segmentStart - start;
      token.span.end += segmentStart - start;
      tokens.push_back(std::move(token));
    }
    localSegments.push_back(ProfileSegment{segmentStart - start, segmentEnd - start, profile->name});
    lexedAny = true;
  }

  if (!lexedAny) {
    const LexerProfile & activeProfile = currentProfile();
    auto lexed = Lex(std::string_view(text).substr(start, end - start), activeProfile, baseLine, &indentStack_.back());
    for (auto & token : lexed) {
      if (token.kind == TokenKind::eof) {
        continue;
      }
      tokens.push_back(std::move(token));
    }
    localSegments.push_back(ProfileSegment{0, end - start, activeProfile.name});
  }

  Span eofSpan{end - start, end - start, baseLine, 1};
  if (!tokens.empty()) {
    eofSpan.line = tokens.back().span.line;
  }
  tokens.push_back(Token{TokenKind::eof, std::string(), eofSpan});
  return rewriteTokens(text.substr(start, end - start), std::move(tokens), rules, expandDepth, true, localSegments);
}

std::string Session::rewriteTokens(
  const std::string & text,
  std::vector<Token> tokens,
  const std::vector<std::shared_ptr<Rule>> & rules,
  int expandDepth,
  bool ignoreActivation,
  const std::vector<ProfileSegment> & segments
) {
  Parser parser(tokens, rules, levels_, text, ignoreActivation);

  ExpandCallback expand;
  expand = [&](const NodePtr & node, int depth) -> std::string {
    const int totalDepth = expandDepth + depth;
    if (totalDepth > expandDepth_) {
      throw MacroError("recursive block expansion exceeded the maximum depth");
    }
    if (!node || node->kind != Node::Kind::group) {
      return Render(node, text, levels_, 0, expand, false, &filters_);
    }

    std::size_t innerStart = 0;
    std::size_t innerEnd = 0;
    std::string openText;
    std::string closeText;
    if (node->raw.has_value()) {
      openText = node->openToken.text;
      closeText = node->closeToken.text;
      if (!openText.empty() && !closeText.empty() && node->raw->size() >= 2) {
        innerStart = node->span.start + 1;
        innerEnd = node->span.start + node->raw->size() - 1;
      } else {
        innerStart = node->span.start;
        innerEnd = node->span.start + node->raw->size();
      }
    } else if (node->inner && !node->openToken.text.empty() && !node->closeToken.text.empty()) {
      openText = node->openToken.text;
      closeText = node->closeToken.text;
      innerStart = node->openToken.span.end;
      innerEnd = node->closeToken.span.start;
    } else {
      return Render(node, text, levels_, 0, expand, false, &filters_);
    }
    if (innerEnd < innerStart) {
      innerEnd = innerStart;
    }
    const std::string inner = text.substr(innerStart, innerEnd - innerStart);

    std::string expanded = rewriteExpanded(text, innerStart, innerEnd, segments, rules, node->span.line, totalDepth + 1);
    if (expandFixpoint_ && expanded != inner) {
      std::set<std::string> seen{inner};
      for (int iteration = 0; iteration < expandDepth_; ++iteration) {
        if (!seen.insert(expanded).second) {
          break;
        }
        std::vector<ProfileSegment> nextSegments;
        if (!expanded.empty()) {
          nextSegments.push_back(ProfileSegment{0, expanded.size(), currentProfile().name});
        }
        std::string next = rewriteExpanded(expanded, 0, expanded.size(), nextSegments, rules, node->span.line, totalDepth + 1);
        if (next == expanded) {
          break;
        }
        expanded = std::move(next);
      }
    }
    return openText + expanded + closeText;
  };

  std::vector<Replacement> replacements;

  std::size_t pos = 0;
  while (pos < tokens.size() && tokens[pos].kind != TokenKind::eof) {
    parser.setPosition(pos);
    NodePtr node = parser.tryParseExpression(0);
    if (!node || parser.position() <= pos) {
      ++pos;
      continue;
    }

    std::vector<NodePtr> macroNodes;
    CollectMacroNodes(node, macroNodes);
    if (!macroNodes.empty()) {
      for (const auto & macroNode : macroNodes) {
        replacements.push_back(
          Replacement{
            macroNode->span.start,
            macroNode->span.end,
            Render(macroNode, text, levels_, 0, expand, expandBlocks_, &filters_)
          }
        );
      }
      pos = parser.position();
    } else {
      ++pos;
    }
  }

  if (replacements.empty()) {
    return text;
  }
  std::sort(
    replacements.begin(),
    replacements.end(),
    [](const auto & lhs, const auto & rhs) {
      if (lhs.start != rhs.start) {
        return lhs.start < rhs.start;
      }
      return lhs.end < rhs.end;
    }
  );

  std::string result;
  std::size_t last = 0;
  for (const auto & replacement : replacements) {
    if (replacement.start < last) {
      continue;
    }
    result += text.substr(last, replacement.start - last);
    result += replacement.text;
    last = replacement.end;
  }
  result += text.substr(last);
  return result;
}

void Session::processRegion(const std::vector<Piece> & region, const std::string & path, std::string & output) {
  if (region.empty()) {
    return;
  }
  const std::size_t regionStart = PieceStart(region.front());
  const int regionLine = PieceLine(region.front());
  std::string regionText;
  std::vector<std::shared_ptr<Rule>> regionRules = visibleRules();
  std::vector<Token> tokens;
  std::vector<ProfileSegment> segments;

  for (const auto & piece : region) {
    if (std::holds_alternative<CodePiece>(piece)) {
      const auto & code = std::get<CodePiece>(piece);
      const std::size_t offset = regionText.size();
      regionText += code.text;
      const std::string profileName = currentProfile().name;
      if (!code.text.empty()) {
        segments.push_back(ProfileSegment{offset, offset + code.text.size(), profileName});
      }
      auto lexed = Lex(code.text, currentProfile(), code.line, &indentStack_.back());
      for (auto & token : lexed) {
        if (token.kind == TokenKind::eof) {
          continue;
        }
        token.span.start += offset;
        token.span.end += offset;
        tokens.push_back(std::move(token));
      }
      continue;
    }

    const auto & directive = std::get<DirectivePiece>(piece);
    switch (directive.kind) {
      case DirectivePiece::Kind::blank:
      regionText += keepDirectives_? directive.original: directive.blank;
      break;

      case DirectivePiece::Kind::levels:
      levels_.setLevels(ParseLevelNames(directive.content));
      regionText += keepDirectives_? directive.original: directive.blank;
      break;

      case DirectivePiece::Kind::rule: {
        try {
          auto rules = CompileRules(directive.content, *currentScope(), levels_, order_, path, directive.line, &filters_);
          for (auto & rule : rules) {
            if (stack_.back().metadata.count("files") != 0) {
              rule->files = stack_.back().metadata.at("files");
            }
            validateRuleTokens(*rule);
            rule->activationOffset =(directive.start - regionStart) + directive.blank.size();
            rule->deactivationOffset = std::numeric_limits<std::size_t>::max();
            rule->scopeDepth = static_cast<int>(stack_.size()) - 1;
            regionRules.push_back(rule);
          }
          addVariants(rules);
        } catch (const MacroError & error) {
          if (error.line() == 0) {
            throw MacroError(error.what(), directive.line);
          }
          throw;
        }
        regionText += keepDirectives_? directive.original: directive.blank;
        break;
      }

      case DirectivePiece::Kind::blockOpen:
      openBlock(directive);
      regionText += keepDirectives_? directive.original: directive.blank;
      break;

      case DirectivePiece::Kind::blockClose:
      closeBlock(directive,(directive.start - regionStart) + directive.blank.size(), &regionRules);
      regionText += keepDirectives_? directive.original: directive.blank;
      break;
    }
  }

  Span eofSpan{regionText.size(), regionText.size(), regionLine, 1};
  if (!tokens.empty()) {
    eofSpan.line = tokens.back().span.line;
  }
  tokens.push_back(Token{TokenKind::eof, std::string(), eofSpan});
  output += rewriteTokens(regionText, std::move(tokens), regionRules, 0, false, segments);
  for (const auto & [name, variants] : currentScope()->groups()) {
    (void) name;
    for (const auto & rule : variants) {
      rule->activationOffset = 0;
      rule->deactivationOffset = std::numeric_limits<std::size_t>::max();
    }
  }
}

std::string Session::process(const std::string & source, const std::string & path) {
  currentPath_ = path;
  const auto pieces = ScanDirectives(source, profile_, profiles_);
  std::string output;
  std::vector<Piece> region;

  auto flushRegion = [&] {
    if (!region.empty()) {
      processRegion(region, path, output);
      region.clear();
    }
  };

  std::vector<std::optional<std::size_t>> matchingClose(pieces.size());
  std::vector<std::size_t> openStack;
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    if (std::holds_alternative<CodePiece>(pieces[i])) {
      continue;
    }
    const auto & directive = std::get<DirectivePiece>(pieces[i]);
    if (directive.kind == DirectivePiece::Kind::blockOpen) {
      openStack.push_back(i);
    } else if (directive.kind == DirectivePiece::Kind::blockClose && !openStack.empty()) {
      matchingClose[openStack.back()] = i;
      openStack.pop_back();
    }
  }

  std::size_t index = 0;
  while (index < pieces.size()) {
    const auto & piece = pieces[index];
    if (std::holds_alternative<CodePiece>(piece)) {
      region.push_back(piece);
      ++index;
      continue;
    }

    const auto & directive = std::get<DirectivePiece>(piece);
    if (
      directive.kind == DirectivePiece::Kind::rule
        || directive.kind == DirectivePiece::Kind::levels
        || directive.kind == DirectivePiece::Kind::blank
    ) {
      region.push_back(piece);
      ++index;
      continue;
    }

    if (directive.kind == DirectivePiece::Kind::blockOpen) {
      const auto close = matchingClose[index];
      const bool mergeable = close.has_value();
      if (mergeable) {
        for (std::size_t nested = index; nested <= *close; ++nested) {
          region.push_back(pieces[nested]);
        }
        index = *close + 1;
        continue;
      }
      flushRegion();
      openBlock(directive);
      output += keepDirectives_? directive.original: directive.blank;
      ++index;
      continue;
    }

    if (directive.kind == DirectivePiece::Kind::blockClose) {
      flushRegion();
      closeBlock(directive, 0, nullptr);
      output += keepDirectives_? directive.original: directive.blank;
      ++index;
      continue;
    }
    ++index;
  }
  flushRegion();

  if (stack_.size() != 1 || profileStack_.size() != 1) {
    throw MacroError("unterminated macro block");
  }
  indentStack_.assign(1, IndentState{});
  return output;
}

void Session::registerFilter(std::string name, FilterCallback callback) {
  filters_.add(std::move(name), std::move(callback));
}

void Session::loadMacroFile(const std::string & path) {
  std::ifstream stream(path);
  if (!stream) {
    throw MacroError("could not open macro file '" + path + "'");
  }
  std::ostringstream buffer;
  buffer << stream.rdbuf();
  const std::string text = buffer.str();

  std::istringstream lines(text);
  std::string line;
  bool hasDirectives = false;
  while (std::getline(lines, line)) {
    const auto trimmed = Trim(line);
    if (trimmed.rfind(currentProfile().directivePrefix, 0) == 0) {
      hasDirectives = true;
      break;
    }
  }

  if (hasDirectives) {
    process(text, path);
    return;
  }
  loadDefinitions(text, path);
}

void Session::loadDefinitions(const std::string & text, const std::string & path) {
  std::istringstream stream(text);
  std::string rawLine;
  int lineNo = 1;
  while (std::getline(stream, rawLine)) {
    const auto line = Trim(rawLine);
    if (line.empty() || line[0] == '#' || line.rfind("//", 0) == 0) {
      ++lineNo;
      continue;
    }
    if (line.rfind("levels", 0) == 0) {
      levels_.setLevels(ParseLevelNames(Trim(line.substr(6))));
      ++lineNo;
      continue;
    }
    if (line == "{") {
      scopeFrame frame;
      frame.scope = std::make_unique<Scope>(currentScope());
      stack_.push_back(std::move(frame));
      profileStack_.push_back(currentProfile());
      indentStack_.push_back(indentStack_.back());
      ++lineNo;
      continue;
    }
    if (line == "}") {
      if (stack_.size() == 1) {
        throw MacroError("unmatched macro block close", lineNo);
      }
      scopeFrame frame = std::move(stack_.back());
      stack_.pop_back();
      if (profileStack_.size() > 1) {
        profileStack_.pop_back();
      }
      if (indentStack_.size() > 1) {
        indentStack_.pop_back();
      }
      if (frame.metadata.count("export") != 0 && frame.metadata.at("export") == "true") {
        for (const auto & [name, variants] : frame.scope->groups()) {
          (void) name;
          currentScope()->addVariants(variants, true);
        }
      }
      ++lineNo;
      continue;
    }

    try {
      auto rules = CompileRules(line, *currentScope(), levels_, order_, path, lineNo, &filters_);
      for (auto & rule : rules) {
        validateRuleTokens(*rule);
        rule->scopeDepth = static_cast<int>(stack_.size()) - 1;
      }
      addVariants(std::move(rules));
    } catch (const MacroError & error) {
      if (error.line() == 0) {
        throw MacroError(error.what(), lineNo);
      }
      throw;
    }
    ++lineNo;
  }
  if (stack_.size() != 1 || profileStack_.size() != 1) {
    throw MacroError("unterminated macro block");
  }
  indentStack_.assign(1, IndentState{});
}
} // namespace macropp
