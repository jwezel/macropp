#include "macropp/Lexer.hpp"
#include <algorithm>
#include <cctype>
#include <optional>
#include <regex>

namespace macropp {
namespace {
bool StartsWith(std::string_view text, std::size_t pos, std::string_view needle) {
  return pos + needle.size() <= text.size() && text.substr(pos, needle.size()) == needle;
}

bool IsDigit(char ch) {
  return std::isdigit(static_cast<unsigned char>(ch)) != 0;
}

bool IsIdentStart(char ch) {
  return std::isalpha(static_cast<unsigned char>(ch)) != 0 || ch == '_';
}

bool IsIdentContinue(char ch) {
  return std::isalnum(static_cast<unsigned char>(ch)) != 0 || ch == '_';
}

std::vector<std::string> SortedByLength(std::vector<std::string> values) {
  std::sort(
    values.begin(),
    values.end(),
    [](const std::string & lhs, const std::string & rhs) {
      if (lhs.size() != rhs.size()) {
        return lhs.size() > rhs.size();
      }
      return lhs < rhs;
    }
  );
  return values;
}

int IndentColumn(std::string_view prefix) {
  int column = 0;
  for (const char ch : prefix) {
    if (ch == '\t') {
      column =(column / 8 + 1) * 8;
    } else {
      ++column;
    }
  }
  return column;
}

std::pair<int, bool> ScanIndentLine(std::string_view line, const LexerProfile & profile, IndentState & state) {
  std::size_t i = 0;
  int depthDelta = 0;
  bool lineCommentSeen = false;
  const auto strings = SortedByLength(profile.stringDelims);

  while (i < line.size()) {
    if (state.blockComment) {
      if (!profile.blockComment.has_value()) {
        state.blockComment = false;
        continue;
      }
      const auto & close = profile.blockComment->second;
      const auto end = line.find(close, i);
      if (end == std::string_view::npos) {
        return {depthDelta, false};
      }
      state.blockComment = false;
      i = end + close.size();
      continue;
    }

    if (state.string.has_value()) {
      const auto & delimiter = *state.string;
      while (i < line.size()) {
        if (line[i] == '\\') {
          i += 2;
          continue;
        }
        if (StartsWith(line, i, delimiter)) {
          i += delimiter.size();
          state.string.reset();
          break;
        }
        ++i;
      }
      if (state.string.has_value()) {
        return {depthDelta, false};
      }
      continue;
    }

    if (profile.lineComment.has_value() && StartsWith(line, i, *profile.lineComment)) {
      lineCommentSeen = true;
      break;
    }

    if (profile.blockComment.has_value() && StartsWith(line, i, profile.blockComment->first)) {
      state.blockComment = true;
      i += profile.blockComment->first.size();
      continue;
    }

    bool matchedString = false;
    for (const auto & delimiter : strings) {
      if (StartsWith(line, i, delimiter)) {
        state.string = delimiter;
        i += delimiter.size();
        matchedString = true;
        break;
      }
    }
    if (matchedString) {
      continue;
    }

    const char ch = line[i];
    if (ch == '(' || ch == '[' || ch == '{') {
      ++depthDelta;
    } else if (ch == ')' || ch == ']' || ch == '}') {
      --depthDelta;
    }
    ++i;
  }

  std::string_view trimmed = line;
  while (!trimmed.empty() &&(trimmed.back() == '\n' || trimmed.back() == '\r')) {
    trimmed.remove_suffix(1);
  }
  const bool continued = !lineCommentSeen
    && !state.blockComment
    && !state.string.has_value()
    && !trimmed.empty()
    && trimmed.back() == '\\';
  return {depthDelta, continued};
}

struct IndentEvent {
  std::size_t offset;
  int order;
  Token token;
};

std::vector<
  Token
> InsertIndentation(
  std::string_view text,
  std::vector<Token> tokens,
  const LexerProfile & profile,
  int baseLine,
  IndentState * persistent
) {
  std::vector<IndentEvent> events;
  IndentState working = persistent != nullptr? *persistent: IndentState{};
  std::size_t offset = 0;
  int lineNo = baseLine;
  int order = 0;

  auto addEvent = [&](TokenKind kind, const std::string & tokenText, std::size_t position, int line) {
    events.push_back(IndentEvent{position, order++, Token{kind, tokenText, Span{position, position, line, 1}}});
  };

  while (offset < text.size()) {
    std::size_t end = text.find('\n', offset);
    if (end == std::string_view::npos) {
      end = text.size();
    } else {
      ++end;
    }
    const std::string_view line = text.substr(offset, end - offset);
    std::string_view content = line;
    while (!content.empty() &&(content.back() == '\n' || content.back() == '\r')) {
      content.remove_suffix(1);
    }
    std::size_t first = 0;
    while (first < content.size() &&(content[first] == ' ' || content[first] == '\t')) {
      ++first;
    }
    const auto stripped = content.substr(first);
    const bool special = working.blockComment || working.string.has_value();
    const bool commentOnly = profile.lineComment.has_value() && !stripped.empty() && StartsWith(
      stripped,
      0,
      *profile.lineComment
    );
    const bool isContinuation = working.bracketDepth > 0 || working.continued;
    const bool significant = !stripped.empty() && !special && !commentOnly && !isContinuation;

    if (significant) {
      const int indent = IndentColumn(content.substr(0, first));
      if (indent > working.levels.back()) {
        working.levels.push_back(indent);
        addEvent(TokenKind::indent, "<INDENT>", offset, lineNo);
      } else {
        while (indent < working.levels.back()) {
          working.levels.pop_back();
          addEvent(TokenKind::dedent, "<DEDENT>", offset, lineNo);
        }
        if (indent != working.levels.back()) {
          throw MacroError("inconsistent indentation", lineNo);
        }
      }
    }

    const auto[delta, lineContinued] = ScanIndentLine(line, profile, working);
    working.bracketDepth = std::max(0, working.bracketDepth + delta);
    working.continued = lineContinued;
    offset = end;
    ++lineNo;
  }

  const IndentState persisted = working;
  while (working.levels.size() > 1) {
    working.levels.pop_back();
    addEvent(TokenKind::dedent, "<DEDENT>", text.size(), lineNo);
  }
  if (persistent != nullptr) {
    *persistent = persisted;
  }

  if (events.empty()) {
    return tokens;
  }

  std::sort(
    events.begin(),
    events.end(),
    [](const IndentEvent & lhs, const IndentEvent & rhs) {
      if (lhs.offset != rhs.offset) {
        return lhs.offset < rhs.offset;
      }
      return lhs.order < rhs.order;
    }
  );

  std::vector<Token> result;
  std::size_t tokenIndex = 0;
  for (const auto & event : events) {
    while (tokenIndex < tokens.size() && tokens[tokenIndex].span.start < event.offset) {
      result.push_back(tokens[tokenIndex++]);
    }
    result.push_back(event.token);
  }
  while (tokenIndex < tokens.size()) {
    result.push_back(tokens[tokenIndex++]);
  }
  return result;
}
} // namespace

const LexerProfile & CLikeProfile() {
  static const LexerProfile profile = [] {
    LexerProfile result;
    result.name = "c_like";
    result.directivePrefix = "//@";
    result.rawDirectives = false;
    result.lineComment = "//";
    result.blockComment = std::make_pair(std::string("/*"), std::string("*/"));
    result.stringDelims = {std::string("\""), std::string("'")};
    result.operators = {
      "<<=",
      ">>=",
      "...",
      "->*",
      "::",
      "->",
      "++",
      "--",
      "&&",
      "||",
      "==",
      "!=",
      "<=",
      ">=",
      "+=",
      "-=",
      "*=",
      "/=",
      "%=",
      "&=",
      "|=",
      "^=",
      "<<",
      ">>",
      "**",
      "*%",
      "-&",
      "=>",
      "??",
      "?.",
      "+",
      "-",
      "*",
      "/",
      "%",
      "=",
      "<",
      ">",
      "!",
      "&",
      "|",
      "^",
      "~",
      "?",
      ":",
      ".",
      ",",
      ";",
      "(",
      ")",
      "{",
      "}",
      "[",
      "]",
    };
    return result;
  }();
  return profile;
}

const LexerProfile & RawCLikeProfile() {
  static const LexerProfile profile = [] {
    LexerProfile result = CLikeProfile();
    result.name = "raw_c_like";
    result.directivePrefix = "%%@";
    result.rawDirectives = true;
    return result;
  }();
  return profile;
}

const LexerProfile & PythonIndentProfile() {
  static const LexerProfile profile = [] {
    LexerProfile result;
    result.name = "python_indent";
    result.directivePrefix = "#@";
    result.rawDirectives = false;
    result.lineComment = "#";
    result.blockComment = std::nullopt;
    result.stringDelims = {"\"\"\"", "'''", "\"", "'"};
    result.operators = {
      "**=",
      "//=",
      "<<=",
      ">>=",
      "...",
      "->",
      ":=",
      "==",
      "!=",
      "<=",
      ">=",
      "**",
      "//",
      "<<",
      ">>",
      "+=",
      "-=",
      "*=",
      "/=",
      "%=",
      "&=",
      "|=",
      "^=",
      "+",
      "-",
      "*",
      "/",
      "%",
      "=",
      "<",
      ">",
      "!",
      "&",
      "|",
      "^",
      "~",
      "?",
      ":",
      ".",
      ",",
      ";",
      "(",
      ")",
      "{",
      "}",
      "[",
      "]",
    };
    result.indent = true;
    return result;
  }();
  return profile;
}

const LexerProfile & PythonProfile() {
  static const LexerProfile profile = [] {
    LexerProfile result = PythonIndentProfile();
    result.name = "python";
    result.indent = false;
    return result;
  }();
  return profile;
}

const LexerProfile & JsonProfile() {
  static const LexerProfile profile = [] {
    LexerProfile result;
    result.name = "json";
    result.directivePrefix = "%%@";
    result.rawDirectives = true;
    result.lineComment = std::nullopt;
    result.blockComment = std::nullopt;
    result.stringDelims = {"\""};
    result.operators = {"{", "}", "[", "]", ":", ","};
    result.numberPattern = R"(-?(?:0|[1-9]\d*)(?:\.\d+)?(?:[eE][+-]?\d+)?)";
    return result;
  }();
  return profile;
}

std::vector<Token> Lex(std::string_view text, const LexerProfile & profile, int baseLine, IndentState * indentState) {
  std::vector<Token> tokens;
  std::size_t i = 0;
  int line = baseLine;
  int column = 1;

  auto advance = [&](std::size_t count) {
    const std::size_t end = std::min(text.size(), i + count);
    while (i < end) {
      if (text[i] == '\n') {
        ++line;
        column = 1;
      } else {
        ++column;
      }
      ++i;
    }
  };

  auto emit = [&](TokenKind kind, std::size_t start, int startLine, int startColumn) {
    Token token;
    token.kind = kind;
    token.text = std::string(text.substr(start, i - start));
    token.span = Span{start, i, startLine, startColumn};
    tokens.push_back(std::move(token));
  };

  const auto operators = SortedByLength(profile.operators);
  const auto strings = SortedByLength(profile.stringDelims);
  std::optional<std::regex> identRegex;
  if (!profile.identPattern.empty()) {
    identRegex.emplace(profile.identPattern);
  }
  std::optional<std::regex> numberRegex;
  if (!profile.numberPattern.empty()) {
    numberRegex.emplace(profile.numberPattern);
  }

  while (i < text.size()) {
    const char ch = text[i];

    if (profile.indent && ch == '\\' && i + 1 < text.size()) {
      if (text[i + 1] == '\n') {
        advance(2);
        continue;
      }
      if (text[i + 1] == '\r' && i + 2 < text.size() && text[i + 2] == '\n') {
        advance(3);
        continue;
      }
    }

    if (std::isspace(static_cast<unsigned char>(ch)) != 0) {
      advance(1);
      continue;
    }

    if (profile.lineComment.has_value() && StartsWith(text, i, *profile.lineComment)) {
      while (i < text.size() && text[i] != '\n') {
        advance(1);
      }
      continue;
    }

    if (profile.blockComment.has_value()) {
      const auto & [open, close] = *profile.blockComment;
      if (StartsWith(text, i, open)) {
        const std::size_t startLine = line;
        const std::size_t startColumn = static_cast<std::size_t>(column);
        const std::size_t end = text.find(close, i + open.size());
        if (end == std::string_view::npos) {
          throw MacroError("unterminated block comment", startLine, static_cast<int>(startColumn));
        }
        advance(end + close.size() - i);
        continue;
      }
    }

    const std::string * delimiter = nullptr;
    for (const auto & candidate : strings) {
      if (StartsWith(text, i, candidate)) {
        delimiter = &candidate;
        break;
      }
    }
    if (delimiter != nullptr) {
      const std::size_t start = i;
      const int startLine = line;
      const int startColumn = column;
      advance(delimiter->size());
      bool closed = false;
      while (i < text.size()) {
        if (text[i] == '\\') {
          advance(std::min<std::size_t>(2, text.size() - i));
          continue;
        }
        if (StartsWith(text, i, *delimiter)) {
          advance(delimiter->size());
          closed = true;
          break;
        }
        advance(1);
      }
      if (!closed) {
        throw MacroError("unterminated string", startLine, startColumn);
      }
      emit(TokenKind::string, start, startLine, startColumn);
      continue;
    }

    if (numberRegex.has_value()) {
      const std::string remaining(text.substr(i));
      std::smatch match;
      if (std::regex_search(remaining, match, *numberRegex, std::regex_constants::match_continuous) && match.length() > 0) {
        const std::size_t start = i;
        const int startLine = line;
        const int startColumn = column;
        advance(static_cast<std::size_t>(match.length()));
        emit(TokenKind::number, start, startLine, startColumn);
        continue;
      }
    } else if (IsDigit(ch)) {
      const std::size_t start = i;
      const int startLine = line;
      const int startColumn = column;
      while (i < text.size() && IsDigit(text[i])) {
        advance(1);
      }
      if (i + 1 < text.size() && text[i] == '.' && IsDigit(text[i + 1])) {
        advance(1);
        while (i < text.size() && IsDigit(text[i])) {
          advance(1);
        }
      }
      if (i < text.size() &&(text[i] == 'e' || text[i] == 'E')) {
        std::size_t exponent = i + 1;
        if (exponent < text.size() &&(text[exponent] == '+' || text[exponent] == '-')) {
          ++exponent;
        }
        if (exponent < text.size() && IsDigit(text[exponent])) {
          advance(exponent - i);
          while (i < text.size() && IsDigit(text[i])) {
            advance(1);
          }
        }
      }
      emit(TokenKind::number, start, startLine, startColumn);
      continue;
    }

    if (identRegex.has_value()) {
      const std::string remaining(text.substr(i));
      std::smatch match;
      if (std::regex_search(remaining, match, *identRegex, std::regex_constants::match_continuous) && match.length() > 0) {
        const std::size_t start = i;
        const int startLine = line;
        const int startColumn = column;
        advance(static_cast<std::size_t>(match.length()));
        emit(TokenKind::ident, start, startLine, startColumn);
        continue;
      }
    } else if (IsIdentStart(ch)) {
      const std::size_t start = i;
      const int startLine = line;
      const int startColumn = column;
      advance(1);
      while (i < text.size() && IsIdentContinue(text[i])) {
        advance(1);
      }
      emit(TokenKind::ident, start, startLine, startColumn);
      continue;
    }

    bool matchedOperator = false;
    for (const auto & op : operators) {
      if (StartsWith(text, i, op)) {
        const std::size_t start = i;
        const int startLine = line;
        const int startColumn = column;
        advance(op.size());
        emit(TokenKind::op, start, startLine, startColumn);
        matchedOperator = true;
        break;
      }
    }
    if (matchedOperator) {
      continue;
    }

    const std::size_t start = i;
    const int startLine = line;
    const int startColumn = column;
    advance(1);
    emit(TokenKind::punct, start, startLine, startColumn);
  }

  tokens.push_back(Token{TokenKind::eof, std::string(), Span{text.size(), text.size(), line, column},});
  if (profile.indent) {
    return InsertIndentation(text, std::move(tokens), profile, baseLine, indentState);
  }
  return tokens;
}
} // namespace macropp
