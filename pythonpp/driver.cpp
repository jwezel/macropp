#include <cctype>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include "macropp/Lexer.hpp"
#include "macropp/Session.hpp"
#include "pythonpp/filter.hpp"

namespace {
namespace fs = std::filesystem;

std::string ReadAll(std::istream & stream) {
  std::ostringstream buffer;
  buffer << stream.rdbuf();
  return buffer.str();
}

std::string ReadFile(const fs::path & path) {
  std::ifstream stream(path);
  if (!stream) {
    throw macropp::MacroError("could not open input file '" + path.string() + "'");
  }
  return ReadAll(stream);
}

std::string TrimLeft(std::string text) {
  std::size_t start = 0;
  while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start])) != 0) {
    ++start;
  }
  return text.substr(start);
}

std::string ModuleName(const std::string & text) {
  std::size_t end = 0;
  while (end < text.size()) {
    const auto ch = static_cast<unsigned char>(text[end]);
    if (std::isalnum(ch) == 0 && text[end] != '_' && text[end] != '.') {
      break;
    }
    ++end;
  }
  return text.substr(0, end);
}

std::vector<std::string> SplitComma(const std::string & text) {
  std::vector<std::string> result;
  std::size_t start = 0;
  while (start <= text.size()) {
    const auto comma = text.find(',', start);
    result.push_back(text.substr(start, comma == std::string::npos? std::string::npos: comma - start));
    if (comma == std::string::npos) {
      break;
    }
    start = comma + 1;
  }
  return result;
}

std::vector<std::string> DiscoverImports(const std::string & source) {
  static const std::set<std::string> builtins = {"math", "sys", "__future__",};
  std::vector<std::string> result;
  std::istringstream stream(source);
  std::string line;
  while (std::getline(stream, line)) {
    line = TrimLeft(line);
    if (line.rfind("import ", 0) == 0) {
      for (const auto & part : SplitComma(line.substr(7))) {
        const auto name = ModuleName(TrimLeft(part));
        if (!name.empty() && builtins.count(name) == 0) {
          result.push_back(name);
        }
      }
      continue;
    }
    if (line.rfind("from ", 0) == 0) {
      const auto afterFrom = TrimLeft(line.substr(5));
      const auto name = ModuleName(afterFrom);
      if (name.empty() || builtins.count(name) != 0) {
        continue;
      }
      result.push_back(name);
      const auto importPos = afterFrom.find(" import ");
      if (importPos == std::string::npos) {
        continue;
      }
      for (const auto & part : SplitComma(afterFrom.substr(importPos + 8))) {
        const auto imported = ModuleName(TrimLeft(part));
        if (!imported.empty() && imported != "*") {
          result.push_back(name + "." + imported);
        }
      }
    }
  }
  return result;
}

struct ModuleSource {
  std::string name;
  fs::path path;
  bool isPackage = false;
};

void AddModule(const std::string & name, const fs::path & root, std::set<std::string> & seen, std::deque<ModuleSource> & queue) {
  std::string prefix;
  fs::path path = root;
  std::size_t start = 0;
  while (start <= name.size()) {
    const auto dot = name.find('.', start);
    const auto part = name.substr(start, dot == std::string::npos? std::string::npos: dot - start);
    if (part.empty()) {
      break;
    }
    if (!prefix.empty()) {
      prefix += ".";
    }
    prefix += part;
    path /= part;

    const fs::path init = path / "__init__.py";
    fs::path module = path;
    module += ".py";
    if (fs::exists(init)) {
      if (seen.insert(prefix).second) {
        queue.push_back(ModuleSource{prefix, init, true});
      }
    } else if (fs::exists(module)) {
      if (seen.insert(prefix).second) {
        queue.push_back(ModuleSource{prefix, module, false});
      }
      break;
    } else {
      break;
    }
    if (dot == std::string::npos) {
      break;
    }
    start = dot + 1;
  }
}
} // namespace

int main(int argc, char ** argv) {
  if (argc != 4) {
    std::cerr << "usage: pythonpp_driver <macro-file> <input.py> <output.cpp>\n";
    return 2;
  }

  const std::string macroFile = argv[1];
  fs::path inputPath = argv[2];
  const std::string outputPath = argv[3];

  try {
    const bool mainIsPackage = inputPath.filename() == "__init__.py";
    const std::string mainName = mainIsPackage? inputPath.parent_path().filename().string(): inputPath.stem().string();
    const fs::path root = inputPath.parent_path();

    std::vector<ModuleSource> modules;
    std::set<std::string> seen;
    std::deque<ModuleSource> queue;
    queue.push_back(ModuleSource{mainName, inputPath, mainIsPackage});
    seen.insert(mainName);

    while (!queue.empty()) {
      ModuleSource current = queue.front();
      queue.pop_front();
      modules.push_back(current);
      const std::string source = ReadFile(current.path);
      for (const auto & name : DiscoverImports(source)) {
        if (seen.count(name) == 0) {
          AddModule(name, root, seen, queue);
        }
      }
    }

    std::ofstream out(outputPath);
    if (!out) {
      throw macropp::MacroError("could not open output file '" + outputPath + "'");
    }
    out
      << "#include \"pythonpp/ir.hpp\"\n"
      << "#include <iostream>\n"
      << "\n"
      << "int main() {\n"
      << "  py::ir::Program __program;\n"
      << "  __program.main = \""
      << mainName
      << "\";\n";

    for (const auto & module : modules) {
      macropp::Session session(macropp::PythonIndentProfile());
      pythonpp::RegisterFilters(session);
      session.loadMacroFile(macroFile);
      const std::string source = ReadFile(module.path);
      const std::string result = session.process(source, module.path.string());
      out << "  {\n" << "    py::ir::Module __module(\"" << module.name << "\", " << (module.isPackage? "true": "false")
        << ");\n" << "    py::ir::Block & __block = __module;\n" << result << "    __program.add(__module);\n" << "  }\n";
    }

    out << "  py::ir::emit(__program, std::cout);\n" << "  return 0;\n" << "}\n";
    return 0;
  } catch (const macropp::MacroError & error) {
    std::cerr << "pythonpp: error: " << error.what() << '\n';
    return 1;
  }
}
