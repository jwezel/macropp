#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>
#include "macropp/Lexer.hpp"

namespace macropp {
struct CodePiece {
  std::string text;
  std::size_t start = 0;
  int line = 1;
};

struct DirectivePiece {
  enum class Kind { rule, levels, blockOpen, blockClose, blank, };

  Kind kind = Kind::blank;
  std::string content;
  std::size_t start = 0;
  int line = 1;
  std::string blank;
  std::string original;
  std::unordered_map<std::string, std::string> metadata;
};

using Piece = std::variant<CodePiece, DirectivePiece>;

std::vector<
  Piece
> ScanDirectives(
  const std::string & source,
  const LexerProfile & profile,
  const std::unordered_map<std::string, LexerProfile> & profiles
);
} // namespace macropp
