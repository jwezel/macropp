#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>
#include "macropp/Model.hpp"
#include "macropp/Patterns.hpp"

namespace macropp {
class Parser {
  public:
  Parser(
    std::vector<Token> tokens,
    std::vector<std::shared_ptr<Rule>> rules,
    const LevelTable & levels,
    std::string source,
    bool ignoreActivation = false
  );

  NodePtr parseExpression(int minBp = 0, const std::unordered_set<std::string> & stops = std::unordered_set<std::string>());
  NodePtr tryParseExpression(int minBp = 0);

  std::size_t position() const {
    return pos_;
  }
  void setPosition(std::size_t pos) {
    pos_ = pos;
  }

  private:
  const Token & peek() const;
  Token consume();
  void expect(const std::string & text);

  NodePtr parsePrefix(int minBp, const std::unordered_set<std::string> & stops);
  NodePtr parseAtom(const std::unordered_set<std::string> & stops);
  NodePtr tryInfix(const NodePtr & left, int minBp, const std::unordered_set<std::string> & stops);
  NodePtr applyRule(
    const std::shared_ptr<Rule> & rule,
    const NodePtr & left,
    const std::unordered_set<std::string> & outerStops
  );
  void matchSequence(
    const std::vector<PatternPtr> & items,
    std::size_t index,
    std::unordered_map<std::string, NodePtr> & binding,
    const std::unordered_set<std::string> & outerStops
  );
  void matchSequenceAt(
    const std::vector<PatternPtr> & items,
    std::size_t index,
    std::unordered_map<std::string, NodePtr> & binding,
    const std::unordered_set<std::string> & outerStops
  );
  void matchItem(
    const PatternPtr & item,
    std::unordered_map<std::string, NodePtr> & binding,
    const std::unordered_set<std::string> & stops
  );
  void matchRepeat(
    const PatternPtr & repeat,
    std::unordered_map<std::string, NodePtr> & binding,
    const std::unordered_set<std::string> & stops
  );
  void matchRepeatWithRest(
    const PatternPtr & repeat,
    const std::vector<PatternPtr> & items,
    std::size_t index,
    std::unordered_map<std::string, NodePtr> & binding,
    const std::unordered_set<std::string> & stops,
    const std::unordered_set<std::string> & outerStops,
    bool includeSeparatorStops
  );
  struct repeatSnapshot {
    std::size_t pos;
    std::vector<std::unordered_map<std::string, NodePtr>> iterations;
  };
  std::vector<
    repeatSnapshot
  > collectRepeatSnapshots(
    const PatternPtr & repeat,
    const std::unordered_set<std::string> & stops,
    bool includeSeparatorStops = false
  );
  void applyRepeatBindings(
    const PatternPtr & repeat,
    const std::vector<std::unordered_map<std::string, NodePtr>> & iterations,
    std::unordered_map<std::string, NodePtr> & binding,
    std::size_t snapPos
  );
  Span spanAt(std::size_t pos) const;
  bool ruleVisible(const Rule & rule, std::size_t pos);
  NodePtr parseCaptureValue(const PatternPtr & capture, const std::unordered_set<std::string> & stops);
  NodePtr parseList(const PatternPtr & capture, const std::unordered_set<std::string> & stops);
  NodePtr consumeBalanced(const std::string & open, const std::string & close);
  NodePtr consumeIndentedBlock();
  void validateLeading(const PatternPtr & capture, const NodePtr & left);

  std::vector<Token> tokens_;
  std::vector<std::shared_ptr<Rule>> rules_;
  const LevelTable & levels_;
  std::string source_;
  std::size_t pos_ = 0;
  bool ignoreActivation_ = false;
  std::unordered_map<std::string, std::vector<std::shared_ptr<Rule>>> prefixRules_;
  std::unordered_map<std::string, std::vector<std::shared_ptr<Rule>>> infixRules_;
  std::unordered_map<std::size_t, std::unordered_map<std::string, std::pair<int, int>>> visibilityCache_;
  std::unordered_set<std::size_t> visibilityComputed_;
};
} // namespace macropp
