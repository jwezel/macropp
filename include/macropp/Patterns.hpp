#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "macropp/Model.hpp"

namespace macropp {
class FilterRegistry;

class LevelTable {
  public:
  LevelTable();

  void setLevels(const std::vector<std::string> & names);
  int resolve(const std::string & level) const;
  int resolve(int level) const {
    return level;
  }
  bool has(const std::string & level) const;
  int atomBp() const {
    return atomBp_;
  }
  const std::vector<std::string> & order() const {
    return order_;
  }

  private:
  std::vector<std::string> order_;
  std::unordered_map<std::string, int> bp_;
  int atomBp_ = 1000;
};

std::vector<
  std::shared_ptr<Rule>
> CompileRules(
  const std::string & content,
  Scope & scope,
  const LevelTable & levels,
  int order,
  const std::string & file,
  int line,
  const FilterRegistry * filters = nullptr
);

std::shared_ptr<
  Rule
> CompileRule(
  const std::string & content,
  Scope & scope,
  const LevelTable & levels,
  int order,
  const std::string & file,
  int line,
  const FilterRegistry * filters = nullptr
);
} // namespace macropp
