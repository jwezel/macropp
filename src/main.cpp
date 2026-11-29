#if defined(__APPLE__) && defined(__clang__)
#  ifndef _LIBCPP_ENABLE_CXX20_REMOVED_TYPE_TRAITS
#    define _LIBCPP_ENABLE_CXX20_REMOVED_TYPE_TRAITS
#  endif
#endif

#include <type_traits>
#include <clipp.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>
#include "macropp/Config.hpp"
#include "macropp/Lexer.hpp"
#include "macropp/Session.hpp"

namespace {
std::string ReadAll(std::istream & stream) {
  std::ostringstream buffer;
  buffer << stream.rdbuf();
  return buffer.str();
}

std::string KindName(macropp::TokenKind kind) {
  switch (kind) {
    case macropp::TokenKind::ident:
    return "ident";

    case macropp::TokenKind::number:
    return "number";

    case macropp::TokenKind::string:
    return "string";

    case macropp::TokenKind::op:
    return "op";

    case macropp::TokenKind::punct:
    return "punct";

    case macropp::TokenKind::indent:
    return "indent";

    case macropp::TokenKind::dedent:
    return "dedent";

    case macropp::TokenKind::eof:
    return "eof";
  }
  return "unknown";
}

std::string FindConfigPath(int argc, char ** argv) {
  for (int i = 1; i < argc; ++i) {
    const std::string argument = argv[i];
    if (argument == "--config" || argument == "-c") {
      if (i + 1 < argc) {
        return argv[i + 1];
      }
    } else if (argument.rfind("--config=", 0) == 0) {
      return argument.substr(9);
    }
  }
  return {};
}
} // namespace

int main(int argc, char ** argv) {
  const std::string preScannedConfig = FindConfigPath(argc, argv);
  std::optional<macropp::Config> config;
  if (!preScannedConfig.empty()) {
    try {
      config = macropp::LoadConfig(preScannedConfig);
    } catch (const macropp::MacroError & error) {
      std::cerr << "macropp: error: " << error.what() << '\n';
      return 1;
    }
  }

  std::string configPath = preScannedConfig;
  std::string profileName = config && config->profile? *config->profile: "c_like";
  std::string inputPath = config && config->input? *config->input: "";
  std::string outputPath = config && config->output? *config->output: "";
  std::vector<std::string> cliMacroFiles;
  std::vector<std::string> macroFiles = config? config->macros: std::vector<std::string>{};
  bool tokens = config && config->tokens && *config->tokens;
  bool dumpRules = config && config->dumpRules && *config->dumpRules;
  bool check = config && config->check && *config->check;
  bool keepDirectives = config && config->keepDirectives && *config->keepDirectives;
  bool allowShadow = config && config->allowShadow && *config->allowShadow;
  bool expandBlocks = config && config->expandBlocks && *config->expandBlocks;
  int expandDepth = config && config->expandDepth? *config->expandDepth: 20;
  bool expandFixpoint = config && config->expandFixpoint && *config->expandFixpoint;
  bool listProfiles = false;
  bool showVersion = false;
  bool showHelp = false;

  clipp::group cli = clipp::group(
    (clipp::option("-h", "--help").set(showHelp)) % "show this help page",
    (clipp::option("-c", "--config") & clipp::value("file", configPath)) % "load YAML options from a file",
    (clipp::option("-p", "--profile") & clipp::value("profile", profileName)) % "lexer profile",
    (clipp::option("--list-profiles").set(listProfiles)) % "list available lexer profiles and exit",
    clipp::repeatable(
      clipp::option("-m", "--macros") & clipp::value("file", cliMacroFiles)
    ) % "load a .macro file before processing (repeatable)",
    (clipp::option("-o", "--output") & clipp::value("file", outputPath)) % "write output to this file",
    (clipp::option("-t", "--tokens").set(tokens)) % "print the token stream and exit",
    (clipp::option("--dump-rules").set(dumpRules)) % "print loaded rules and exit",
    (clipp::option("--check").set(check)) % "parse and report errors without writing output",
    (clipp::option("--keep-directives").set(keepDirectives)) % "keep directive lines instead of blanking them",
    (clipp::option("--allow-shadow").set(allowShadow)) % "allow later definitions to replace earlier ones",
    (clipp::option("--expand-blocks").set(expandBlocks)) % "expand macros inside captured :block bodies",
    (clipp::option("--expand-depth") & clipp::value("N", expandDepth)) % "maximum recursive block expansion depth",
    (clipp::option("--expand-fixpoint").set(expandFixpoint)) % "repeat block expansion until stable",
    (clipp::option("--version").set(showVersion)) % "show version",
    clipp::opt_value("input", inputPath) % "input file; reads stdin when omitted"
  );

  if (!clipp::parse(argc, argv, cli)) {
    std::cerr << clipp::make_man_page(cli, "macropp");
    return 1;
  }

  if (showVersion) {
    std::cout << "macropp-cpp 0.15.0\n";
    return 0;
  }

  if (showHelp) {
    std::cout << clipp::make_man_page(cli, "macropp");
    return 0;
  }

  try {
    macroFiles.insert(macroFiles.end(), cliMacroFiles.begin(), cliMacroFiles.end());

    std::unordered_map<std::string, macropp::LexerProfile> profiles;
    profiles["c_like"] = macropp::CLikeProfile();
    profiles["raw_c_like"] = macropp::RawCLikeProfile();
    profiles["python"] = macropp::PythonProfile();
    profiles["python_indent"] = macropp::PythonIndentProfile();
    profiles["json"] = macropp::JsonProfile();
    if (config) {
      for (const auto & [name, profile] : config->lexers) {
        profiles[name] = profile;
      }
    }

    std::vector<std::string> profileNames;
    profileNames.reserve(profiles.size());
    for (const auto & entry : profiles) {
      profileNames.push_back(entry.first);
    }
    std::sort(profileNames.begin(), profileNames.end());

    if (listProfiles) {
      for (const auto & name : profileNames) {
        const bool builtin = name == "c_like"
          || name == "raw_c_like"
          || name == "python"
          || name == "python_indent"
          || name == "json";
        std::cout << name <<(builtin? " (builtin)": "") << '\n';
      }
      return 0;
    }

    const auto profileIt = profiles.find(profileName);
    if (profileIt == profiles.end()) {
      std::string choices;
      for (const auto & name : profileNames) {
        if (!choices.empty()) {
          choices += ", ";
        }
        choices += name;
      }
      throw macropp::MacroError("unknown lexer profile '" + profileName + "'; choose one of " + choices);
    }
    const auto & profile = profileIt->second;

    std::string source;
    if (!inputPath.empty()) {
      std::ifstream stream(inputPath);
      if (!stream) {
        throw macropp::MacroError("could not open input file '" + inputPath + "'");
      }
      source = ReadAll(stream);
    } else {
      source = ReadAll(std::cin);
    }

    if (tokens) {
      for (const auto & token : macropp::Lex(source, profile)) {
        if (token.kind == macropp::TokenKind::eof) {
          continue;
        }
        std::cout << token.span.line << ':' << token.span.column << '\t' << KindName(token.kind) << '\t' << token.text << '\n';
      }
      return 0;
    }

    macropp::Session session(profile, allowShadow, keepDirectives, expandBlocks, expandDepth, expandFixpoint, profiles);
    for (const auto & macroFile : macroFiles) {
      session.loadMacroFile(macroFile);
    }

    const std::string result = session.process(source, inputPath);

    if (dumpRules) {
      for (const auto & rule : session.allRules()) {
        std::cout
          << rule->name
          << ": "
          << rule->fixity
          << " level='"
          << rule->level
          << "' bp="
          << rule->levelBp
          << " trigger='"
          << rule->trigger
          << "'\n";
      }
      return 0;
    }

    if (check) {
      return 0;
    }

    if (!outputPath.empty()) {
      std::ofstream stream(outputPath);
      if (!stream) {
        throw macropp::MacroError("could not open output file '" + outputPath + "'");
      }
      stream << result;
    } else {
      std::cout << result;
    }
    return 0;
  } catch (const macropp::MacroError & error) {
    std::cerr << "macropp: error: " << error.what() << '\n';
    return 1;
  }
}
