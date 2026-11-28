#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include "macropp/Config.hpp"
#include "macropp/Directives.hpp"
#include "macropp/Lexer.hpp"
#include "macropp/Session.hpp"

namespace {
void CheckContains(const std::string & haystack, const std::string & needle, const char * testName) {
  if (haystack.find(needle) == std::string::npos) {
    std::cerr
      << "FAIL: "
      << testName
      << "\n"
      << "  expected to find: "
      << needle
      << "\n"
      << "  in output:\n"
      << haystack
      << "\n";
    std::exit(1);
  }
}

void CheckEqual(const std::string & actual, const std::string & expected, const char * testName) {
  if (actual != expected) {
    std::cerr << "FAIL: " << testName << "\n" << "  expected: " << expected << "\n" << "  actual:   " << actual << "\n";
    std::exit(1);
  }
}
} // namespace

int main() {
  const auto & profile = macropp::CLikeProfile();

  {
    const auto tokens = macropp::Lex("a *% b -& c", profile);
    CheckEqual(tokens[1].text, "*%", "multi-character operator *%");
    CheckEqual(tokens[3].text, "-&", "multi-character operator -&");
  }

  {
    CheckEqual(macropp::RawCLikeProfile().directivePrefix, "%%@", "raw profile prefix");
    CheckEqual(macropp::JsonProfile().directivePrefix, "%%@", "json profile prefix");
    CheckEqual(macropp::PythonProfile().name, "python", "python profile name");
    if (!macropp::RawCLikeProfile().rawDirectives || macropp::PythonProfile().indent) {
      std::cerr << "FAIL: builtin profile flags\n";
      return 1;
    }
  }

  {
    const std::string source = "%%@{\n"
                               "add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "%%@}\n"
                               "1 + 2\n";
    const auto pieces = macropp::ScanDirectives(source, macropp::RawCLikeProfile(), {});
    int opens = 0;
    int rules = 0;
    int closes = 0;
    for (const auto & piece : pieces) {
      if (!std::holds_alternative<macropp::DirectivePiece>(piece)) {
        continue;
      }
      const auto kind = std::get<macropp::DirectivePiece>(piece).kind;
      if (kind == macropp::DirectivePiece::Kind::blockOpen) {
        ++opens;
      } else if (kind == macropp::DirectivePiece::Kind::rule) {
        ++rules;
      } else if (kind == macropp::DirectivePiece::Kind::blockClose) {
        ++closes;
      }
    }
    if (opens != 1 || rules != 1 || closes != 1) {
      std::cerr << "FAIL: raw directive block\n";
      return 1;
    }
  }

  {
    auto custom = macropp::CLikeProfile();
    custom.identPattern = "[A-Za-z_][A-Za-z0-9_]*";
    custom.numberPattern = "0x[0-9A-Fa-f]+|[0-9]+";
    const auto tokens = macropp::Lex("0xFF foo 42", custom);
    if (
      tokens[0].kind != macropp::TokenKind::number
        || tokens[0].text != "0xFF"
        || tokens[1].kind != macropp::TokenKind::ident
        || tokens[1].text != "foo"
        || tokens[2].kind != macropp::TokenKind::number
        || tokens[2].text != "42"
    ) {
      std::cerr << "FAIL: custom identifier/number regexes\n";
      return 1;
    }
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "1 + 41\n";
    CheckContains(session.process(source), "add(1, 41)", "basic add");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "//@mul [infixl mul] :a \"*\" :b:unary => mul(:a, :b)\n"
                               "a + b * c\n"
                               "a * b + c\n"
                               "a + b + c\n";
    const auto output = session.process(source);
    CheckContains(output, "add(a, mul(b, c))", "multiplication precedence");
    CheckContains(output, "add(mul(a, b), c)", "addition lower than mult");
    CheckContains(output, "add(add(a, b), c)", "left associativity");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "//@wrogglify [infixl mixfix] :a \"*%\" :b:add \"-&\" "
                               ":c:atom => wrogglify(:a, :b, :c)\n"
                               "name *% typePref + ext -& \".yaml\"\n";
    CheckContains(session.process(source), "wrogglify(name, add(typePref, ext), \".yaml\")", "mixfix with precedence");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@args [prefix] \"args\" :xs...(\",\") => call(:xs)\n"
                               "args a, b, c\n";
    CheckContains(session.process(source), "call(a, b, c)", "repetition list");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@args [prefix] \"args\" :xs...(\",\") => "
                               "call(:xs|join(\"; \"))\n"
                               "args a, b, c\n";
    CheckContains(session.process(source), "call(a; b; c)", "join filter");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "//@call [infixl postfix] :f:atom \"(\" :args:list \")\" "
                               "=> :f(:args)\n"
                               "foo(1 + 2, 3)\n";
    CheckContains(session.process(source), "foo(add(1, 2), 3)", "call with argument list");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "//@wrap [prefix] \"wrap\" :e:expr => :e|paren\n"
                               "wrap a + b\n";
    CheckContains(session.process(source), "(add(a, b))", "paren filter");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@neg [prefix unary] \"-\" :x:unary => neg(:x)\n"
                               "//@mul [infixl mul] :a \"*\" :b:unary => mul(:a, :b)\n"
                               "-a * b\n";
    CheckContains(session.process(source), "mul(neg(a), b)", "prefix unary");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@bang [postfix postfix] :f:ident \"!\" => bang(:f)\n"
                               "a!\n";
    CheckContains(session.process(source), "bang(a)", "postfix operator");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "//@{\n"
                               "//@plus [infixl add] :a \"+\" :b:mul => plus(:a, :b)\n"
                               "1 + 2\n"
                               "//@}\n"
                               "3 + 4\n";
    const auto output = session.process(source);
    CheckContains(output, "plus(1, 2)", "block-local rule");
    CheckContains(output, "add(3, 4)", "outer rule after block");
  }

  {
    const auto path = std::filesystem::temp_directory_path() / "macropp_test_config.yaml";
    {
      std::ofstream out(path);
      out
        << "profile: custom\n"
             "keep_directives: true\n"
             "expand_blocks: true\n"
             "expand_depth: 5\n"
             "expand_fixpoint: true\n"
             "macros:\n"
             "  - one.macro\n"
             "  - two.macro\n"
             "lexers:\n"
             "  custom:\n"
             "    directive_prefix: \"/@\"\n"
             "    line_comment: \"//\"\n"
             "    block_comment: [\"/*\", \"*/\"]\n"
             "    string_delims: [\"\\\"\", \"'\"]\n"
             "    operators: [\"+\", \"(\", \")\", \";\"]\n"
             "    ident_re: \"[A-Za-z_][A-Za-z0-9_]*\"\n"
             "    number_re: \"0x[0-9A-Fa-f]+|[0-9]+\"\n";
    }
    const auto config = macropp::LoadConfig(path.string());
    CheckEqual(config.profile.value_or(""), "custom", "yaml profile");
    if (!config.keepDirectives.value_or(false)) {
      std::cerr << "FAIL: yaml boolean option\n";
      return 1;
    }
    if (!config.expandBlocks.value_or(false) || config.expandDepth.value_or(0) != 5 || !config.expandFixpoint.value_or(false)) {
      std::cerr << "FAIL: yaml expansion options\n";
      return 1;
    }
    if (config.macros.size() != 2 || config.macros[0] != "one.macro") {
      std::cerr << "FAIL: yaml macros list\n";
      return 1;
    }
    const auto lexer = config.lexers.find("custom");
    if (
      lexer == config.lexers.end()
        || lexer->second.directivePrefix != "/@"
        || lexer->second.identPattern.empty()
        || lexer->second.numberPattern.empty()
    ) {
      std::cerr << "FAIL: yaml custom lexer\n";
      return 1;
    }
    macropp::Session session(lexer->second);
    const std::string source = "/@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n1 + 2\n";
    CheckContains(session.process(source), "add(1, 2)", "yaml custom lexer session");
    std::filesystem::remove(path);
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@op [infixl add] :a \"+\" :b:mul | :a \"-\" :b:mul => op(:a, :b)\n"
                               "a + b\n"
                               "a - b\n";
    const auto output = session.process(source);
    const auto first = output.find("op(a, b)");
    if (first == std::string::npos || output.find("op(a, b)", first + 1) == std::string::npos) {
      std::cerr << "FAIL: alternation capture shapes did not match both branches\n" << output;
      return 1;
    }
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@kw [prefix] (\"if\"|\"while\") :c:expr => kw(:c)\n"
                               "if x\n"
                               "while y\n";
    const auto output = session.process(source);
    CheckContains(output, "kw(x)", "prefix trigger alternation");
    CheckContains(output, "kw(y)", "prefix trigger alternation second branch");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@args [prefix] \"args\" \"(\" (:x:expr)...(\",\") \")\" => list(:x)\n"
                               "args(a, b, c)\n";
    CheckContains(session.process(source), "list(a, b, c)", "group repetition separator");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@seq [prefix] \"seq\" (:x:expr \";\")+ => seq(:x)\n"
                               "seq a; b;\n";
    CheckContains(session.process(source), "seq(a, b)", "group repetition plus");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@opt [prefix] \"opt\" :x:expr? => {% if :x %}yes(:x){% else %}none{% endif %}\n"
                               "opt a\n"
                               "opt\n";
    const auto output = session.process(source);
    CheckContains(output, "yes(a)", "template if branch");
    CheckContains(output, "none", "template else branch");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@args [prefix] \"args\" :xs...(\",\") => {% for x in :xs %}<:x>{% endfor %}\n"
                               "args a, b, c\n";
    CheckContains(session.process(source), "<a><b><c>", "template for loop");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@pairs [prefix] \"pairs\" (:a:ident \"=\" :b:number \";\")+ => "
                               "{% for a, b in zip(:a, :b) %}:a=:b; {% endfor %}\n"
                               "pairs x=1; y=2;\n";
    CheckContains(session.process(source), "x=1; y=2;", "template zip loop");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "//@wrap [stmt 0] \"wrap\" :body:block => wrapped :body|expand\n"
                               "wrap { 1 + 2; }\n";
    CheckContains(session.process(source), "wrapped { add(1, 2); }", "explicit block expansion");
  }

  {
    macropp::Session session(profile, false, false, true);
    const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "//@wrap [stmt 0] \"wrap\" :body:block => wrapped :body\n"
                               "wrap { 1 + 2; }\n";
    CheckContains(session.process(source), "wrapped { add(1, 2); }", "automatic block expansion");
  }

  {
    macropp::Session session(profile, false, false, false, 20, true);
    const std::string source = "//@a [prefix] \"a\" => b\n"
                               "//@b [prefix] \"b\" => c\n"
                               "//@wrap [prefix] \"wrap\" :body:block => :body|expand\n"
                               "wrap { a }\n";
    CheckContains(session.process(source), "{ c }", "fixpoint block expansion");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@split [prefix] \"split\" :xs... :last:expr => xs=[:xs] last=[:last]\n"
                               "split a b c\n";
    CheckContains(session.process(source), "xs=[a, b] last=[c]", "repetition backtracking");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@split [prefix] \"split\" :xs...(\",\") :last:expr => xs=[:xs] last=[:last]\n"
                               "split a, b, c\n";
    CheckContains(session.process(source), "xs=[a, b] last=[c]", "separated repetition backtracking");
  }

  {
    macropp::Session session(macropp::PythonIndentProfile());
    const std::string source = "#@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "#@def [prefix] \"def\" :name:ident \"(\" \")\" \":\" :body:block "
                               "=> def :name():\\n:body|expand\n"
                               "def foo():\n"
                               "    1 + 2\n";
    CheckContains(session.process(source), "def foo():\n    add(1, 2)", "indented block");
  }

  {
    macropp::Session session(macropp::PythonIndentProfile());
    const std::string source = "#@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "#@def [prefix] \"def\" :name:ident \"(\" \")\" \":\" :body:block "
                               "=> def :name():\\n:body|expand\n"
                               "#@if [prefix] \"if\" :cond:expr \":\" :body:block => if :cond:\\n:body|expand\n"
                               "def foo():\n"
                               "    if x:\n"
                               "        1 + 2\n";
    const auto output = session.process(source);
    CheckContains(output, "def foo():", "nested indentation outer");
    CheckContains(output, "if x:", "nested indentation inner");
    CheckContains(output, "add(1, 2)", "nested indentation macro");
  }

  {
    macropp::Session session(macropp::PythonIndentProfile());
    const std::string source = "#@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "x = 1 + \\\n"
                               "    2\n";
    CheckContains(session.process(source), "x = add(1, 2)", "backslash continuation");
  }

  {
    macropp::Session session(macropp::PythonIndentProfile());
    const std::string source = "#@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "#@def [prefix] \"def\" :name:ident \"(\" \")\" \":\" :body:block "
                               "=> def :name():\\n:body|expand\n"
                               "def foo():\n"
                               "    1 + 2\n"
                               "    #@mul [infixl mul] :a \"*\" :b:unary => mul(:a, :b)\n"
                               "    3 * 4\n";
    const auto output = session.process(source);
    CheckContains(output, "def foo():\n    add(1, 2)", "directive inside indented suite");
    CheckContains(output, "    mul(3, 4)", "directive inside suite following code");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "1 +\n"
                               "//@mul [infixl mul] :a \"*\" :b:unary => mul(:a, :b)\n"
                               "2 * 3\n";
    CheckContains(session.process(source), "add(1, mul(2, 3))", "macro spans directive line");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "1 +\n"
                               "//@{ export\n"
                               "//@mul [infixl mul] :a \"*\" :b:unary => mul(:a, :b)\n"
                               "//@}\n"
                               "2 * 3\n";
    CheckContains(session.process(source), "add(1, mul(2, 3))", "macro spans directive-only block");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@wrap [prefix] \"wrap\" :body:block => wrapped :body\n"
                               "wrap {\n"
                               "//@{\n"
                               "x\n"
                               "//@}\n"
                               "}\n";
    CheckContains(session.process(source), "wrapped {", "macro spans code-containing block");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "//@{ profile=python_indent\n"
                               "#@def [prefix] \"def\" :name:ident \"(\" \")\" \":\" :body:block "
                               "=> def :name():\\n:body|expand\n"
                               "def foo():\n"
                               "    1 + 2\n"
                               "#@}\n"
                               "1 + 2\n";
    const auto output = session.process(source);
    CheckContains(output, "def foo():\n    add(1, 2)", "block profile switch");
    CheckContains(output, "add(1, 2)", "outer profile after block");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@def [prefix] \"def\" :name:ident \"(\" \")\" \":\" :body:block "
                               "=> DEF(:name):\\n:body|expand\n"
                               "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "//@{ profile=python_indent\n"
                               "def outer():\n"
                               "    def inner():\n"
                               "        1 + 2\n"
                               "#@}\n";
    const auto output = session.process(source);
    CheckContains(output, "DEF(inner):", "profile-aware recursive expansion");
    CheckContains(output, "add(1, 2)", "profile-aware expansion macro");
  }

  {
    macropp::Session session(profile);
    const std::string source = "//@def [prefix] \"def\" :name:ident \"(\" \")\" \":\" :body:block "
                               "=> DEF(:name):\\n:body|expand\n"
                               "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                               "//@wrap [prefix] \"wrap\" :body:block => wrapped :body|expand\n"
                               "wrap {\n"
                               "//@{ profile=python_indent\n"
                               "def foo():\n"
                               "    1 + 2\n"
                               "#@}\n"
                               "}\n";
    const auto output = session.process(source);
    CheckContains(output, "wrapped {", "profile-changing captured body");
    CheckContains(output, "DEF(foo):", "profile-changing body expansion");
    CheckContains(output, "add(1, 2)", "profile-changing body macro");
  }

  {
    macropp::Session session(profile);
    const std::string definitions = "//@{ files=*.cpp export\n"
                                    "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                                    "//@}\n";
    session.process(definitions, "defs.macro");
    CheckContains(session.process("1 + 2\n", "sample.cpp"), "add(1, 2)", "files filter match");
    if (session.process("1 + 2\n", "sample.py").find("add(1, 2)") != std::string::npos) {
      std::cerr << "FAIL: files filter should not match sample.py\n";
      return 1;
    }
  }

  std::cout << "core tests passed\n";
  return 0;
}
