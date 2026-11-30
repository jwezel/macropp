#include "pythonpp/ir.hpp"
#include <cctype>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>

namespace py::ir {
namespace {
std::string Sanitize(const std::string & name) {
  std::string result;
  result.reserve(name.size());
  for (const char ch : name) {
    if (std::isalnum(static_cast<unsigned char>(ch)) != 0 || ch == '_') {
      result.push_back(ch);
    } else {
      result.push_back('_');
    }
  }
  return result;
}

std::string ClassVarName(const std::string & name) {
  return "__cls_" + Sanitize(name);
}

std::string ModuleFunctionName(const std::string & name) {
  return "__init_module_" + Sanitize(name);
}

bool CurrentGenerator = false;

bool ContainsYield(const Block & block);

bool ContainsYield(const StmtPtr & stmt) {
  if (std::dynamic_pointer_cast<Yield>(stmt) || std::dynamic_pointer_cast<YieldFrom>(stmt)) {
    return true;
  }
  if (const auto ifStmt = std::dynamic_pointer_cast<If>(stmt)) {
    for (const auto & branch : ifStmt->branches) {
      if (ContainsYield(branch.body)) {
        return true;
      }
    }
    return ContainsYield(ifStmt->elseBody);
  }
  if (const auto whileStmt = std::dynamic_pointer_cast<While>(stmt)) {
    return ContainsYield(whileStmt->body);
  }
  if (const auto forRange = std::dynamic_pointer_cast<ForRange>(stmt)) {
    return ContainsYield(forRange->body);
  }
  if (const auto forStmt = std::dynamic_pointer_cast<For>(stmt)) {
    return ContainsYield(forStmt->body);
  }
  if (const auto tryStmt = std::dynamic_pointer_cast<Try>(stmt)) {
    if (ContainsYield(tryStmt->body) || ContainsYield(tryStmt->elseBody) || ContainsYield(tryStmt->finallyBody)) {
      return true;
    }
    for (const auto & handler : tryStmt->handlers) {
      if (ContainsYield(handler.body)) {
        return true;
      }
    }
  }
  return false;
}

bool ContainsYield(const Block & block) {
  for (const auto & stmt : block.body) {
    if (ContainsYield(stmt)) {
      return true;
    }
  }
  return false;
}

bool IsExceptionName(const std::string & name) {
  static const std::set<std::string> names = {
    "BaseException",
    "Exception",
    "ValueError",
    "TypeError",
    "ZeroDivisionError",
    "KeyError",
    "IndexError",
    "AttributeError",
    "NameError",
    "RuntimeError",
    "StopIteration",
    "AssertionError",
    "ImportError",
    "SystemExit",
  };
  return names.count(name) != 0;
}

std::string EmitArgs(const std::vector<ExprPtr> & args, const std::string & frame);

std::string EmitNumber(const std::string & text) {
  if (text.find('.') != std::string::npos || text.find('e') != std::string::npos || text.find('E') != std::string::npos) {
    return "py::Float(" + text + ")";
  }
  return "py::Int(\"" + text + "\")";
}

std::string EscapeString(const std::string & text) {
  std::string result;
  result.reserve(text.size());
  for (const char ch : text) {
    switch (ch) {
      case '\\':
      result += "\\\\";
      break;

      case '"':
      result += "\\\"";
      break;

      case '\n':
      result += "\\n";
      break;

      case '\t':
      result += "\\t";
      break;

      case '\r':
      result += "\\r";
      break;

      default:
      result.push_back(ch);
      break;
    }
  }
  return result;
}

std::string BinaryFunction(const std::string & op) {
  if (op == "+") {
    return "py::add";
  }
  if (op == "-") {
    return "py::sub";
  }
  if (op == "*") {
    return "py::mul";
  }
  if (op == "/") {
    return "py::truediv";
  }
  if (op == "//") {
    return "py::floordiv";
  }
  if (op == "%") {
    return "py::mod";
  }
  if (op == "**") {
    return "py::pow_";
  }
  if (op == "&") {
    return "py::bit_and";
  }
  if (op == "|") {
    return "py::bit_or";
  }
  if (op == "^") {
    return "py::bit_xor";
  }
  if (op == "<<") {
    return "py::shl";
  }
  if (op == ">>") {
    return "py::shr";
  }
  return "py::binary_op";
}

std::string EmitExpr(const ExprPtr & expr, const std::string & frame) {
  if (const auto name = std::dynamic_pointer_cast<Name>(expr)) {
    if (IsExceptionName(name->id)) {
      return "py::ExceptionClass(\"" + name->id + "\")";
    }
    return frame + "->get(\"" + name->id + "\")";
  }
  if (const auto number = std::dynamic_pointer_cast<Number>(expr)) {
    return EmitNumber(number->text);
  }
  if (const auto string = std::dynamic_pointer_cast<String>(expr)) {
    return "py::Str(\"" + EscapeString(string->text) + "\")";
  }
  if (const auto constant = std::dynamic_pointer_cast<Constant>(expr)) {
    if (constant->text == "True") {
      return "py::True()";
    }
    if (constant->text == "False") {
      return "py::False()";
    }
    if (constant->text == "None") {
      return "py::None()";
    }
    throw std::runtime_error("pythonpp: unknown constant '" + constant->text + "'");
  }
  if (const auto unary = std::dynamic_pointer_cast<Unary>(expr)) {
    std::string function = "py::neg";
    if (unary->op == "not") {
      function = "py::not_";
    } else if (unary->op == "~") {
      function = "py::invert";
    }
    return function + "(" + EmitExpr(unary->operand, frame) + ")";
  }
  if (const auto compare = std::dynamic_pointer_cast<Compare>(expr)) {
    std::string function;
    if (compare->op == "==") {
      function = "py::eq";
    } else if (compare->op == "!=") {
      function = "py::ne";
    } else if (compare->op == "<") {
      function = "py::lt";
    } else if (compare->op == "<=") {
      function = "py::le";
    } else if (compare->op == ">") {
      function = "py::gt";
    } else if (compare->op == ">=") {
      function = "py::ge";
    } else if (compare->op == "in") {
      return "py::contains(" + EmitExpr(compare->rhs, frame) + ", " + EmitExpr(compare->lhs, frame) + ")";
    } else if (compare->op == "not in") {
      return "py::not_in(" + EmitExpr(compare->lhs, frame) + ", " + EmitExpr(compare->rhs, frame) + ")";
    } else if (compare->op == "is") {
      function = "py::is_";
    } else if (compare->op == "is not") {
      function = "py::is_not";
    } else {
      function = "py::compare_op";
    }
    return function + "(" + EmitExpr(compare->lhs, frame) + ", " + EmitExpr(compare->rhs, frame) + ")";
  }
  if (const auto boolOp = std::dynamic_pointer_cast<BoolOp>(expr)) {
    const std::string function = boolOp->op == "and"? "py::and_": "py::or_";
    return function + "(" + EmitExpr(boolOp->lhs, frame) + ", [&]() { return " + EmitExpr(boolOp->rhs, frame) + "; })";
  }
  if (const auto list = std::dynamic_pointer_cast<ListExpr>(expr)) {
    return "py::MakeList({" + EmitArgs(list->items, frame) + "})";
  }
  if (const auto tuple = std::dynamic_pointer_cast<TupleExpr>(expr)) {
    return "py::MakeTuple({" + EmitArgs(tuple->items, frame) + "})";
  }
  if (const auto dict = std::dynamic_pointer_cast<DictExpr>(expr)) {
    std::string result;
    for (std::size_t i = 0; i < dict->items.size(); ++i) {
      if (i > 0) {
        result += ", ";
      }
      result += "{" + EmitExpr(dict->items[i].first, frame) + ", " + EmitExpr(dict->items[i].second, frame) + "}";
    }
    return "py::MakeDict({" + result + "})";
  }
  if (const auto set = std::dynamic_pointer_cast<SetExpr>(expr)) {
    return "py::MakeSet({" + EmitArgs(set->items, frame) + "})";
  }
  if (const auto slice = std::dynamic_pointer_cast<Slice>(expr)) {
    const std::string start = slice->start? EmitExpr(slice->start, frame): "py::None()";
    const std::string stop = slice->stop? EmitExpr(slice->stop, frame): "py::None()";
    const std::string step = slice->step? EmitExpr(slice->step, frame): "py::None()";
    return "py::slice(" + EmitExpr(slice->object, frame) + ", " + start + ", " + stop + ", " + step + ")";
  }
  if (const auto comp = std::dynamic_pointer_cast<Comp>(expr)) {
    const std::string childFrame = "__comp_frame";
    std::string result;
    result += "([&]() -> py::Value {\n";
    result += "      py::Value __comp = ";
    if (comp->kind == CompKind::list) {
      result += "py::MakeList({});\n";
    } else if (comp->kind == CompKind::set) {
      result += "py::MakeSet({});\n";
    } else {
      result += "py::MakeDict({});\n";
    }
    result += "      py::FramePtr __comp_frame = py::MakeFrame(" + frame + ");\n";
    result += "      for (py::Value __item : py::iter(" + EmitExpr(comp->iterable, frame) + ")) {\n";
    result += "        __comp_frame->set(\"" + comp->var + "\", __item);\n";
    if (comp->condition) {
      result += "        if (py::truth(" + EmitExpr(comp->condition, childFrame) + ")) {\n";
    }
    if (comp->kind == CompKind::list) {
      result += "          py::append(__comp, " + EmitExpr(comp->element, childFrame) + ");\n";
    } else if (comp->kind == CompKind::set) {
      result += "          py::set_add(__comp, " + EmitExpr(comp->element, childFrame) + ");\n";
    } else {
      result += "          py::setitem(__comp, " + EmitExpr(comp->key, childFrame) + ", " + EmitExpr(comp->element, childFrame)
        + ");\n";
    }
    if (comp->condition) {
      result += "        }\n";
    }
    result += "      }\n";
    result += "      return __comp;\n";
    result += "    }())";
    return result;
  }
  if (const auto subscript = std::dynamic_pointer_cast<Subscript>(expr)) {
    return "py::getitem(" + EmitExpr(subscript->object, frame) + ", " + EmitExpr(subscript->index, frame) + ")";
  }
  if (const auto attribute = std::dynamic_pointer_cast<Attribute>(expr)) {
    return "py::getattr(" + EmitExpr(attribute->object, frame) + ", \"" + attribute->name + "\")";
  }
  if (const auto method = std::dynamic_pointer_cast<MethodCall>(expr)) {
    return
      "py::call_method(" + EmitExpr(method->object, frame) + ", \"" + method->method + "\", {" + EmitArgs(method->args, frame)
        + "})";
  }
  if (const auto binary = std::dynamic_pointer_cast<Binary>(expr)) {
    return BinaryFunction(binary->op) + "(" + EmitExpr(binary->lhs, frame) + ", " + EmitExpr(binary->rhs, frame) + ")";
  }
  if (const auto call = std::dynamic_pointer_cast<Call>(expr)) {
    if (const auto callee = std::dynamic_pointer_cast<Name>(call->callee)) {
      if (callee->id == "print") {
        return "py::print(" + EmitArgs(call->args, frame) + ")";
      }
      if (callee->id == "len") {
        return "py::len(" + EmitArgs(call->args, frame) + ")";
      }
      if (callee->id == "set") {
        if (call->args.empty()) {
          return "py::MakeSet({})";
        }
        return "py::MakeSet(py::iter(" + EmitArgs(call->args, frame) + "))";
      }
      if (callee->id == "tuple") {
        if (call->args.empty()) {
          return "py::MakeTuple({})";
        }
        return "py::MakeTuple(py::iter(" + EmitArgs(call->args, frame) + "))";
      }
      if (callee->id == "list") {
        if (call->args.empty()) {
          return "py::MakeList({})";
        }
        return "py::MakeList(py::iter(" + EmitArgs(call->args, frame) + "))";
      }
      if (callee->id == "range") {
        std::string start = "py::Int(\"0\")";
        std::string stop;
        std::string step = "py::Int(\"1\")";
        if (call->args.size() == 1) {
          stop = EmitExpr(call->args[0], frame);
        } else if (call->args.size() == 2) {
          start = EmitExpr(call->args[0], frame);
          stop = EmitExpr(call->args[1], frame);
        } else if (call->args.size() == 3) {
          start = EmitExpr(call->args[0], frame);
          stop = EmitExpr(call->args[1], frame);
          step = EmitExpr(call->args[2], frame);
        } else {
          throw std::runtime_error("pythonpp: range() takes one to three arguments");
        }
        return "py::MakeList(py::range(" + start + ", " + stop + ", " + step + "))";
      }
      if (IsExceptionName(callee->id)) {
        return "py::MakeException(\"" + callee->id + "\", {" + EmitArgs(call->args, frame) + "})";
      }
    }
    return "py::call(" + EmitExpr(call->callee, frame) + ", {" + EmitArgs(call->args, frame) + "})";
  }
  throw std::runtime_error("pythonpp: unsupported expression in IR");
}

std::string EmitArgs(const std::vector<ExprPtr> & args, const std::string & frame) {
  std::string result;
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (i > 0) {
      result += ", ";
    }
    result += EmitExpr(args[i], frame);
  }
  return result;
}

void EmitStmt(const StmtPtr & stmt, std::ostream & out, const std::string & indent, const std::string & frame);

void EmitFunctionValue(const Function & function, std::ostream & out, const std::string & indent, const std::string & frame) {
  const bool generator = ContainsYield(function.body);
  out << (generator? "py::MakeGeneratorFunction": "py::MakeFunction") << "(\"" << function.name << "\", [__parent = " << frame
    << "](std::vector<py::Value> __args) -> " << (generator? "py::Generator": "py::Value") << " {\n";
  out << indent << "  py::FramePtr __frame = py::MakeFrame(__parent);\n";
  for (std::size_t i = 0; i < function.params.size(); ++i) {
    out << indent << "  __frame->set(\"" << function.params[i] << "\", __args.at(" << i << "));\n";
  }
  const bool previousGenerator = CurrentGenerator;
  CurrentGenerator = generator;
  for (const auto & stmt : function.body.body) {
    EmitStmt(stmt, out, indent + "  ", "__frame");
  }
  CurrentGenerator = previousGenerator;
  out << indent <<(generator? "  co_return;\n": "  return py::None();\n");
  out << indent << "})";
}

void EmitClass(const Class & klass, std::ostream & out, const std::string & indent, const std::string & frame) {
  const std::string className = ClassVarName(klass.name);
  out << indent << "{\n";
  out << indent << "  auto " << className << " = py::MakeClassPtr(\"" << klass.name << "\");\n";
  for (const auto & base : klass.bases) {
    if (IsExceptionName(base)) {
      out << indent << "  " << className << "->bases.push_back(py::ExceptionClass(\"" << base << "\"));\n";
    } else {
      out << indent << "  " << className << "->bases.push_back(py::AsClass(" << frame << "->get(\"" << base << "\")));\n";
    }
  }
  for (const auto & stmt : klass.body.body) {
    if (const auto function = std::dynamic_pointer_cast<Function>(stmt)) {
      out << indent << "  " << className << "->methods.push_back({\"" << function->name << "\", ";
      EmitFunctionValue(*function, out, indent + "  ", frame);
      out << "});\n";
    } else if (!std::dynamic_pointer_cast<Pass>(stmt)) {
      throw std::runtime_error("pythonpp: only methods and pass are supported in a class body");
    }
  }
  out << indent << "  " << frame << "->set(\"" << klass.name << "\", " << className << ");\n";
  out << indent << "}\n";
}

void EmitStmt(const StmtPtr & stmt, std::ostream & out, const std::string & indent, const std::string & frame) {
  if (const auto assign = std::dynamic_pointer_cast<Assign>(stmt)) {
    if (const auto target = std::dynamic_pointer_cast<Name>(assign->target)) {
      out << indent << frame << "->set(\"" << target->id << "\", " << EmitExpr(assign->value, frame) << ");\n";
      return;
    }
    if (const auto subscript = std::dynamic_pointer_cast<Subscript>(assign->target)) {
      out << indent << "py::setitem(" << EmitExpr(subscript->object, frame) << ", " << EmitExpr(subscript->index, frame) << ", " << EmitExpr(
        assign->value,
        frame
      ) << ");\n";
      return;
    }
    if (const auto slice = std::dynamic_pointer_cast<Slice>(assign->target)) {
      const std::string start = slice->start? EmitExpr(slice->start, frame): "py::None()";
      const std::string stop = slice->stop? EmitExpr(slice->stop, frame): "py::None()";
      const std::string step = slice->step? EmitExpr(slice->step, frame): "py::None()";
      out << indent << "py::setslice(" << EmitExpr(slice->object, frame) << ", " << start << ", " << stop << ", " << step
        << ", " << EmitExpr(assign->value, frame) << ");\n";
      return;
    }
    if (const auto attribute = std::dynamic_pointer_cast<Attribute>(assign->target)) {
      out << indent << "py::setattr(" << EmitExpr(attribute->object, frame) << ", \"" << attribute->name << "\", " << EmitExpr(
        assign->value,
        frame
      ) << ");\n";
      return;
    }
    throw std::runtime_error("pythonpp: unsupported assignment target in IR");
  }
  if (const auto augAssign = std::dynamic_pointer_cast<AugAssign>(stmt)) {
    const std::string function = BinaryFunction(augAssign->op);
    const std::string value = EmitExpr(augAssign->value, frame);
    if (const auto target = std::dynamic_pointer_cast<Name>(augAssign->target)) {
      out
        << indent
        << frame
        << "->set(\""
        << target->id
        << "\", "
        << function
        << "("
        << frame
        << "->get(\""
        << target->id
        << "\"), "
        << value
        << "));\n";
      return;
    }
    if (const auto attribute = std::dynamic_pointer_cast<Attribute>(augAssign->target)) {
      const std::string object = EmitExpr(attribute->object, frame);
      out
        << indent
        << "py::setattr("
        << object
        << ", \""
        << attribute->name
        << "\", "
        << function
        << "(py::getattr("
        << object
        << ", \""
        << attribute->name
        << "\"), "
        << value
        << "));\n";
      return;
    }
    if (const auto subscript = std::dynamic_pointer_cast<Subscript>(augAssign->target)) {
      const std::string object = EmitExpr(subscript->object, frame);
      const std::string index = EmitExpr(subscript->index, frame);
      out
        << indent
        << "py::setitem("
        << object
        << ", "
        << index
        << ", "
        << function
        << "(py::getitem("
        << object
        << ", "
        << index
        << "), "
        << value
        << "));\n";
      return;
    }
    if (const auto slice = std::dynamic_pointer_cast<Slice>(augAssign->target)) {
      const std::string start = slice->start? EmitExpr(slice->start, frame): "py::None()";
      const std::string stop = slice->stop? EmitExpr(slice->stop, frame): "py::None()";
      const std::string step = slice->step? EmitExpr(slice->step, frame): "py::None()";
      out << indent << "([&]() { py::Value __target = " << EmitExpr(slice->object, frame) << "; py::Value __start = " << start
        << "; py::Value __stop = " << stop << "; py::Value __step = " << step
        << "; py::setslice(__target, __start, __stop, __step, " << function << "(py::slice(__target, __start, __stop, __step), "
        << value << ")); }());\n";
      return;
    }
    throw std::runtime_error("pythonpp: unsupported augmented assignment target in IR");
  }
  if (const auto ret = std::dynamic_pointer_cast<Return>(stmt)) {
    if (CurrentGenerator) {
      out << indent << "co_return;\n";
    } else {
      out << indent << "return " << EmitExpr(ret->value, frame) << ";\n";
    }
    return;
  }
  if (const auto yieldStmt = std::dynamic_pointer_cast<Yield>(stmt)) {
    if (!CurrentGenerator) {
      throw std::runtime_error("pythonpp: yield outside a generator function");
    }
    out << indent << "co_yield " << EmitExpr(yieldStmt->value, frame) << ";\n";
    return;
  }
  if (const auto yieldFrom = std::dynamic_pointer_cast<YieldFrom>(stmt)) {
    if (!CurrentGenerator) {
      throw std::runtime_error("pythonpp: yield from outside a generator function");
    }
    out << indent << "for (py::Value __item : py::iter(" << EmitExpr(yieldFrom->value, frame) << ")) {\n";
    out << indent << "  co_yield __item;\n";
    out << indent << "}\n";
    return;
  }
  if (const auto expr = std::dynamic_pointer_cast<ExprStmt>(stmt)) {
    out << indent << EmitExpr(expr->value, frame) << ";\n";
    return;
  }
  if (const auto raiseStmt = std::dynamic_pointer_cast<Raise>(stmt)) {
    if (!raiseStmt->value) {
      out << indent << "throw;\n";
    } else {
      out << indent << "py::raise_exception(" << EmitExpr(raiseStmt->value, frame);
      if (raiseStmt->cause) {
        out << ", " << EmitExpr(raiseStmt->cause, frame);
      }
      out << ");\n";
    }
    return;
  }
  if (const auto tryStmt = std::dynamic_pointer_cast<Try>(stmt)) {
    out << indent << "{\n";
    if (!tryStmt->finallyBody.body.empty()) {
      out << indent << "  py::Finally __finally_guard([&]() {\n";
      for (const auto & child : tryStmt->finallyBody.body) {
        EmitStmt(child, out, indent + "    ", frame);
      }
      out << indent << "  });\n";
    }
    out << indent << "  bool __no_error = false;\n";
    out << indent << "  try {\n";
    for (const auto & child : tryStmt->body.body) {
      EmitStmt(child, out, indent + "    ", frame);
    }
    out << indent << "    __no_error = true;\n";
    out << indent << "  } catch (py::PyError & __err) {\n";
    if (tryStmt->handlers.empty()) {
      out << indent << "    throw;\n";
    } else {
      for (std::size_t i = 0; i < tryStmt->handlers.size(); ++i) {
        const auto & handler = tryStmt->handlers[i];
        out << indent << "    " <<(i == 0? "if": "else if") << " (py::exception_matches(__err, \"" << handler.type << "\")) {\n";
        if (!handler.name.empty()) {
          out << indent << "      " << frame << "->set(\"" << handler.name << "\", __err.value);\n";
        }
        out << indent << "      py::ExceptionContextGuard __context_guard(__err.value);\n";
        for (const auto & child : handler.body.body) {
          EmitStmt(child, out, indent + "      ", frame);
        }
        out << indent << "    } ";
      }
      out << "else {\n";
      out << indent << "      throw;\n";
      out << indent << "    }\n";
    }
    out << indent << "  }\n";
    if (!tryStmt->elseBody.body.empty()) {
      out << indent << "  if (__no_error) {\n";
      for (const auto & child : tryStmt->elseBody.body) {
        EmitStmt(child, out, indent + "    ", frame);
      }
      out << indent << "  }\n";
    }
    out << indent << "}\n";
    return;
  }
  if (const auto klass = std::dynamic_pointer_cast<Class>(stmt)) {
    EmitClass(*klass, out, indent, frame);
    return;
  }
  if (const auto function = std::dynamic_pointer_cast<Function>(stmt)) {
    out << indent << frame << "->set(\"" << function->name << "\", ";
    EmitFunctionValue(*function, out, indent, frame);
    out << ");\n";
    return;
  }
  if (const auto ifStmt = std::dynamic_pointer_cast<If>(stmt)) {
    for (std::size_t i = 0; i < ifStmt->branches.size(); ++i) {
      const auto & branch = ifStmt->branches[i];
      if (i == 0) {
        out << indent << "if (py::truth(" << EmitExpr(branch.condition, frame) << ")) {\n";
      } else {
        out << " else if (py::truth(" << EmitExpr(branch.condition, frame) << ")) {\n";
      }
      for (const auto & child : branch.body.body) {
        EmitStmt(child, out, indent + "  ", frame);
      }
      out << indent << "}";
    }
    if (!ifStmt->elseBody.body.empty()) {
      out << " else {\n";
      for (const auto & child : ifStmt->elseBody.body) {
        EmitStmt(child, out, indent + "  ", frame);
      }
      out << indent << "}";
    }
    out << '\n';
    return;
  }
  if (const auto whileStmt = std::dynamic_pointer_cast<While>(stmt)) {
    out << indent << "while (py::truth(" << EmitExpr(whileStmt->condition, frame) << ")) {\n";
    for (const auto & child : whileStmt->body.body) {
      EmitStmt(child, out, indent + "  ", frame);
    }
    out << indent << "}\n";
    return;
  }
  if (const auto forRange = std::dynamic_pointer_cast<ForRange>(stmt)) {
    out << indent << "for (py::Value __item : py::range(" << EmitExpr(forRange->start, frame) << ", " << EmitExpr(
      forRange->stop,
      frame
    ) << ", " << EmitExpr(forRange->step, frame) << ")) {\n";
    out << indent << "  " << frame << "->set(\"" << forRange->var << "\", __item);\n";
    for (const auto & child : forRange->body.body) {
      EmitStmt(child, out, indent + "  ", frame);
    }
    out << indent << "}\n";
    return;
  }
  if (const auto forStmt = std::dynamic_pointer_cast<For>(stmt)) {
    if (const auto call = std::dynamic_pointer_cast<Call>(forStmt->iterable)) {
      if (const auto callee = std::dynamic_pointer_cast<Name>(call->callee)) {
        if (callee->id == "range") {
          std::string start = "py::Int(\"0\")";
          std::string stop;
          std::string step = "py::Int(\"1\")";
          if (call->args.size() == 1) {
            stop = EmitExpr(call->args[0], frame);
          } else if (call->args.size() == 2) {
            start = EmitExpr(call->args[0], frame);
            stop = EmitExpr(call->args[1], frame);
          } else if (call->args.size() == 3) {
            start = EmitExpr(call->args[0], frame);
            stop = EmitExpr(call->args[1], frame);
            step = EmitExpr(call->args[2], frame);
          } else {
            throw std::runtime_error("pythonpp: range() takes one to three arguments");
          }
          out << indent << "for (py::Value __item : py::range(" << start << ", " << stop << ", " << step << ")) {\n";
          out << indent << "  " << frame << "->set(\"" << forStmt->var << "\", __item);\n";
          for (const auto & child : forStmt->body.body) {
            EmitStmt(child, out, indent + "  ", frame);
          }
          out << indent << "}\n";
          return;
        }
      }
    }
    out << indent << "for (py::Value __item : py::iter(" << EmitExpr(forStmt->iterable, frame) << ")) {\n";
    out << indent << "  " << frame << "->set(\"" << forStmt->var << "\", __item);\n";
    for (const auto & child : forStmt->body.body) {
      EmitStmt(child, out, indent + "  ", frame);
    }
    out << indent << "}\n";
    return;
  }
  if (const auto global = std::dynamic_pointer_cast<Global>(stmt)) {
    for (const auto & name : global->names) {
      out << indent << frame << "->declareGlobal(\"" << name << "\");\n";
    }
    return;
  }
  if (const auto nonlocal = std::dynamic_pointer_cast<Nonlocal>(stmt)) {
    for (const auto & name : nonlocal->names) {
      out << indent << frame << "->declareNonlocal(\"" << name << "\");\n";
    }
    return;
  }
  if (const auto import = std::dynamic_pointer_cast<Import>(stmt)) {
    for (const auto & item : import->items) {
      const auto dot = item.module.find('.');
      if (dot != std::string::npos && item.local == item.module.substr(0, dot)) {
        out << indent << "py::GetModule(\"" << item.module << "\");\n";
        out << indent << frame << "->set(\"" << item.local << "\", py::GetModule(\"" << item.local << "\"));\n";
      } else {
        out << indent << frame << "->set(\"" << item.local << "\", py::GetModule(\"" << item.module << "\"));\n";
      }
    }
    return;
  }
  if (const auto fromImport = std::dynamic_pointer_cast<FromImport>(stmt)) {
    for (const auto & item : fromImport->items) {
      out
        << indent
        << frame
        << "->set(\""
        << item.local
        << "\", py::getattr(py::GetModule(\""
        << fromImport->module
        << "\"), \""
        << item.name
        << "\"));\n";
    }
    return;
  }
  if (std::dynamic_pointer_cast<Pass>(stmt)) {
    out << indent << ";\n";
    return;
  }
  if (std::dynamic_pointer_cast<Break>(stmt)) {
    out << indent << "break;\n";
    return;
  }
  if (std::dynamic_pointer_cast<Continue>(stmt)) {
    out << indent << "continue;\n";
    return;
  }
  throw std::runtime_error("pythonpp: unsupported statement in IR");
}
} // namespace

void emit(const Module & module, std::ostream & out) {
  out << "#include <pythonpp/runtime.hpp>\n";
  out << "#include <iostream>\n\n";
  out << "int main() {\n";
  out << "  py::FramePtr __frame = py::MakeFrame();\n";
  for (const auto & stmt : module.body) {
    EmitStmt(stmt, out, "  ", "__frame");
  }
  out << "  return 0;\n";
  out << "}\n";
}

void emit(const Program & program, std::ostream & out) {
  out << "#include <pythonpp/runtime.hpp>\n";
  out << "#include <iostream>\n\n";
  for (const auto & module : program.modules) {
    out << "py::ModulePtr " << ModuleFunctionName(module.name) << "();\n";
  }
  out << "\nint main() {\n";
  for (const auto & module : program.modules) {
    out << "  py::RegisterModule(\"" << module.name << "\", []() { return " << ModuleFunctionName(module.name) << "(); });\n";
  }
  out << "  py::GetModule(\"" << program.main << "\");\n";
  out << "  return 0;\n";
  out << "}\n\n";
  for (const auto & module : program.modules) {
    out << "py::ModulePtr " << ModuleFunctionName(module.name) << "() {\n";
    out << "  auto __module = py::MakeModule(\"" << module.name << "\");\n";
    out << "  py::FramePtr __frame = py::MakeFrame();\n";
    out << "  __module->frame = __frame;\n";
    out << "  __module->isPackage = " <<(module.isPackage? "true": "false") << ";\n";
    for (const auto & stmt : module.body) {
      EmitStmt(stmt, out, "  ", "__frame");
    }
    out << "  return __module;\n";
    out << "}\n\n";
  }
}
} // namespace py::ir
