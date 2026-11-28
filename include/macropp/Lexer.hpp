#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "macropp/Model.hpp"

namespace macropp {
struct LexerProfile {
  std::string name;
  std::string directivePrefix;
  bool rawDirectives = false;
  std::optional<std::string> lineComment;
  std::optional<std::pair<std::string, std::string>> blockComment;
  std::vector<std::string> stringDelims;
  std::vector<std::string> operators;
  bool indent = false;
  std::string identPattern;
  std::string numberPattern;
};

const LexerProfile & CLikeProfile();
const LexerProfile & RawCLikeProfile();
const LexerProfile & PythonProfile();
const LexerProfile & PythonIndentProfile();
const LexerProfile & JsonProfile();

struct IndentState {
  std::vector<int> levels{0};
  bool blockComment = false;
  std::optional<std::string> string;
  int bracketDepth = 0;
  bool continued = false;
};

std::vector<
  Token
> Lex(std::string_view text, const LexerProfile & profile, int baseLine = 1, IndentState * indentState = nullptr);
} // namespace macropp
