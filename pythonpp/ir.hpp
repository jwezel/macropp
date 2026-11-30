#pragma once

#include <memory>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

namespace py::ir {
struct Expr;
using ExprPtr = std::shared_ptr<Expr>;

struct Stmt;
using StmtPtr = std::shared_ptr<Stmt>;

struct Expr {
  virtual ~Expr() = default;
};

struct Name : Expr {
  explicit Name(std::string text): id(std::move(text)) {}

  std::string id;
};

struct Number : Expr {
  explicit Number(std::string text): text(std::move(text)) {}

  std::string text;
};

struct String : Expr {
  explicit String(std::string text): text(std::move(text)) {}

  std::string text;
};

struct Constant : Expr {
  explicit Constant(std::string text): text(std::move(text)) {}

  std::string text;
};

struct Binary : Expr {
  Binary(std::string op, ExprPtr lhs, ExprPtr rhs): op(std::move(op)), lhs(std::move(lhs)), rhs(std::move(rhs)) {}

  std::string op;
  ExprPtr lhs;
  ExprPtr rhs;
};

struct Compare : Expr {
  Compare(std::string op, ExprPtr lhs, ExprPtr rhs): op(std::move(op)), lhs(std::move(lhs)), rhs(std::move(rhs)) {}

  std::string op;
  ExprPtr lhs;
  ExprPtr rhs;
};

struct Unary : Expr {
  Unary(std::string op, ExprPtr operand): op(std::move(op)), operand(std::move(operand)) {}

  std::string op;
  ExprPtr operand;
};

struct BoolOp : Expr {
  BoolOp(std::string op, ExprPtr lhs, ExprPtr rhs): op(std::move(op)), lhs(std::move(lhs)), rhs(std::move(rhs)) {}

  std::string op;
  ExprPtr lhs;
  ExprPtr rhs;
};

struct Call : Expr {
  Call(ExprPtr callee, std::vector<ExprPtr> args): callee(std::move(callee)), args(std::move(args)) {}

  ExprPtr callee;
  std::vector<ExprPtr> args;
};

struct MethodCall : Expr {
  MethodCall(ExprPtr object, std::string method, std::vector<ExprPtr> args):
    object(std::move(object)),
    method(std::move(method)),
    args(std::move(args))
  {}

  ExprPtr object;
  std::string method;
  std::vector<ExprPtr> args;
};

struct ListExpr : Expr {
  explicit ListExpr(std::vector<ExprPtr> items): items(std::move(items)) {}

  std::vector<ExprPtr> items;
};

struct TupleExpr : Expr {
  explicit TupleExpr(std::vector<ExprPtr> items): items(std::move(items)) {}

  std::vector<ExprPtr> items;
};

struct DictExpr : Expr {
  explicit DictExpr(std::vector<std::pair<ExprPtr, ExprPtr>> items): items(std::move(items)) {}

  std::vector<std::pair<ExprPtr, ExprPtr>> items;
};

struct SetExpr : Expr {
  explicit SetExpr(std::vector<ExprPtr> items): items(std::move(items)) {}

  std::vector<ExprPtr> items;
};

struct Slice : Expr {
  Slice(ExprPtr object, ExprPtr start, ExprPtr stop, ExprPtr step):
    object(std::move(object)),
    start(std::move(start)),
    stop(std::move(stop)),
    step(std::move(step))
  {}

  ExprPtr object;
  ExprPtr start;
  ExprPtr stop;
  ExprPtr step;
};

enum class CompKind { list, set, dict };

struct Comp : Expr {
  Comp(CompKind kind, ExprPtr element, std::string var, ExprPtr iterable, ExprPtr condition):
    kind(kind),
    element(std::move(element)),
    var(std::move(var)),
    iterable(std::move(iterable)),
    condition(std::move(condition))
  {}

  CompKind kind;
  ExprPtr element;
  ExprPtr key;
  std::string var;
  ExprPtr iterable;
  ExprPtr condition;
};

struct Subscript : Expr {
  Subscript(ExprPtr object, ExprPtr index): object(std::move(object)), index(std::move(index)) {}

  ExprPtr object;
  ExprPtr index;
};

struct Attribute : Expr {
  Attribute(ExprPtr object, std::string name): object(std::move(object)), name(std::move(name)) {}

  ExprPtr object;
  std::string name;
};

struct Stmt {
  virtual ~Stmt() = default;
};

struct Assign : Stmt {
  Assign(ExprPtr target, ExprPtr value): target(std::move(target)), value(std::move(value)) {}

  ExprPtr target;
  ExprPtr value;
};

struct AugAssign : Stmt {
  AugAssign(ExprPtr target, std::string op, ExprPtr value):
    target(std::move(target)),
    op(std::move(op)),
    value(std::move(value))
  {}

  ExprPtr target;
  std::string op;
  ExprPtr value;
};

struct Return : Stmt {
  explicit Return(ExprPtr value): value(std::move(value)) {}

  ExprPtr value;
};

struct ExprStmt : Stmt {
  explicit ExprStmt(ExprPtr value): value(std::move(value)) {}

  ExprPtr value;
};

struct Block {
  std::vector<StmtPtr> body;

  void add(StmtPtr stmt) {
    body.push_back(std::move(stmt));
  }
};

struct If : Stmt {
  struct Branch {
    ExprPtr condition;
    Block body;
  };

  std::vector<Branch> branches;
  Block elseBody;

  Block & addBranch(ExprPtr condition) {
    branches.push_back(Branch{std::move(condition), Block{}});
    return branches.back().body;
  }

  Block & addElse() {
    return elseBody;
  }
};

struct While : Stmt {
  explicit While(ExprPtr condition): condition(std::move(condition)) {}

  ExprPtr condition;
  Block body;
};

struct ForRange : Stmt {
  ForRange(std::string var, ExprPtr start, ExprPtr stop, ExprPtr step):
    var(std::move(var)),
    start(std::move(start)),
    stop(std::move(stop)),
    step(std::move(step))
  {}

  std::string var;
  ExprPtr start;
  ExprPtr stop;
  ExprPtr step;
  Block body;
};

struct For : Stmt {
  For(std::string var, ExprPtr iterable): var(std::move(var)), iterable(std::move(iterable)) {}

  std::string var;
  ExprPtr iterable;
  Block body;
};

struct Pass : Stmt {};
struct Break : Stmt {};
struct Continue : Stmt {};

struct Class : Stmt {
  Class(std::string name, std::vector<std::string> bases): name(std::move(name)), bases(std::move(bases)) {}

  std::string name;
  std::vector<std::string> bases;
  Block body;
};

struct Raise : Stmt {
  Raise(ExprPtr value, ExprPtr cause): value(std::move(value)), cause(std::move(cause)) {}

  ExprPtr value;
  ExprPtr cause;
};

struct Yield : Stmt {
  explicit Yield(ExprPtr value): value(std::move(value)) {}

  ExprPtr value;
};

struct YieldFrom : Stmt {
  explicit YieldFrom(ExprPtr value): value(std::move(value)) {}

  ExprPtr value;
};

struct Try : Stmt {
  struct Handler {
    std::string type;
    std::string name;
    Block body;
  };

  Block body;
  std::vector<Handler> handlers;
  Block elseBody;
  Block finallyBody;

  Handler & addHandler(std::string type, std::string name) {
    handlers.push_back(Handler{std::move(type), std::move(name), Block{}});
    return handlers.back();
  }
};

struct Global : Stmt {
  explicit Global(std::vector<std::string> names): names(std::move(names)) {}

  std::vector<std::string> names;
};

struct Nonlocal : Stmt {
  explicit Nonlocal(std::vector<std::string> names): names(std::move(names)) {}

  std::vector<std::string> names;
};

struct Import : Stmt {
  struct Item {
    std::string module;
    std::string local;
  };

  std::vector<Item> items;
};

struct FromImport : Stmt {
  struct Item {
    std::string name;
    std::string local;
  };

  explicit FromImport(std::string module): module(std::move(module)) {}

  std::string module;
  std::vector<Item> items;
};

struct Function : Stmt {
  Function(std::string name, std::vector<std::string> params): name(std::move(name)), params(std::move(params)) {}

  std::string name;
  std::vector<std::string> params;
  Block body;
};

struct Module : Block {
  explicit Module(std::string name, bool isPackage = false): name(std::move(name)), isPackage(isPackage) {}

  std::string name;
  bool isPackage = false;
};

struct Program {
  std::string main;
  std::vector<Module> modules;

  void add(Module module) {
    modules.push_back(std::move(module));
  }
};

inline ExprPtr name(std::string text) {
  return std::make_shared<Name>(std::move(text));
}

inline ExprPtr number(std::string text) {
  return std::make_shared<Number>(std::move(text));
}

inline ExprPtr string(std::string text) {
  return std::make_shared<String>(std::move(text));
}

inline ExprPtr constant(std::string text) {
  return std::make_shared<Constant>(std::move(text));
}

inline ExprPtr binary(std::string op, ExprPtr lhs, ExprPtr rhs) {
  return std::make_shared<Binary>(std::move(op), std::move(lhs), std::move(rhs));
}

inline ExprPtr compare(std::string op, ExprPtr lhs, ExprPtr rhs) {
  return std::make_shared<Compare>(std::move(op), std::move(lhs), std::move(rhs));
}

inline ExprPtr unary(std::string op, ExprPtr operand) {
  return std::make_shared<Unary>(std::move(op), std::move(operand));
}

inline ExprPtr and_(ExprPtr lhs, ExprPtr rhs) {
  return std::make_shared<BoolOp>("and", std::move(lhs), std::move(rhs));
}

inline ExprPtr or_(ExprPtr lhs, ExprPtr rhs) {
  return std::make_shared<BoolOp>("or", std::move(lhs), std::move(rhs));
}

inline ExprPtr call(ExprPtr callee, std::vector<ExprPtr> args) {
  return std::make_shared<Call>(std::move(callee), std::move(args));
}

inline ExprPtr method(ExprPtr object, std::string name, std::vector<ExprPtr> args) {
  return std::make_shared<MethodCall>(std::move(object), std::move(name), std::move(args));
}

inline ExprPtr listExpr(std::vector<ExprPtr> items) {
  return std::make_shared<ListExpr>(std::move(items));
}

inline ExprPtr tupleExpr(std::vector<ExprPtr> items) {
  return std::make_shared<TupleExpr>(std::move(items));
}

inline ExprPtr dictExpr(std::vector<std::pair<ExprPtr, ExprPtr>> items) {
  return std::make_shared<DictExpr>(std::move(items));
}

inline ExprPtr setExpr(std::vector<ExprPtr> items) {
  return std::make_shared<SetExpr>(std::move(items));
}

inline ExprPtr slice(ExprPtr object, ExprPtr start, ExprPtr stop, ExprPtr step) {
  return std::make_shared<Slice>(std::move(object), std::move(start), std::move(stop), std::move(step));
}

inline ExprPtr listComp(ExprPtr element, std::string var, ExprPtr iterable, ExprPtr condition) {
  return std::make_shared<Comp>(CompKind::list, std::move(element), std::move(var), std::move(iterable), std::move(condition));
}

inline ExprPtr setComp(ExprPtr element, std::string var, ExprPtr iterable, ExprPtr condition) {
  return std::make_shared<Comp>(CompKind::set, std::move(element), std::move(var), std::move(iterable), std::move(condition));
}

inline ExprPtr dictComp(ExprPtr key, ExprPtr value, std::string var, ExprPtr iterable, ExprPtr condition) {
  auto comp = std::make_shared<Comp>(
    CompKind::dict,
    std::move(value),
    std::move(var),
    std::move(iterable),
    std::move(condition)
  );
  comp->key = std::move(key);
  return comp;
}

inline ExprPtr subscript(ExprPtr object, ExprPtr index) {
  return std::make_shared<Subscript>(std::move(object), std::move(index));
}

inline ExprPtr attribute(ExprPtr object, std::string name) {
  return std::make_shared<Attribute>(std::move(object), std::move(name));
}

inline StmtPtr assign(ExprPtr target, ExprPtr value) {
  return std::make_shared<Assign>(std::move(target), std::move(value));
}

inline StmtPtr augAssign(ExprPtr target, std::string op, ExprPtr value) {
  return std::make_shared<AugAssign>(std::move(target), std::move(op), std::move(value));
}

inline StmtPtr ret(ExprPtr value) {
  return std::make_shared<Return>(std::move(value));
}

inline StmtPtr expr(ExprPtr value) {
  return std::make_shared<ExprStmt>(std::move(value));
}

inline std::shared_ptr<If> ifStmt() {
  return std::make_shared<If>();
}

inline std::shared_ptr<While> whileStmt(ExprPtr condition) {
  return std::make_shared<While>(std::move(condition));
}

inline std::shared_ptr<ForRange> forRange(std::string var, ExprPtr start, ExprPtr stop, ExprPtr step) {
  return std::make_shared<ForRange>(std::move(var), std::move(start), std::move(stop), std::move(step));
}

inline std::shared_ptr<For> forStmt(std::string var, ExprPtr iterable) {
  return std::make_shared<For>(std::move(var), std::move(iterable));
}

inline std::shared_ptr<Class> classStmt(std::string name, std::vector<std::string> bases = std::vector<std::string>()) {
  return std::make_shared<Class>(std::move(name), std::move(bases));
}

inline StmtPtr raiseStmt(ExprPtr value, ExprPtr cause = nullptr) {
  return std::make_shared<Raise>(std::move(value), std::move(cause));
}

inline StmtPtr yieldStmt(ExprPtr value) {
  return std::make_shared<Yield>(std::move(value));
}

inline StmtPtr yieldFrom(ExprPtr value) {
  return std::make_shared<YieldFrom>(std::move(value));
}

inline std::shared_ptr<Try> tryStmt() {
  return std::make_shared<Try>();
}

inline StmtPtr globalStmt(std::vector<std::string> names) {
  return std::make_shared<Global>(std::move(names));
}

inline StmtPtr nonlocalStmt(std::vector<std::string> names) {
  return std::make_shared<Nonlocal>(std::move(names));
}

inline StmtPtr importStmt(std::vector<Import::Item> items) {
  auto statement = std::make_shared<Import>();
  statement->items = std::move(items);
  return statement;
}

inline StmtPtr fromImportStmt(std::string module, std::vector<FromImport::Item> items) {
  auto statement = std::make_shared<FromImport>(std::move(module));
  statement->items = std::move(items);
  return statement;
}

inline StmtPtr pass() {
  return std::make_shared<Pass>();
}

inline StmtPtr breakStmt() {
  return std::make_shared<Break>();
}

inline StmtPtr continueStmt() {
  return std::make_shared<Continue>();
}

inline std::shared_ptr<Function> function(std::string name, std::vector<std::string> params) {
  return std::make_shared<Function>(std::move(name), std::move(params));
}

void emit(const Module & module, std::ostream & out);
void emit(const Program & program, std::ostream & out);
} // namespace py::ir
