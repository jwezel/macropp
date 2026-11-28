#pragma once

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include "macropp/Lexer.hpp"

namespace macropp {
struct Config {
  std::optional<std::string> profile;
  std::optional<std::string> input;
  std::optional<std::string> output;
  std::vector<std::string> macros;
  std::optional<bool> keepDirectives;
  std::optional<bool> allowShadow;
  std::optional<bool> tokens;
  std::optional<bool> dumpRules;
  std::optional<bool> check;
  std::optional<bool> expandBlocks;
  std::optional<int> expandDepth;
  std::optional<bool> expandFixpoint;
  std::unordered_map<std::string, LexerProfile> lexers;
};

Config LoadConfig(const std::string & path);
} // namespace macropp
