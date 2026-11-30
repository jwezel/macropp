#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "macropp/Directives.hpp"
#include "macropp/Lexer.hpp"
#include "macropp/Model.hpp"
#include "macropp/Patterns.hpp"
#include "macropp/Template.hpp"

namespace macropp {
class Session {
  public:
  explicit Session(
    const LexerProfile & profile,
    bool allowShadow = false,
    bool keepDirectives = false,
    bool expandBlocks = false,
    int expandDepth = 20,
    bool expandFixpoint = false,
    std::unordered_map<std::string, LexerProfile> profiles = std::unordered_map<std::string, LexerProfile>()
  );

  std::string process(const std::string & source, const std::string & path = "");
  void loadMacroFile(const std::string & path);
  void registerFilter(std::string name, FilterCallback callback);
  const FilterRegistry & filters() const {
    return filters_;
  }

  const LevelTable & levels() const {
    return levels_;
  }
  std::vector<std::shared_ptr<Rule>> visibleRules() const;
  std::vector<std::shared_ptr<Rule>> allRules() const;

  private:
  struct scopeFrame {
    std::unique_ptr<Scope> scope;
    std::unordered_map<std::string, std::string> metadata;
  };

  struct ProfileSegment {
    std::size_t start = 0;
    std::size_t end = 0;
    std::string profile;
  };

  Scope * currentScope();
  const Scope * currentScope() const;
  const LexerProfile & currentProfile() const;
  bool matchesFile(const Rule & rule) const;
  void addRule(std::shared_ptr<Rule> rule);
  void addVariants(std::vector<std::shared_ptr<Rule>> rules);
  void validateRuleTokens(const Rule & rule) const;
  const LexerProfile * profileByName(const std::string & name) const;
  std::string rewriteTokens(
    const std::string & text,
    std::vector<Token> tokens,
    const std::vector<std::shared_ptr<Rule>> & rules,
    int expandDepth,
    bool ignoreActivation,
    const std::vector<ProfileSegment> & segments
  );
  std::string rewriteExpanded(
    const std::string & text,
    std::size_t start,
    std::size_t end,
    const std::vector<ProfileSegment> & segments,
    const std::vector<std::shared_ptr<Rule>> & rules,
    int baseLine,
    int expandDepth
  );
  void processRegion(const std::vector<Piece> & region, const std::string & path, std::string & output);
  void openBlock(const DirectivePiece & directive);
  void closeBlock(
    const DirectivePiece & directive,
    std::size_t exportActivation,
    std::vector<std::shared_ptr<Rule>> * regionRules
  );
  void loadDefinitions(const std::string & text, const std::string & path);

  LexerProfile profile_;
  LevelTable levels_;
  bool allowShadow_;
  bool keepDirectives_;
  bool expandBlocks_;
  int expandDepth_;
  bool expandFixpoint_;
  std::unordered_map<std::string, LexerProfile> profiles_;
  FilterRegistry filters_;
  std::vector<LexerProfile> profileStack_;
  std::vector<IndentState> indentStack_;
  std::string currentPath_;
  std::vector<scopeFrame> stack_;
  int order_ = 0;
};
} // namespace macropp
