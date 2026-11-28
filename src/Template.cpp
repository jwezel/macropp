#include "macropp/Template.hpp"
#include <algorithm>
#include <cctype>
#include <sstream>
#include <unordered_map>

namespace macropp {
namespace {
constexpr int kMaxRenderDepth = 1000;

using LocalBindings = std::unordered_map<std::string, NodePtr>;

std::string RenderNode(
  const NodePtr & node,
  const std::string & source,
  const LevelTable & levels,
  int depth,
  const LocalBindings & locals,
  const ExpandCallback & expand,
  bool autoExpand
);

std::string TrimText(const std::string & text) {
  std::size_t begin = 0;
  std::size_t end = text.size();
  while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
    ++begin;
  }
  while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
    --end;
  }
  return text.substr(begin, end - begin);
}

std::string NormalizeText(const std::string & text) {
  std::string result;
  bool pendingSpace = false;
  for (const char ch : text) {
    if (std::isspace(static_cast<unsigned char>(ch)) != 0) {
      pendingSpace = !result.empty();
      continue;
    }
    if (pendingSpace) {
      result.push_back(' ');
      pendingSpace = false;
    }
    result.push_back(ch);
  }
  return result;
}

NodePtr ResolveName(const std::string & name, const NodePtr & node, const LocalBindings & locals) {
  const auto local = locals.find(name);
  if (local != locals.end()) {
    return local->second;
  }
  if (node && node->kind == Node::Kind::rule) {
    const auto found = node->captures.find(name);
    if (found != node->captures.end()) {
      return found->second;
    }
  }
  return nullptr;
}

std::vector<NodePtr> ChildrenOf(const NodePtr & node) {
  if (!node) {
    return {};
  }
  if (node->kind == Node::Kind::list) {
    return node->children;
  }
  return {node};
}

bool Truthy(const NodePtr & node) {
  if (!node) {
    return false;
  }
  if (node->kind == Node::Kind::list) {
    return !node->children.empty();
  }
  if (node->kind == Node::Kind::token) {
    return !node->token.text.empty();
  }
  return true;
}

NodePtr MakeIndexNode(std::size_t index, const LevelTable & levels) {
  auto node = std::make_shared<Node>();
  node->kind = Node::Kind::token;
  node->span = Span{0, 0, 1, 1};
  node->precedence = levels.atomBp();
  node->token.kind = TokenKind::number;
  node->token.text = std::to_string(index);
  node->token.span = node->span;
  return node;
}

std::string ApplyFilter(
  const TemplateFilter & filter,
  const std::string & text,
  const NodePtr & node,
  const LevelTable & levels,
  int depth,
  const LocalBindings & locals,
  const ExpandCallback & expand,
  bool autoExpand
) {
  if (filter.name == "paren") {
    if (node && node->kind == Node::Kind::rule && node->precedence < levels.atomBp()) {
      return "(" + text + ")";
    }
    return text;
  }
  if (filter.name == "norm") {
    return NormalizeText(text);
  }
  if (filter.name == "trim") {
    return TrimText(text);
  }
  if (filter.name == "join") {
    if (node && node->kind == Node::Kind::list) {
      const std::string separator = filter.argument.has_value()? *filter.argument: ", ";
      std::string result;
      for (std::size_t i = 0; i < node->children.size(); ++i) {
        if (i > 0) {
          result += separator;
        }
        result += RenderNode(node->children[i], std::string(), levels, depth + 1, locals, expand, autoExpand);
      }
      return result;
    }
    return text;
  }
  if (filter.name == "expand") {
    if (node && expand) {
      return expand(node, depth + 1);
    }
    return text;
  }
  throw MacroError("unknown template filter '" + filter.name + "'");
}

std::string RenderParts(
  const std::vector<TemplatePart> & parts,
  const NodePtr & node,
  const std::string & source,
  const LevelTable & levels,
  int depth,
  const LocalBindings & locals,
  const ExpandCallback & expand,
  bool autoExpand
) {
  std::string result;
  for (const auto & part : parts) {
    if (part.kind == TemplatePart::Kind::text) {
      result += part.text;
      continue;
    }
    if (part.kind == TemplatePart::Kind::subst) {
      const NodePtr value = ResolveName(part.name, node, locals);
      std::string text;
      if (autoExpand && value && value->kind == Node::Kind::group && expand) {
        text = expand(value, depth + 1);
      } else {
        text = RenderNode(value, source, levels, depth + 1, locals, expand, autoExpand);
      }
      for (const auto & filter : part.filters) {
        text = ApplyFilter(filter, text, value, levels, depth, locals, expand, autoExpand);
      }
      result += text;
      continue;
    }
    if (part.kind == TemplatePart::Kind::ifBlock) {
      const NodePtr value = ResolveName(part.name, node, locals);
      bool truthy = Truthy(value);
      if (part.negated) {
        truthy = !truthy;
      }
      if (truthy) {
        if (part.thenTemplate) {
          result += RenderParts(part.thenTemplate->parts, node, source, levels, depth, locals, expand, autoExpand);
        }
      } else if (part.elseTemplate) {
        result += RenderParts(part.elseTemplate->parts, node, source, levels, depth, locals, expand, autoExpand);
      }
      continue;
    }
    if (part.kind == TemplatePart::Kind::forBlock) {
      std::vector<std::vector<NodePtr>> lists;
      std::size_t count = static_cast<std::size_t>(-1);
      for (const auto & listName : part.listNames) {
        lists.push_back(ChildrenOf(ResolveName(listName, node, locals)));
        count = std::min(count, lists.back().size());
      }
      if (lists.empty()) {
        count = 0;
      }
      for (std::size_t index = 0; index < count; ++index) {
        LocalBindings loopLocals = locals;
        for (std::size_t i = 0; i < part.itemNames.size(); ++i) {
          loopLocals[part.itemNames[i]] = lists[i][index];
        }
        if (part.indexName.has_value()) {
          loopLocals[*part.indexName] = MakeIndexNode(index, levels);
        }
        if (part.bodyTemplate) {
          result += RenderParts(part.bodyTemplate->parts, node, source, levels, depth, loopLocals, expand, autoExpand);
        }
      }
    }
  }
  return result;
}

std::string RenderNode(
  const NodePtr & node,
  const std::string & source,
  const LevelTable & levels,
  int depth,
  const LocalBindings & locals,
  const ExpandCallback & expand,
  bool autoExpand
) {
  if (!node) {
    return std::string();
  }
  if (depth > kMaxRenderDepth) {
    throw MacroError("macro expansion exceeded the maximum depth");
  }

  switch (node->kind) {
    case Node::Kind::token:
    return node->token.text;

    case Node::Kind::group:
    if (node->raw.has_value()) {
      return *node->raw;
    }
    return
      node->openToken.text + RenderNode(node->inner, source, levels, depth + 1, locals, expand, autoExpand)
        + node->closeToken.text;

    case Node::Kind::list: {
      std::string result;
      for (std::size_t i = 0; i < node->children.size(); ++i) {
        if (i > 0) {
          result += node->separator;
        }
        result += RenderNode(node->children[i], source, levels, depth + 1, locals, expand, autoExpand);
      }
      return result;
    }

    case Node::Kind::rule:
    return RenderParts(node->rule->templ.parts, node, source, levels, depth, locals, expand, autoExpand);
  }
  return std::string();
}
} // namespace

std::string Render(
  const NodePtr & node,
  const std::string & source,
  const LevelTable & levels,
  int depth,
  const ExpandCallback & expand,
  bool autoExpand
) {
  return RenderNode(node, source, levels, depth, {}, expand, autoExpand);
}
} // namespace macropp
