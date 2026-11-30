#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <variant>
#include "macropp/Config.hpp"
#include "macropp/Directives.hpp"
#include "macropp/Lexer.hpp"
#include "macropp/Session.hpp"

#define CHECK_CONTAINS(haystack, needle)                                                         \
  do {                                                                                           \
    const std::string macropp_haystack = (haystack);                                             \
    CHECK_MESSAGE(                                                                               \
      macropp_haystack.find(needle) != std::string::npos,                                        \
      "expected to find: " << (needle) << "\nin output:\n" << macropp_haystack                   \
    );                                                                                           \
  } while (false)

TEST_CASE("multi-character operators") {
  const auto & profile = macropp::CLikeProfile();
  const auto tokens = macropp::Lex("a *% b -& c", profile);
  CHECK_EQ(tokens[1].text, "*%");
  CHECK_EQ(tokens[3].text, "-&");
}

TEST_CASE("builtin profile metadata") {
  CHECK_EQ(macropp::RawCLikeProfile().directivePrefix, "%%@");
  CHECK_EQ(macropp::JsonProfile().directivePrefix, "%%@");
  CHECK_EQ(macropp::PythonProfile().name, "python");
  CHECK(macropp::RawCLikeProfile().rawDirectives);
  CHECK_FALSE(macropp::PythonProfile().indent);
}

TEST_CASE("raw directive block") {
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
  CHECK_EQ(opens, 1);
  CHECK_EQ(rules, 1);
  CHECK_EQ(closes, 1);
}

TEST_CASE("custom identifier and number regexes") {
  auto custom = macropp::CLikeProfile();
  custom.identPattern = "[A-Za-z_][A-Za-z0-9_]*";
  custom.numberPattern = "0x[0-9A-Fa-f]+|[0-9]+";
  const auto tokens = macropp::Lex("0xFF foo 42", custom);
  REQUIRE(tokens.size() >= 4);
  CHECK(tokens[0].kind == macropp::TokenKind::number);
  CHECK_EQ(tokens[0].text, "0xFF");
  CHECK(tokens[1].kind == macropp::TokenKind::ident);
  CHECK_EQ(tokens[1].text, "foo");
  CHECK(tokens[2].kind == macropp::TokenKind::number);
  CHECK_EQ(tokens[2].text, "42");
}

TEST_CASE("basic add rule") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "1 + 41\n";
  CHECK_CONTAINS(session.process(source), "add(1, 41)");
}

TEST_CASE("multiplication precedence") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "//@mul [infixl mul] :a \"*\" :b:unary => mul(:a, :b)\n"
                             "a + b * c\n"
                             "a * b + c\n"
                             "a + b + c\n";
  const auto output = session.process(source);
  CHECK_CONTAINS(output, "add(a, mul(b, c))");
  CHECK_CONTAINS(output, "add(mul(a, b), c)");
  CHECK_CONTAINS(output, "add(add(a, b), c)");
}

TEST_CASE("mixfix with precedence") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "//@wrogglify [infixl mixfix] :a \"*%\" :b:add \"-&\" "
                             ":c:atom => wrogglify(:a, :b, :c)\n"
                             "name *% typePref + ext -& \".yaml\"\n";
  CHECK_CONTAINS(session.process(source), "wrogglify(name, add(typePref, ext), \".yaml\")");
}

TEST_CASE("repetition list") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@args [prefix] \"args\" :xs...(\",\") => call(:xs)\n"
                             "args a, b, c\n";
  CHECK_CONTAINS(session.process(source), "call(a, b, c)");
}

TEST_CASE("join filter") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@args [prefix] \"args\" :xs...(\",\") => "
                             "call(:xs|join(\"; \"))\n"
                             "args a, b, c\n";
  CHECK_CONTAINS(session.process(source), "call(a; b; c)");
}

TEST_CASE("call with argument list") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "//@call [infixl postfix] :f:atom \"(\" :args:list \")\" "
                             "=> :f(:args)\n"
                             "foo(1 + 2, 3)\n";
  CHECK_CONTAINS(session.process(source), "foo(add(1, 2), 3)");
}

TEST_CASE("paren filter") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "//@wrap [prefix] \"wrap\" :e:expr => :e|paren\n"
                             "wrap a + b\n";
  CHECK_CONTAINS(session.process(source), "(add(a, b))");
}

TEST_CASE("prefix unary") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@neg [prefix unary] \"-\" :x:unary => neg(:x)\n"
                             "//@mul [infixl mul] :a \"*\" :b:unary => mul(:a, :b)\n"
                             "-a * b\n";
  CHECK_CONTAINS(session.process(source), "mul(neg(a), b)");
}

TEST_CASE("postfix operator") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@bang [postfix postfix] :f:ident \"!\" => bang(:f)\n"
                             "a!\n";
  CHECK_CONTAINS(session.process(source), "bang(a)");
}

TEST_CASE("block-local rules") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "//@{\n"
                             "//@plus [infixl add] :a \"+\" :b:mul => plus(:a, :b)\n"
                             "1 + 2\n"
                             "//@}\n"
                             "3 + 4\n";
  const auto output = session.process(source);
  CHECK_CONTAINS(output, "plus(1, 2)");
  CHECK_CONTAINS(output, "add(3, 4)");
}

TEST_CASE("yaml configuration") {
  const auto path = std::filesystem::temp_directory_path() / "macropp_test_config.yaml";
  {
    std::ofstream out(path);
    out << "profile: custom\n"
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
  CHECK_EQ(config.profile.value_or(""), "custom");
  CHECK(config.keepDirectives.value_or(false));
  CHECK(config.expandBlocks.value_or(false));
  CHECK_EQ(config.expandDepth.value_or(0), 5);
  CHECK(config.expandFixpoint.value_or(false));
  CHECK_EQ(config.macros.size(), 2);
  CHECK_EQ(config.macros[0], "one.macro");
  const auto lexer = config.lexers.find("custom");
  CHECK(lexer != config.lexers.end());
  if (lexer != config.lexers.end()) {
    CHECK_EQ(lexer->second.directivePrefix, "/@");
    CHECK_FALSE(lexer->second.identPattern.empty());
    CHECK_FALSE(lexer->second.numberPattern.empty());
    macropp::Session session(lexer->second);
    const std::string source = "/@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n1 + 2\n";
    CHECK_CONTAINS(session.process(source), "add(1, 2)");
  }
  std::filesystem::remove(path);
}

TEST_CASE("alternation capture shapes") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@op [infixl add] :a \"+\" :b:mul | :a \"-\" :b:mul => op(:a, :b)\n"
                             "a + b\n"
                             "a - b\n";
  const auto output = session.process(source);
  const auto first = output.find("op(a, b)");
  CHECK(first != std::string::npos);
  if (first != std::string::npos) {
    CHECK(output.find("op(a, b)", first + 1) != std::string::npos);
  }
}

TEST_CASE("prefix trigger alternation") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@kw [prefix] (\"if\"|\"while\") :c:expr => kw(:c)\n"
                             "if x\n"
                             "while y\n";
  const auto output = session.process(source);
  CHECK_CONTAINS(output, "kw(x)");
  CHECK_CONTAINS(output, "kw(y)");
}

TEST_CASE("group repetition separator") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@args [prefix] \"args\" \"(\" (:x:expr)...(\",\") \")\" => list(:x)\n"
                             "args(a, b, c)\n";
  CHECK_CONTAINS(session.process(source), "list(a, b, c)");
}

TEST_CASE("group repetition plus") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@seq [prefix] \"seq\" (:x:expr \";\")+ => seq(:x)\n"
                             "seq a; b;\n";
  CHECK_CONTAINS(session.process(source), "seq(a, b)");
}

TEST_CASE("template if else") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@opt [prefix] \"opt\" :x:expr? => {% if :x %}yes(:x){% else %}none{% endif %}\n"
                             "opt a\n"
                             "opt\n";
  const auto output = session.process(source);
  CHECK_CONTAINS(output, "yes(a)");
  CHECK_CONTAINS(output, "none");
}

TEST_CASE("template for loop") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@args [prefix] \"args\" :xs...(\",\") => {% for x in :xs %}<:x>{% endfor %}\n"
                             "args a, b, c\n";
  CHECK_CONTAINS(session.process(source), "<a><b><c>");
}

TEST_CASE("template zip loop") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@pairs [prefix] \"pairs\" (:a:ident \"=\" :b:number \";\")+ => "
                             "{% for a, b in zip(:a, :b) %}:a=:b; {% endfor %}\n"
                             "pairs x=1; y=2;\n";
  CHECK_CONTAINS(session.process(source), "x=1; y=2;");
}

TEST_CASE("explicit block expansion") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "//@wrap [stmt 0] \"wrap\" :body:block => wrapped :body|expand\n"
                             "wrap { 1 + 2; }\n";
  CHECK_CONTAINS(session.process(source), "wrapped { add(1, 2); }");
}

TEST_CASE("automatic block expansion") {
  macropp::Session session(macropp::CLikeProfile(), false, false, true);
  const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "//@wrap [stmt 0] \"wrap\" :body:block => wrapped :body\n"
                             "wrap { 1 + 2; }\n";
  CHECK_CONTAINS(session.process(source), "wrapped { add(1, 2); }");
}

TEST_CASE("fixpoint block expansion") {
  macropp::Session session(macropp::CLikeProfile(), false, false, false, 20, true);
  const std::string source = "//@a [prefix] \"a\" => b\n"
                             "//@b [prefix] \"b\" => c\n"
                             "//@wrap [prefix] \"wrap\" :body:block => :body|expand\n"
                             "wrap { a }\n";
  CHECK_CONTAINS(session.process(source), "{ c }");
}

TEST_CASE("repetition backtracking") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@split [prefix] \"split\" :xs... :last:expr => xs=[:xs] last=[:last]\n"
                             "split a b c\n";
  CHECK_CONTAINS(session.process(source), "xs=[a, b] last=[c]");
}

TEST_CASE("separated repetition backtracking") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@split [prefix] \"split\" :xs...(\",\") :last:expr => xs=[:xs] last=[:last]\n"
                             "split a, b, c\n";
  CHECK_CONTAINS(session.process(source), "xs=[a, b] last=[c]");
}

TEST_CASE("indented block") {
  macropp::Session session(macropp::PythonIndentProfile());
  const std::string source = "#@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "#@def [prefix] \"def\" :name:ident \"(\" \")\" \":\" :body:block "
                             "=> def :name():\\n:body|expand\n"
                             "def foo():\n"
                             "    1 + 2\n";
  CHECK_CONTAINS(session.process(source), "def foo():\n    add(1, 2)");
}

TEST_CASE("nested indentation") {
  macropp::Session session(macropp::PythonIndentProfile());
  const std::string source = "#@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "#@def [prefix] \"def\" :name:ident \"(\" \")\" \":\" :body:block "
                             "=> def :name():\\n:body|expand\n"
                             "#@if [prefix] \"if\" :cond:expr \":\" :body:block => if :cond:\\n:body|expand\n"
                             "def foo():\n"
                             "    if x:\n"
                             "        1 + 2\n";
  const auto output = session.process(source);
  CHECK_CONTAINS(output, "def foo():");
  CHECK_CONTAINS(output, "if x:");
  CHECK_CONTAINS(output, "add(1, 2)");
}

TEST_CASE("backslash continuation") {
  macropp::Session session(macropp::PythonIndentProfile());
  const std::string source = "#@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "x = 1 + \\\n"
                             "    2\n";
  CHECK_CONTAINS(session.process(source), "x = add(1, 2)");
}

TEST_CASE("directive inside indented suite") {
  macropp::Session session(macropp::PythonIndentProfile());
  const std::string source = "#@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "#@def [prefix] \"def\" :name:ident \"(\" \")\" \":\" :body:block "
                             "=> def :name():\\n:body|expand\n"
                             "def foo():\n"
                             "    1 + 2\n"
                             "    #@mul [infixl mul] :a \"*\" :b:unary => mul(:a, :b)\n"
                             "    3 * 4\n";
  const auto output = session.process(source);
  CHECK_CONTAINS(output, "def foo():\n    add(1, 2)");
  CHECK_CONTAINS(output, "    mul(3, 4)");
}

TEST_CASE("macro spans directive line") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "1 +\n"
                             "//@mul [infixl mul] :a \"*\" :b:unary => mul(:a, :b)\n"
                             "2 * 3\n";
  CHECK_CONTAINS(session.process(source), "add(1, mul(2, 3))");
}

TEST_CASE("macro spans directive-only block") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "1 +\n"
                             "//@{ export\n"
                             "//@mul [infixl mul] :a \"*\" :b:unary => mul(:a, :b)\n"
                             "//@}\n"
                             "2 * 3\n";
  CHECK_CONTAINS(session.process(source), "add(1, mul(2, 3))");
}

TEST_CASE("macro spans code-containing block") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@wrap [prefix] \"wrap\" :body:block => wrapped :body\n"
                             "wrap {\n"
                             "//@{\n"
                             "x\n"
                             "//@}\n"
                             "}\n";
  CHECK_CONTAINS(session.process(source), "wrapped {");
}

TEST_CASE("block profile switch") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "//@{ profile=python_indent\n"
                             "#@def [prefix] \"def\" :name:ident \"(\" \")\" \":\" :body:block "
                             "=> def :name():\\n:body|expand\n"
                             "def foo():\n"
                             "    1 + 2\n"
                             "#@}\n"
                             "1 + 2\n";
  const auto output = session.process(source);
  CHECK_CONTAINS(output, "def foo():\n    add(1, 2)");
  CHECK_CONTAINS(output, "add(1, 2)");
}

TEST_CASE("profile-aware recursive expansion") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string source = "//@def [prefix] \"def\" :name:ident \"(\" \")\" \":\" :body:block "
                             "=> DEF(:name):\\n:body|expand\n"
                             "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                             "//@{ profile=python_indent\n"
                             "def outer():\n"
                             "    def inner():\n"
                             "        1 + 2\n"
                             "#@}\n";
  const auto output = session.process(source);
  CHECK_CONTAINS(output, "DEF(inner):");
  CHECK_CONTAINS(output, "add(1, 2)");
}

TEST_CASE("profile-changing captured body") {
  macropp::Session session(macropp::CLikeProfile());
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
  CHECK_CONTAINS(output, "wrapped {");
  CHECK_CONTAINS(output, "DEF(foo):");
  CHECK_CONTAINS(output, "add(1, 2)");
}

TEST_CASE("files filter") {
  macropp::Session session(macropp::CLikeProfile());
  const std::string definitions = "//@{ files=*.cpp export\n"
                                  "//@add [infixl add] :a \"+\" :b:mul => add(:a, :b)\n"
                                  "//@}\n";
  session.process(definitions, "defs.macro");
  CHECK_CONTAINS(session.process("1 + 2\n", "sample.cpp"), "add(1, 2)");
  CHECK(session.process("1 + 2\n", "sample.py").find("add(1, 2)") == std::string::npos);
}

TEST_CASE("registered filter callback") {
  macropp::Session session(macropp::CLikeProfile());
  session.registerFilter(
    "upper",
    [](const macropp::FilterContext & context, const std::optional<std::string> &) {
      std::string text = context.text;
      for (auto & ch : text) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
      }
      return text;
    }
  );
  const std::string source = "//@wrap [prefix] \"wrap\" :x:expr => W(:x|upper)\n"
                             "wrap name\n"
                             "wrap 42\n"
                             "wrap \"text\"\n";
  const auto output = session.process(source);
  CHECK_CONTAINS(output, "W(NAME)");
  CHECK_CONTAINS(output, "W(42)");
  CHECK_CONTAINS(output, "W(\"TEXT\")");
}
