#pragma once

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include "macropp/Model.hpp"
#include "macropp/Patterns.hpp"

namespace macropp {
using ExpandCallback = std::function<std::string(const NodePtr &, int)>;

struct FilterContext {
  // The references are valid only while the filter callback runs.
  const NodePtr & node;
  const std::string & text;
  const LevelTable & levels;
  int depth;
  const ExpandCallback & expand;
  bool autoExpand;
};

using FilterCallback = std::function<std::string(const FilterContext &, const std::optional<std::string> &)>;

class FilterRegistry {
  public:
  void add(std::string name, FilterCallback callback);
  const FilterCallback * find(const std::string & name) const;
  bool contains(const std::string & name) const;

  private:
  std::unordered_map<std::string, FilterCallback> filters_;
};

std::string Render(
  const NodePtr & node,
  const std::string & source,
  const LevelTable & levels,
  int depth = 0,
  const ExpandCallback & expand = ExpandCallback(),
  bool autoExpand = false,
  const FilterRegistry * filters = nullptr
);
} // namespace macropp
