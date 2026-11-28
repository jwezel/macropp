#include "macropp/Pratt.hpp"
#include <algorithm>
#include <optional>
#include <unordered_map>

namespace macropp {
namespace {
struct MatchFail {};

Span Merge(Span lhs, Span rhs) {
  return Span{std::min(lhs.start, rhs.start), std::max(lhs.end, rhs.end), lhs.line, lhs.column,};
}

NodePtr MakeTokenNode(const Token & token, int atomBp) {
  auto node = std::make_shared<Node>();
  node->kind = Node::Kind::token;
  node->span = token.span;
  node->precedence = atomBp;
  node->token = token;
  return node;
}

NodePtr MakeList(std::vector<NodePtr> children, Span span, int atomBp) {
  auto node = std::make_shared<Node>();
  node->kind = Node::Kind::list;
  node->span = span;
  node->precedence = atomBp;
  node->children = std::move(children);
  return node;
}

std::unordered_set<std::string> CaptureNames(const PatternPtr & item) {
  std::unordered_set<std::string> names;
  if (!item) {
    return names;
  }
  switch (item->kind) {
    case PatternItem::Kind::capture:
    names.insert(item->text);
    break;

    case PatternItem::Kind::repeat:
    for (const auto & name : CaptureNames(item->item)) {
      names.insert(name);
    }
    break;

    case PatternItem::Kind::seq:
    case PatternItem::Kind::alt:
    for (const auto & child : item->items) {
      for (const auto & name : CaptureNames(child)) {
        names.insert(name);
      }
    }
    break;

    default:
    break;
  }
  return names;
}

TokenKind KindForClass(const std::string & constraint) {
  if (constraint == "ident") {
    return TokenKind::ident;
  }
  if (constraint == "number") {
    return TokenKind::number;
  }
  if (constraint == "string") {
    return TokenKind::string;
  }
  if (constraint == "punct") {
    return TokenKind::punct;
  }
  if (constraint == "op") {
    return TokenKind::op;
  }
  return TokenKind::eof;
}
} // namespace

Parser::Parser(
  std::vector<Token> tokens,
  std::vector<std::shared_ptr<Rule>> rules,
  const LevelTable & levels,
  std::string source,
  bool ignoreActivation
):
  tokens_(std::move(tokens)),
  rules_(std::move(rules)),
  levels_(levels),
  source_(std::move(source)),
  ignoreActivation_(ignoreActivation)
{
  for (const auto & rule : rules_) {
    auto & target =(rule->fixity == "prefix" || rule->fixity == "stmt")? prefixRules_: infixRules_;
    if (rule->triggers.empty()) {
      target[rule->trigger].push_back(rule);
    } else {
      for (const auto & trigger : rule->triggers) {
        target[trigger].push_back(rule);
      }
    }
  }

  auto sortRules = [](auto & rulesByTrigger) {
    for (auto & [trigger, candidates] : rulesByTrigger) {
      (void) trigger;
      std::sort(
        candidates.begin(),
        candidates.end(),
        [](const auto & lhs, const auto & rhs) {
          if (lhs->scopeDepth != rhs->scopeDepth) {
            return lhs->scopeDepth > rhs->scopeDepth;
          }
          return lhs->order > rhs->order;
        }
      );
    }
  };
  sortRules(prefixRules_);
  sortRules(infixRules_);
}

const Token & Parser::peek() const {
  return tokens_[pos_];
}

Token Parser::consume() {
  if (tokens_[pos_].kind == TokenKind::eof) {
    throw MatchFail{};
  }
  return tokens_[pos_++];
}

void Parser::expect(const std::string & text) {
  if (peek().text != text) {
    throw MatchFail{};
  }
  consume();
}

NodePtr Parser::parseExpression(int minBp, const std::unordered_set<std::string> & stops) {
  if (stops.count(peek().text) != 0) {
    throw MatchFail{};
  }
  NodePtr left = parsePrefix(minBp, stops);
  while (true) {
    const Token & token = peek();
    if (token.kind == TokenKind::eof || stops.count(token.text) != 0) {
      break;
    }
    NodePtr node = tryInfix(left, minBp, stops);
    if (!node) {
      break;
    }
    left = std::move(node);
  }
  return left;
}

NodePtr Parser::tryParseExpression(int minBp) {
  try {
    return parseExpression(minBp);
  } catch (const MatchFail &) {
    return nullptr;
  }
}

NodePtr Parser::parsePrefix(int minBp, const std::unordered_set<std::string> & stops) {
  if (peek().kind == TokenKind::eof) {
    throw MatchFail{};
  }
  const auto it = prefixRules_.find(peek().text);
  if (it != prefixRules_.end()) {
    for (const auto & rule : it->second) {
      if (rule->levelBp < minBp || !ruleVisible(*rule, peek().span.start)) {
        continue;
      }
      const std::size_t mark = pos_;
      try {
        return applyRule(rule, nullptr, stops);
      } catch (const MatchFail &) {
        pos_ = mark;
      }
    }
  }
  return parseAtom(stops);
}

NodePtr Parser::parseAtom(const std::unordered_set<std::string> & stops) {
  const Token & token = peek();
  if (token.kind == TokenKind::eof) {
    throw MatchFail{};
  }

  if (token.text == "(") {
    const Token open = consume();
    NodePtr inner;
    if (peek().text != ")") {
      auto innerStops = stops;
      innerStops.insert(")");
      inner = parseExpression(0, innerStops);
    }
    const Token close = consume();
    auto node = std::make_shared<Node>();
    node->kind = Node::Kind::group;
    node->span = Merge(open.span, close.span);
    node->precedence = levels_.atomBp();
    node->openToken = open;
    node->closeToken = close;
    node->inner = inner;
    return node;
  }

  if (token.text == "[") {
    const Token open = consume();
    NodePtr inner;
    if (peek().text != "]") {
      auto innerStops = stops;
      innerStops.insert("]");
      inner = parseExpression(0, innerStops);
    }
    const Token close = consume();
    auto node = std::make_shared<Node>();
    node->kind = Node::Kind::group;
    node->span = Merge(open.span, close.span);
    node->precedence = levels_.atomBp();
    node->openToken = open;
    node->closeToken = close;
    node->inner = inner;
    return node;
  }

  return MakeTokenNode(consume(), levels_.atomBp());
}

NodePtr Parser::tryInfix(const NodePtr & left, int minBp, const std::unordered_set<std::string> & stops) {
  const auto it = infixRules_.find(peek().text);
  if (it == infixRules_.end()) {
    return nullptr;
  }
  for (const auto & rule : it->second) {
    if (rule->levelBp < minBp || !ruleVisible(*rule, peek().span.start)) {
      continue;
    }
    if (
      rule->fixity == "infixn"
        && left->kind == Node::Kind::rule
        && left->rule != nullptr
        && left->rule->fixity == "infixn"
        && left->rule->levelBp == rule->levelBp
    ) {
      throw MacroError("non-associative operator '" + rule->name + "' cannot be chained", peek().span.line, peek().span.column);
    }
    const std::size_t mark = pos_;
    try {
      return applyRule(rule, left, stops);
    } catch (const MatchFail &) {
      pos_ = mark;
    }
  }
  return nullptr;
}

void Parser::validateLeading(const PatternPtr & capture, const NodePtr & left) {
  if (!capture || capture->kind != PatternItem::Kind::capture) {
    return;
  }
  const TokenKind expected = KindForClass(capture->constraint);
  if (expected != TokenKind::eof) {
    if (left->kind != Node::Kind::token || left->token.kind != expected) {
      throw MatchFail{};
    }
    return;
  }
  if (capture->minBp > 0 && left->precedence < capture->minBp) {
    throw MatchFail{};
  }
}

NodePtr Parser::applyRule(
  const std::shared_ptr<Rule> & rule,
  const NodePtr & left,
  const std::unordered_set<std::string> & outerStops
) {
  const std::size_t startPos = pos_;
  const Token startToken = tokens_[startPos];
  std::unordered_map<std::string, NodePtr> captures;
  std::size_t startIndex = 0;
  Span startSpan = startToken.span;

  if (rule->fixity == "prefix" || rule->fixity == "stmt") {
    startIndex = 0;
  } else {
    if (!left) {
      throw MatchFail{};
    }
    for (std::size_t i = 0; i < rule->triggerIndex; ++i) {
      const auto & capture = rule->pattern[i];
      if (capture->kind == PatternItem::Kind::capture) {
        captures[capture->text] = left;
        validateLeading(capture, left);
      }
    }
    startIndex = rule->triggerIndex;
    startSpan = left->span;
  }

  matchSequence(rule->pattern, startIndex, captures, outerStops);

  const Token lastToken = pos_ > startPos? tokens_[pos_ - 1]: startToken;
  auto node = std::make_shared<Node>();
  node->kind = Node::Kind::rule;
  node->span = Merge(startSpan, lastToken.span);
  node->precedence = rule->levelBp;
  node->rule = rule.get();
  node->captures = std::move(captures);
  return node;
}

void Parser::matchSequence(
  const std::vector<PatternPtr> & items,
  std::size_t index,
  std::unordered_map<std::string, NodePtr> & binding,
  const std::unordered_set<std::string> & outerStops
) {
  matchSequenceAt(items, index, binding, outerStops);
}

void Parser::matchSequenceAt(
  const std::vector<PatternPtr> & items,
  std::size_t index,
  std::unordered_map<std::string, NodePtr> & binding,
  const std::unordered_set<std::string> & outerStops
) {
  if (index >= items.size()) {
    return;
  }
  const auto & item = items[index];
  auto stops = outerStops;
  if (index + 1 < items.size() && items[index + 1]->kind == PatternItem::Kind::literal) {
    stops.insert(items[index + 1]->text);
  }

  if (item->kind == PatternItem::Kind::repeat) {
    const bool includeSeparatorStops = index + 1 < items.size() && items[index + 1]->kind != PatternItem::Kind::literal;
    if (!item->separator.has_value() || includeSeparatorStops) {
      matchRepeatWithRest(item, items, index, binding, stops, outerStops, includeSeparatorStops);
      return;
    }
  }

  matchItem(item, binding, stops);
  matchSequenceAt(items, index + 1, binding, outerStops);
}

void Parser::matchItem(
  const PatternPtr & item,
  std::unordered_map<std::string, NodePtr> & binding,
  const std::unordered_set<std::string> & stops
) {
  switch (item->kind) {
    case PatternItem::Kind::literal:
    expect(item->text);
    return;

    case PatternItem::Kind::capture:
    binding[item->text] = parseCaptureValue(item, stops);
    return;

    case PatternItem::Kind::repeat:
    matchRepeat(item, binding, stops);
    return;

    case PatternItem::Kind::seq:
    matchSequence(item->items, 0, binding, stops);
    return;

    case PatternItem::Kind::alt: {
      const std::size_t mark = pos_;
      for (const auto & option : item->items) {
        pos_ = mark;
        auto trial = binding;
        try {
          matchItem(option, trial, stops);
          binding = std::move(trial);
          return;
        } catch (const MatchFail &) {
          continue;
        }
      }
      pos_ = mark;
      throw MatchFail{};
    }
  }
}

Span Parser::spanAt(std::size_t pos) const {
  if (pos < tokens_.size()) {
    return tokens_[pos].span;
  }
  return tokens_.back().span;
}

bool Parser::ruleVisible(const Rule & rule, std::size_t pos) {
  if (ignoreActivation_) {
    return true;
  }
  if (rule.activationOffset > pos || pos >= rule.deactivationOffset) {
    return false;
  }
  if (visibilityComputed_.count(pos) == 0) {
    auto & depths = visibilityCache_[pos];
    for (const auto & candidate : rules_) {
      if (candidate->activationOffset > pos || pos >= candidate->deactivationOffset) {
        continue;
      }
      const std::pair<int, int> priority{candidate->scopeDepth, candidate->order};
      auto & best = depths[candidate->name];
      if (priority > best) {
        best = priority;
      }
    }
    visibilityComputed_.insert(pos);
  }
  const auto found = visibilityCache_[pos].find(rule.name);
  return found != visibilityCache_[pos].end() && found->second == std::pair<int, int>{rule.scopeDepth, rule.order};
}

std::vector<
  Parser::repeatSnapshot
> Parser::collectRepeatSnapshots(
  const PatternPtr & repeat,
  const std::unordered_set<std::string> & stops,
  bool includeSeparatorStops
) {
  const std::size_t startPos = pos_;
  std::vector<repeatSnapshot> snapshots;
  if (repeat->minCount == 0) {
    snapshots.push_back(repeatSnapshot{startPos, {}});
  }

  std::vector<std::unordered_map<std::string, NodePtr>> iterations;
  std::optional<std::size_t> pendingSeparator;

  while (repeat->maxCount < 0 || static_cast<int>(iterations.size()) < repeat->maxCount) {
    const std::size_t mark = pos_;
    std::unordered_map<std::string, NodePtr> iteration;
    auto iterationStops = stops;
    if (repeat->separator.has_value()) {
      iterationStops.insert(*repeat->separator);
    }
    try {
      matchItem(repeat->item, iteration, iterationStops);
    } catch (const MatchFail &) {
      pos_ = pendingSeparator.has_value()? *pendingSeparator: mark;
      break;
    }
    if (pos_ == mark) {
      break;
    }
    iterations.push_back(std::move(iteration));
    snapshots.push_back(repeatSnapshot{pos_, iterations});
    pendingSeparator.reset();
    if (repeat->separator.has_value() &&(repeat->maxCount < 0 || static_cast<int>(iterations.size()) < repeat->maxCount)) {
      if (peek().text == *repeat->separator) {
        pendingSeparator = pos_;
        consume();
        if (includeSeparatorStops) {
          snapshots.push_back(repeatSnapshot{pos_, iterations});
        }
      } else {
        break;
      }
    }
  }
  return snapshots;
}

void Parser::applyRepeatBindings(
  const PatternPtr & repeat,
  const std::vector<std::unordered_map<std::string, NodePtr>> & iterations,
  std::unordered_map<std::string, NodePtr> & binding,
  std::size_t snapPos
) {
  const auto names = CaptureNames(repeat->item);
  if (repeat->maxCount == 1) {
    for (const auto & name : names) {
      if (iterations.empty()) {
        binding[name] = nullptr;
      } else {
        const auto found = iterations.front().find(name);
        binding[name] = found == iterations.front().end()? nullptr: found->second;
      }
    }
    return;
  }

  for (const auto & name : names) {
    if (iterations.empty()) {
      if (binding.count(name) == 0) {
        binding[name] = MakeList( {}, spanAt(snapPos), levels_.atomBp());
      }
      continue;
    }
    std::vector<NodePtr> values;
    for (const auto & iteration : iterations) {
      const auto found = iteration.find(name);
      if (found != iteration.end() && found->second) {
        values.push_back(found->second);
      }
    }
    const auto existing = binding.find(name);
    if (existing != binding.end() && existing->second) {
      std::vector<NodePtr> merged;
      if (existing->second->kind == Node::Kind::list) {
        merged = existing->second->children;
      } else {
        merged.push_back(existing->second);
      }
      merged.insert(merged.end(), values.begin(), values.end());
      values = std::move(merged);
    }
    if (values.empty()) {
      continue;
    }
    const Span span = Merge(values.front()->span, values.back()->span);
    binding[name] = MakeList(std::move(values), span, levels_.atomBp());
  }
}

void Parser::matchRepeatWithRest(
  const PatternPtr & repeat,
  const std::vector<PatternPtr> & items,
  std::size_t index,
  std::unordered_map<std::string, NodePtr> & binding,
  const std::unordered_set<std::string> & stops,
  const std::unordered_set<std::string> & outerStops,
  bool includeSeparatorStops
) {
  const std::size_t startPos = pos_;
  const auto saved = binding;
  const auto snapshots = collectRepeatSnapshots(repeat, stops, includeSeparatorStops);

  for (auto it = snapshots.rbegin(); it != snapshots.rend(); ++it) {
    if (static_cast<int>(it->iterations.size()) < repeat->minCount) {
      continue;
    }
    pos_ = it->pos;
    binding = saved;
    applyRepeatBindings(repeat, it->iterations, binding, it->pos);
    try {
      matchSequenceAt(items, index + 1, binding, outerStops);
      return;
    } catch (const MatchFail &) {
      continue;
    }
  }

  pos_ = startPos;
  binding = saved;
  throw MatchFail{};
}

void Parser::matchRepeat(
  const PatternPtr & repeat,
  std::unordered_map<std::string, NodePtr> & binding,
  const std::unordered_set<std::string> & stops
) {
  const std::size_t startPos = pos_;
  const auto saved = binding;
  const auto snapshots = collectRepeatSnapshots(repeat, stops);

  const repeatSnapshot * chosen = nullptr;
  for (const auto & snapshot : snapshots) {
    if (static_cast<int>(snapshot.iterations.size()) >= repeat->minCount) {
      chosen = &snapshot;
    }
  }
  if (chosen == nullptr) {
    pos_ = startPos;
    binding = saved;
    throw MatchFail{};
  }

  pos_ = chosen->pos;
  binding = saved;
  applyRepeatBindings(repeat, chosen->iterations, binding, chosen->pos);
}

NodePtr Parser::parseCaptureValue(const PatternPtr & capture, const std::unordered_set<std::string> & stops) {
  const TokenKind expected = KindForClass(capture->constraint);
  if (expected != TokenKind::eof) {
    if (peek().kind != expected) {
      throw MatchFail{};
    }
    return MakeTokenNode(consume(), levels_.atomBp());
  }

  if (capture->constraint == "block") {
    if (peek().kind == TokenKind::indent) {
      return consumeIndentedBlock();
    }
    if (peek().text == "{") {
      return consumeBalanced("{", "}");
    }
    if (peek().text == "(" || peek().text == "[") {
      return parseAtom(stops);
    }
    throw MatchFail{};
  }

  if (capture->constraint == "list" || capture->constraint == "exprlist") {
    return parseList(capture, stops);
  }

  return parseExpression(capture->minBp, stops);
}

NodePtr Parser::parseList(const PatternPtr & capture, const std::unordered_set<std::string> & stops) {
  if (stops.count(peek().text) != 0) {
    return MakeList( {}, peek().span, levels_.atomBp());
  }
  std::vector<NodePtr> children;
  auto elementStops = stops;
  elementStops.insert(",");
  while (true) {
    children.push_back(parseExpression(capture->minBp, elementStops));
    if (peek().text == ",") {
      consume();
      continue;
    }
    break;
  }
  const Span span = Merge(children.front()->span, children.back()->span);
  return MakeList(std::move(children), span, levels_.atomBp());
}

NodePtr Parser::consumeBalanced(const std::string & open, const std::string & close) {
  const Token openToken = consume();
  if (openToken.text != open) {
    throw MatchFail{};
  }
  Token lastToken = openToken;
  int depth = 1;
  while (depth > 0) {
    lastToken = consume();
    if (lastToken.text == open) {
      ++depth;
    } else if (lastToken.text == close) {
      --depth;
    }
  }
  auto node = std::make_shared<Node>();
  node->kind = Node::Kind::group;
  node->span = Merge(openToken.span, lastToken.span);
  node->precedence = levels_.atomBp();
  if (!source_.empty()) {
    node->raw = source_.substr(openToken.span.start, lastToken.span.end - openToken.span.start);
  }
  return node;
}

NodePtr Parser::consumeIndentedBlock() {
  std::size_t start = pos_ > 0? tokens_[pos_ - 1].span.end: tokens_[pos_].span.start;
  if (!source_.empty()) {
    while (start < source_.size() &&(source_[start] == '\n' || source_[start] == '\r')) {
      ++start;
    }
  }
  const Token openToken = consume();
  if (openToken.kind != TokenKind::indent) {
    throw MatchFail{};
  }
  Token lastToken = openToken;
  int depth = 1;
  while (depth > 0) {
    lastToken = consume();
    if (lastToken.kind == TokenKind::indent) {
      ++depth;
    } else if (lastToken.kind == TokenKind::dedent) {
      --depth;
    }
  }
  auto node = std::make_shared<Node>();
  node->kind = Node::Kind::group;
  node->span = Span{start, lastToken.span.start, openToken.span.line, 1};
  node->precedence = levels_.atomBp();
  if (!source_.empty() && start <= lastToken.span.start) {
    node->raw = source_.substr(start, lastToken.span.start - start);
  }
  return node;
}
} // namespace macropp
