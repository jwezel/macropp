#include "pythonpp/filter.hpp"
#include <optional>
#include <string>

namespace pythonpp {
namespace {
std::string IrFilter(const macropp::FilterContext & context, const std::optional<std::string> &) {
  if (!context.node) {
    return context.text;
  }
  if (context.node->kind != macropp::Node::Kind::token) {
    return context.text;
  }
  switch (context.node->token.kind) {
    case macropp::TokenKind::ident:
    return "py::ir::name(\"" + context.node->token.text + "\")";

    case macropp::TokenKind::number:
    return "py::ir::number(\"" + context.node->token.text + "\")";

    case macropp::TokenKind::string:
    return "py::ir::string(" + context.node->token.text + ")";

    case macropp::TokenKind::indent:
    case macropp::TokenKind::dedent:
    case macropp::TokenKind::eof:
    return "nullptr";

    default:
    return context.text;
  }
}
} // namespace

void RegisterFilters(macropp::Session & session) {
  session.registerFilter("ir", IrFilter);
}
} // namespace pythonpp
