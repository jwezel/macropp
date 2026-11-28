#include "macropp/Config.hpp"
#include <fstream>
#include <optional>
#include <sstream>
#include <unordered_map>
#include <vector>
#include <glaze/yaml.hpp>

namespace macropp {
struct YamlLexerConfig {
  std::string directivePrefix;
  bool rawDirectives = false;
  std::optional<std::string> lineComment;
  std::optional<std::vector<std::string>> blockComment;
  std::vector<std::string> stringDelims = {"\"", "'"};
  std::vector<std::string> operators;
  bool indent = false;
  std::string identRegex;
  std::string numberRegex;
};

struct YamlConfig {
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
  std::unordered_map<std::string, YamlLexerConfig> lexers;
};
} // namespace macropp

namespace glz {
template <>
struct meta<macropp::YamlLexerConfig> {
  using T = macropp::YamlLexerConfig;
  static constexpr auto value = object(
    // fields
    "directive_prefix", &T::directivePrefix,
    "raw_directives", &T::rawDirectives,
    "line_comment", &T::lineComment,
    "block_comment", &T::blockComment,
    "string_delims", &T::stringDelims,
    "operators", &T::operators,
    "indent", &T::indent,
    "ident_re", &T::identRegex,
    "number_re", &T::numberRegex);
};

template <>
struct meta<macropp::YamlConfig> {
  using T = macropp::YamlConfig;
  static constexpr auto value = object(
    // fields
    "profile", &T::profile,
    "input", &T::input,
    "output", &T::output,
    "macros", &T::macros,
    "keep_directives", &T::keepDirectives,
    "allow_shadow", &T::allowShadow,
    "tokens", &T::tokens,
    "dump_rules", &T::dumpRules,
    "check", &T::check,
    "expand_blocks", &T::expandBlocks,
    "expand_depth", &T::expandDepth,
    "expand_fixpoint", &T::expandFixpoint,
    "lexers", &T::lexers);
};
} // namespace glz

namespace macropp {
Config LoadConfig(const std::string & path) {
  std::ifstream stream(path);
  if (!stream) {
    throw MacroError("could not open config file '" + path + "'");
  }
  std::ostringstream buffer;
  buffer << stream.rdbuf();
  const std::string text = buffer.str();

  YamlConfig raw{};
  const auto error = glz::read_yaml(raw, text);
  if (error) {
    throw MacroError("could not parse YAML config '" + path + "': " + glz::format_error(error, text));
  }

  Config config;
  config.profile = std::move(raw.profile);
  config.input = std::move(raw.input);
  config.output = std::move(raw.output);
  config.macros = std::move(raw.macros);
  config.keepDirectives = raw.keepDirectives;
  config.allowShadow = raw.allowShadow;
  config.tokens = raw.tokens;
  config.dumpRules = raw.dumpRules;
  config.check = raw.check;
  config.expandBlocks = raw.expandBlocks;
  config.expandDepth = raw.expandDepth;
  config.expandFixpoint = raw.expandFixpoint;

  for (auto & [name, lexer] : raw.lexers) {
    if (lexer.directivePrefix.empty()) {
      throw MacroError("lexer '" + name + "' in config '" + path + "' needs a non-empty directive_prefix");
    }
    std::optional<std::pair<std::string, std::string>> blockComment;
    if (lexer.blockComment.has_value()) {
      if (lexer.blockComment->size() != 2) {
        throw MacroError("lexer '" + name + "' in config '" + path + "' needs block_comment with exactly two strings");
      }
      blockComment = std::make_pair((*lexer.blockComment)[0],(*lexer.blockComment)[1]);
    }

    LexerProfile profile;
    profile.name = name;
    profile.directivePrefix = std::move(lexer.directivePrefix);
    profile.rawDirectives = lexer.rawDirectives;
    profile.lineComment = std::move(lexer.lineComment);
    profile.blockComment = std::move(blockComment);
    profile.stringDelims = std::move(lexer.stringDelims);
    profile.operators = std::move(lexer.operators);
    profile.indent = lexer.indent;
    profile.identPattern = std::move(lexer.identRegex);
    profile.numberPattern = std::move(lexer.numberRegex);
    config.lexers[name] = std::move(profile);
  }

  return config;
}
} // namespace macropp
