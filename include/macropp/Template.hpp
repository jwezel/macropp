#pragma once

#include <functional>
#include <string>
#include "macropp/Model.hpp"
#include "macropp/Patterns.hpp"

namespace macropp {
using ExpandCallback = std::function<std::string(const NodePtr &, int)>;

std::string Render(
  const NodePtr & node,
  const std::string & source,
  const LevelTable & levels,
  int depth = 0,
  const ExpandCallback & expand = ExpandCallback(),
  bool autoExpand = false
);
} // namespace macropp
