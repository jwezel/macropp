#include "macropp/Directives.hpp"
#include <algorithm>
#include <cctype>
#include <optional>
#include <sstream>

namespace macropp {
namespace {
struct ScanState {
  bool blockComment = false;
  std::optional<std::string> string;
};

bool StartsWith(std::string_view text, std::string_view needle) {
  return needle.size() <= text.size() && text.substr(0, needle.size()) == needle;
}

std::string Trim(std::string_view text) {
  std::size_t begin = 0;
  std::size_t end = text.size();
  while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
    ++begin;
  }
  while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
    --end;
  }
  return std::string(text.substr(begin, end - begin));
}

std::string LTrim(std::string_view text) {
  std::size_t begin = 0;
  while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
    ++begin;
  }
  return std::string(text.substr(begin));
}

std::string BlankLine(const std::string & line) {
  std::string result;
  result.reserve(line.size());
  for (const char ch : line) {
    result.push_back(ch == '\n' || ch == '\r'? ch: ' ');
  }
  return result;
}

bool HasArrow(std::string_view text) {
  std::size_t i = 0;
  std::optional<char> quote;
  while (i < text.size()) {
    const char ch = text[i];
    if (quote.has_value()) {
      if (ch == '\\') {
        i += 2;
        continue;
      }
      if (ch == *quote) {
        quote.reset();
      }
      ++i;
      continue;
    }
    if (ch == '"' || ch == '\'') {
      quote = ch;
      ++i;
      continue;
    }
    if (i + 1 < text.size() && text[i] == '=' && text[i + 1] == '>') {
      return true;
    }
    ++i;
  }
  return false;
}

std::unordered_map<std::string, std::string> ParseMetadata(std::string_view text) {
  std::unordered_map<std::string, std::string> result;
  std::istringstream stream{std::string(text)};
  std::string part;
  while (stream >> part) {
    const auto equals = part.find('=');
    if (equals == std::string::npos) {
      result[part] = "true";
    } else {
      result[part.substr(0, equals)] = part.substr(equals + 1);
    }
  }
  return result;
}

void AdvanceState(const std::string & line, const LexerProfile & profile, ScanState & state) {
  auto strings = profile.stringDelims;
  std::sort(
    strings.begin(),
    strings.end(),
    [](const std::string & lhs, const std::string & rhs) {
      return lhs.size() > rhs.size();
    }
  );

  std::size_t i = 0;
  while (i < line.size()) {
    if (state.blockComment) {
      if (!profile.blockComment.has_value()) {
        state.blockComment = false;
        continue;
      }
      const auto & close = profile.blockComment->second;
      const auto end = line.find(close, i);
      if (end == std::string::npos) {
        return;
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
        if (StartsWith(std::string_view(line).substr(i), delimiter)) {
          i += delimiter.size();
          state.string.reset();
          break;
        }
        ++i;
      }
      if (state.string.has_value()) {
        return;
      }
      continue;
    }

    if (profile.lineComment.has_value() && StartsWith(std::string_view(line).substr(i), *profile.lineComment)) {
      return;
    }

    if (profile.blockComment.has_value() && StartsWith(std::string_view(line).substr(i), profile.blockComment->first)) {
      state.blockComment = true;
      i += profile.blockComment->first.size();
      continue;
    }

    bool matchedString = false;
    for (const auto & delimiter : strings) {
      if (StartsWith(std::string_view(line).substr(i), delimiter)) {
        state.string = delimiter;
        i += delimiter.size();
        matchedString = true;
        break;
      }
    }
    if (matchedString) {
      continue;
    }
    ++i;
  }
}
} // namespace

std::vector<
  Piece
> ScanDirectives(
  const std::string & source,
  const LexerProfile & profile,
  const std::unordered_map<std::string, LexerProfile> & profiles
) {
  std::vector<Piece> pieces;
  std::vector<std::string> codeLines;
  std::size_t codeStart = 0;
  int codeLine = 1;

  std::optional<std::string> pendingRule;
  std::size_t pendingStart = 0;
  int pendingLine = 1;
  std::string pendingBlank;
  std::string pendingOriginal;

  auto flushCode = [&] {
    if (!codeLines.empty()) {
      std::string text;
      for (const auto & line : codeLines) {
        text += line;
      }
      pieces.push_back(CodePiece{std::move(text), codeStart, codeLine});
      codeLines.clear();
    }
  };

  auto flushPending = [&] {
    if (pendingRule.has_value()) {
      DirectivePiece piece;
      piece.kind = DirectivePiece::Kind::rule;
      piece.content = *pendingRule;
      piece.start = pendingStart;
      piece.line = pendingLine;
      piece.blank = pendingBlank;
      piece.original = pendingOriginal;
      pieces.push_back(std::move(piece));
      pendingRule.reset();
      pendingBlank.clear();
      pendingOriginal.clear();
    }
  };

  auto addRuleText = [&](
    const std::string & text,
    std::size_t offset,
    int lineNo,
    const std::string & blank,
    const std::string & original
  ) {
    if (!pendingRule.has_value()) {
      pendingRule = text;
      pendingStart = offset;
      pendingLine = lineNo;
      pendingBlank = blank;
      pendingOriginal = original;
    } else {
      *pendingRule += " " + text;
      pendingBlank += blank;
      pendingOriginal += original;
    }
    if (HasArrow(*pendingRule)) {
      flushPending();
    }
  };

  auto addBlank = [&](std::size_t offset, int lineNo, const std::string & blank, const std::string & original) {
    if (pendingRule.has_value()) {
      pendingBlank += blank;
      pendingOriginal += original;
      return;
    }
    DirectivePiece piece;
    piece.kind = DirectivePiece::Kind::blank;
    piece.start = offset;
    piece.line = lineNo;
    piece.blank = blank;
    piece.original = original;
    pieces.push_back(std::move(piece));
  };

  std::vector<LexerProfile> profileStack{profile};
  std::vector<ScanState> stateStack{ScanState{}};
  std::size_t offset = 0;
  int lineNo = 1;
  int rawDepth = 0;

  auto pushBlockProfile = [&](const std::unordered_map<std::string, std::string> & metadata) {
    LexerProfile nextProfile = profileStack.back();
    const auto profileIt = metadata.find("profile");
    if (profileIt != metadata.end()) {
      const auto found = profiles.find(profileIt->second);
      if (found != profiles.end()) {
        nextProfile = found->second;
      }
    }
    profileStack.push_back(std::move(nextProfile));
    stateStack.push_back(ScanState{});
  };

  auto popBlockProfile = [&] {
    if (profileStack.size() > 1) {
      profileStack.pop_back();
      stateStack.pop_back();
    }
  };

  while (offset < source.size()) {
    const LexerProfile & currentProfile = profileStack.back();
    ScanState & state = stateStack.back();
    std::size_t lineEnd = source.find('\n', offset);
    if (lineEnd == std::string::npos) {
      lineEnd = source.size();
    } else {
      ++lineEnd;
    }
    const std::string line = source.substr(offset, lineEnd - offset);

    std::string withoutEol = line;
    while (!withoutEol.empty() &&(withoutEol.back() == '\n' || withoutEol.back() == '\r')) {
      withoutEol.pop_back();
    }
    const std::string stripped = LTrim(withoutEol);
    const bool inSpecial = state.blockComment || state.string.has_value();
    const bool isDirective = StartsWith(stripped, currentProfile.directivePrefix) && !inSpecial;
    const std::string content = isDirective?
      Trim(std::string_view(stripped).substr(currentProfile.directivePrefix.size())):
      std::string();
    const std::string blank = BlankLine(line);

    if (currentProfile.rawDirectives && rawDepth > 0) {
      flushCode();
      if (isDirective && StartsWith(content, "}")) {
        flushPending();
        DirectivePiece piece;
        piece.kind = DirectivePiece::Kind::blockClose;
        piece.content = Trim(std::string_view(content).substr(1));
        piece.start = offset;
        piece.line = lineNo;
        piece.blank = blank;
        piece.original = line;
        pieces.push_back(std::move(piece));
        --rawDepth;
        popBlockProfile();
      } else if (isDirective && StartsWith(content, "{")) {
        flushPending();
        DirectivePiece piece;
        piece.kind = DirectivePiece::Kind::blockOpen;
        piece.start = offset;
        piece.line = lineNo;
        piece.blank = blank;
        piece.original = line;
        const auto metadata = ParseMetadata(std::string_view(content).substr(1));
        piece.metadata = metadata;
        pieces.push_back(std::move(piece));
        ++rawDepth;
        pushBlockProfile(metadata);
      } else {
        std::string text = isDirective? content: Trim(withoutEol);
        if (!text.empty() && text[0] != '#' && !StartsWith(text, "//")) {
          if (StartsWith(text, "levels")) {
            flushPending();
            DirectivePiece piece;
            piece.kind = DirectivePiece::Kind::levels;
            piece.content = Trim(std::string_view(text).substr(6));
            piece.start = offset;
            piece.line = lineNo;
            piece.blank = blank;
            piece.original = line;
            pieces.push_back(std::move(piece));
          } else {
            addRuleText(text, offset, lineNo, blank, line);
          }
        } else {
          addBlank(offset, lineNo, blank, line);
        }
      }
      offset = lineEnd;
      ++lineNo;
      continue;
    }

    if (isDirective) {
      flushCode();
      if (StartsWith(content, "{")) {
        flushPending();
        DirectivePiece piece;
        piece.kind = DirectivePiece::Kind::blockOpen;
        piece.start = offset;
        piece.line = lineNo;
        piece.blank = blank;
        piece.original = line;
        const auto metadata = ParseMetadata(std::string_view(content).substr(1));
        piece.metadata = metadata;
        pieces.push_back(std::move(piece));
        if (currentProfile.rawDirectives) {
          ++rawDepth;
        }
        pushBlockProfile(metadata);
      } else if (StartsWith(content, "}")) {
        flushPending();
        DirectivePiece piece;
        piece.kind = DirectivePiece::Kind::blockClose;
        piece.content = Trim(std::string_view(content).substr(1));
        piece.start = offset;
        piece.line = lineNo;
        piece.blank = blank;
        piece.original = line;
        pieces.push_back(std::move(piece));
        popBlockProfile();
      } else if (StartsWith(content, "levels")) {
        flushPending();
        DirectivePiece piece;
        piece.kind = DirectivePiece::Kind::levels;
        piece.content = Trim(std::string_view(content).substr(6));
        piece.start = offset;
        piece.line = lineNo;
        piece.blank = blank;
        piece.original = line;
        pieces.push_back(std::move(piece));
      } else if (!content.empty()) {
        addRuleText(content, offset, lineNo, blank, line);
      } else {
        addBlank(offset, lineNo, blank, line);
      }
      offset = lineEnd;
      ++lineNo;
      continue;
    }

    if (pendingRule.has_value()) {
      flushPending();
    }
    if (codeLines.empty()) {
      codeStart = offset;
      codeLine = lineNo;
    }
    codeLines.push_back(line);
    AdvanceState(line, currentProfile, state);

    offset = lineEnd;
    ++lineNo;
  }

  flushPending();
  flushCode();
  return pieces;
}
} // namespace macropp
