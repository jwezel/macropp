#pragma once

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <coroutine>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

namespace py {
struct NoneType {};

struct List;
struct Tuple;
struct Dict;
struct Set;
struct Class;
struct Instance;
struct Function;
struct BoundMethod;
struct Super;
struct Module;
struct Frame;
struct Generator;

using FramePtr = std::shared_ptr<Frame>;
using ListPtr = std::shared_ptr<List>;
using TuplePtr = std::shared_ptr<Tuple>;
using DictPtr = std::shared_ptr<Dict>;
using SetPtr = std::shared_ptr<Set>;
using ClassPtr = std::shared_ptr<Class>;
using InstancePtr = std::shared_ptr<Instance>;
using FunctionPtr = std::shared_ptr<Function>;
using BoundMethodPtr = std::shared_ptr<BoundMethod>;
using SuperPtr = std::shared_ptr<Super>;
using ModulePtr = std::shared_ptr<Module>;
using GeneratorPtr = std::shared_ptr<Generator>;

using Value = std::variant<NoneType, bool, std::int64_t, double, std::string, ListPtr, TuplePtr, DictPtr, SetPtr, ClassPtr, InstancePtr, FunctionPtr, BoundMethodPtr, SuperPtr, ModulePtr, GeneratorPtr>;

struct List {
  std::vector<Value> items;
};

struct Tuple {
  std::vector<Value> items;
};

struct Dict {
  std::vector<std::pair<Value, Value>> items;
};

struct Set {
  std::vector<Value> items;
};

struct Function {
  std::string name;
  std::function<Value(std::vector<Value>)> fn;
};

struct Class {
  std::string name;
  std::vector<std::pair<std::string, Value>> methods;
  std::vector<ClassPtr> bases;
};

struct Instance {
  ClassPtr klass;
  std::vector<std::pair<std::string, Value>> attrs;
};

struct BoundMethod {
  Value self;
  Value function;
  ClassPtr owner;
};

struct Super {
  ClassPtr owner;
  Value self;
};

struct Module {
  std::string name;
  std::vector<std::pair<std::string, Value>> attrs;
  FramePtr frame;
  bool isPackage = false;
};

struct Generator {
  struct promise_type {
    Value value;
    std::exception_ptr exception;

    Generator get_return_object() {
      return Generator{std::coroutine_handle<promise_type>::from_promise(*this)};
    }

    std::suspend_always initial_suspend() noexcept {
      return {};
    }

    std::suspend_always final_suspend() noexcept {
      return {};
    }

    std::suspend_always yield_value(Value next) {
      value = std::move(next);
      return {};
    }

    void return_void() {}

    void unhandled_exception() {
      exception = std::current_exception();
    }
  };

  explicit Generator(std::coroutine_handle<promise_type> handle): handle(handle) {}

  Generator(Generator && other) noexcept: handle(std::exchange(other.handle, {})) {}

  Generator & operator=(Generator && other) noexcept {
    if (this != &other) {
      if (handle) {
        handle.destroy();
      }
      handle = std::exchange(other.handle, {});
    }
    return *this;
  }

  Generator(const Generator &) = delete;
  Generator & operator=(const Generator &) = delete;

  ~Generator() {
    if (handle) {
      handle.destroy();
    }
  }

  Value next();

  std::coroutine_handle<promise_type> handle;
};

inline Value MakeGenerator(Generator generator) {
  return std::make_shared<Generator>(std::move(generator));
}

inline Value None() {
  return NoneType{};
}

inline Value True() {
  return true;
}

inline Value False() {
  return false;
}

inline Value Int(std::int64_t value) {
  return value;
}

inline Value Int(const std::string & text) {
  return static_cast<std::int64_t>(std::stoll(text));
}

inline Value Float(double value) {
  return value;
}

inline Value Str(std::string value) {
  return value;
}

inline Value MakeList(std::vector<Value> items) {
  return std::make_shared<List>(List{std::move(items)});
}

inline Value MakeTuple(std::vector<Value> items) {
  return std::make_shared<Tuple>(Tuple{std::move(items)});
}

inline Value MakeDict(std::vector<std::pair<Value, Value>> items) {
  return std::make_shared<Dict>(Dict{std::move(items)});
}

inline bool equal(const Value & lhs, const Value & rhs);

inline Value MakeSet(std::vector<Value> items) {
  auto set = std::make_shared<Set>();
  for (auto & item : items) {
    bool found = false;
    for (const auto & existing : set->items) {
      if (equal(existing, item)) {
        found = true;
        break;
      }
    }
    if (!found) {
      set->items.push_back(std::move(item));
    }
  }
  return set;
}

inline Value MakeFunction(std::string name, std::function<Value(std::vector<Value>)> fn) {
  return std::make_shared<Function>(Function{std::move(name), std::move(fn)});
}

using GeneratorFactory = std::function<Generator(std::vector<Value>)>;

inline Value MakeGeneratorFunction(std::string name, GeneratorFactory fn) {
  return
    MakeFunction(
      std::move(name),
      [fn = std::move(fn)](std::vector<Value> args) mutable -> Value {
        return MakeGenerator(fn(std::move(args)));
      }
    );
}

inline ClassPtr MakeClassPtr(std::string name) {
  return std::make_shared<Class>(Class{std::move(name), {}, {}});
}

inline Value MakeClass(std::string name) {
  return MakeClassPtr(std::move(name));
}

inline Value MakeBoundMethod(Value self, Value function, ClassPtr owner = nullptr) {
  return std::make_shared<BoundMethod>(BoundMethod{std::move(self), std::move(function), std::move(owner)});
}

inline Value MakeSuper(ClassPtr owner, Value self) {
  return std::make_shared<Super>(Super{std::move(owner), std::move(self)});
}

inline ModulePtr MakeModule(std::string name) {
  return std::make_shared<Module>(Module{std::move(name), {}});
}

inline bool is_int(const Value & value) {
  return std::holds_alternative<std::int64_t>(value) || std::holds_alternative<bool>(value);
}

inline bool is_float(const Value & value) {
  return std::holds_alternative<double>(value);
}

inline bool is_number(const Value & value) {
  return is_int(value) || is_float(value);
}

inline bool is_list(const Value & value) {
  return std::holds_alternative<ListPtr>(value);
}

inline bool is_tuple(const Value & value) {
  return std::holds_alternative<TuplePtr>(value);
}

inline bool is_dict(const Value & value) {
  return std::holds_alternative<DictPtr>(value);
}

inline bool is_set(const Value & value) {
  return std::holds_alternative<SetPtr>(value);
}

inline std::string Quote(const std::string & text) {
  std::string result = "'";
  for (const char ch : text) {
    if (ch == '\\' || ch == '\'') {
      result.push_back('\\');
    }
    result.push_back(ch);
  }
  result.push_back('\'');
  return result;
}

inline std::string scalar_to_string(const Value & value) {
  if (std::holds_alternative<NoneType>(value)) {
    return "None";
  }
  if (const auto boolean = std::get_if<bool>(&value)) {
    return *boolean? "True": "False";
  }
  if (const auto number = std::get_if<std::int64_t>(&value)) {
    return std::to_string(*number);
  }
  if (const auto number = std::get_if<double>(&value)) {
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), *number);
    if (result.ec == std::errc()) {
      std::string text(buffer, result.ptr);
      if (text.find('.') == std::string::npos && text.find('e') == std::string::npos && text.find('E') == std::string::npos) {
        text += ".0";
      }
      return text;
    }
    std::ostringstream stream;
    stream << *number;
    return stream.str();
  }
  if (const auto text = std::get_if<std::string>(&value)) {
    return *text;
  }
  return "None";
}

inline std::string repr(const Value & value);

inline std::string to_string(const Value & value) {
  if (const auto text = std::get_if<std::string>(&value)) {
    return *text;
  }
  if (const auto instance = std::get_if<InstancePtr>(&value)) {
    for (const auto & [key, attr] :(*instance)->attrs) {
      if (key == "__message__") {
        return to_string(attr);
      }
    }
  }
  return repr(value);
}

inline std::string repr(const Value & value) {
  if (const auto text = std::get_if<std::string>(&value)) {
    return Quote(*text);
  }
  if (const auto list = std::get_if<ListPtr>(&value)) {
    std::string result = "[";
    for (std::size_t i = 0; i <(*list)->items.size(); ++i) {
      if (i > 0) {
        result += ", ";
      }
      result += repr((*list)->items[i]);
    }
    result += "]";
    return result;
  }
  if (const auto tuple = std::get_if<TuplePtr>(&value)) {
    std::string result = "(";
    for (std::size_t i = 0; i <(*tuple)->items.size(); ++i) {
      if (i > 0) {
        result += ", ";
      }
      result += repr((*tuple)->items[i]);
    }
    if ((*tuple)->items.size() == 1) {
      result += ",";
    }
    result += ")";
    return result;
  }
  if (const auto dict = std::get_if<DictPtr>(&value)) {
    std::string result = "{";
    for (std::size_t i = 0; i <(*dict)->items.size(); ++i) {
      if (i > 0) {
        result += ", ";
      }
      result += repr((*dict)->items[i].first) + ": " + repr((*dict)->items[i].second);
    }
    result += "}";
    return result;
  }
  if (const auto set = std::get_if<SetPtr>(&value)) {
    if ((*set)->items.empty()) {
      return "set()";
    }
    std::string result = "{";
    for (std::size_t i = 0; i <(*set)->items.size(); ++i) {
      if (i > 0) {
        result += ", ";
      }
      result += repr((*set)->items[i]);
    }
    result += "}";
    return result;
  }
  if (const auto klass = std::get_if<ClassPtr>(&value)) {
    return "<class '" +(*klass)->name + "'>";
  }
  if (const auto instance = std::get_if<InstancePtr>(&value)) {
    return "<" +(*instance)->klass->name + " object>";
  }
  if (const auto function = std::get_if<FunctionPtr>(&value)) {
    return "<function " +(*function)->name + ">";
  }
  if (std::holds_alternative<BoundMethodPtr>(value)) {
    return "<bound method>";
  }
  if (std::holds_alternative<GeneratorPtr>(value)) {
    return "<generator object>";
  }
  if (const auto module = std::get_if<ModulePtr>(&value)) {
    return "<module '" +(*module)->name + "'>";
  }
  return scalar_to_string(value);
}

inline ClassPtr ExceptionClass(const std::string & name) {
  static const std::map<std::string, std::string> bases = {
    {"BaseException", ""},
    {"Exception", "BaseException"},
    {"ArithmeticError", "Exception"},
    {"ZeroDivisionError", "ArithmeticError"},
    {"OverflowError", "ArithmeticError"},
    {"LookupError", "Exception"},
    {"KeyError", "LookupError"},
    {"IndexError", "LookupError"},
    {"ValueError", "Exception"},
    {"TypeError", "Exception"},
    {"NameError", "Exception"},
    {"AttributeError", "Exception"},
    {"RuntimeError", "Exception"},
    {"ImportError", "Exception"},
    {"StopIteration", "Exception"},
    {"AssertionError", "Exception"},
    {"SystemExit", "BaseException"},
  };
  static std::map<std::string, ClassPtr> classes;
  auto & slot = classes[name];
  if (!slot) {
    slot = MakeClassPtr(name);
    const auto base = bases.find(name);
    if (base != bases.end() && !base->second.empty()) {
      slot->bases.push_back(ExceptionClass(base->second));
    }
  }
  return slot;
}

inline Value MakeExceptionInstance(ClassPtr klass, std::vector<Value> args) {
  auto instance = std::make_shared<Instance>(Instance{std::move(klass), {}});
  std::string message = args.empty()? instance->klass->name: to_string(args.front());
  instance->attrs.emplace_back("args", MakeList(std::move(args)));
  instance->attrs.emplace_back("__message__", message);
  instance->attrs.emplace_back("__cause__", None());
  instance->attrs.emplace_back("__context__", None());
  instance->attrs.emplace_back("__suppress_context__", false);
  return instance;
}

inline Value MakeException(const std::string & type, std::vector<Value> args) {
  return MakeExceptionInstance(ExceptionClass(type), std::move(args));
}

inline std::vector<Value> & ExceptionContextStack() {
  static thread_local std::vector<Value> stack;
  return stack;
}

inline Value CurrentExceptionContext() {
  const auto & stack = ExceptionContextStack();
  return stack.empty()? None(): stack.back();
}

struct ExceptionContextGuard {
  explicit ExceptionContextGuard(Value exception) {
    ExceptionContextStack().push_back(std::move(exception));
  }

  ~ExceptionContextGuard() {
    ExceptionContextStack().pop_back();
  }
};

struct PyError : std::runtime_error {
  PyError(std::string type, std::string message):
    std::runtime_error(message),
    type(std::move(type)),
    value(MakeException(this->type, {Str(message)})),
    cause(None()),
    context(CurrentExceptionContext())
  {}

  PyError(std::string type, std::string message, Value value):
    std::runtime_error(message),
    type(std::move(type)),
    value(std::move(value)),
    cause(None()),
    context(CurrentExceptionContext())
  {}

  PyError(std::string type, std::string message, Value value, Value cause):
    std::runtime_error(message),
    type(std::move(type)),
    value(std::move(value)),
    cause(std::move(cause)),
    context(CurrentExceptionContext())
  {}

  PyError(std::string type, std::string message, Value value, Value cause, Value context):
    std::runtime_error(message),
    type(std::move(type)),
    value(std::move(value)),
    cause(std::move(cause)),
    context(std::move(context))
  {}

  std::string type;
  Value value;
  Value cause;
  Value context;
};

inline Value Generator::next() {
  if (!handle || handle.done()) {
    throw PyError("StopIteration", "");
  }
  handle.resume();
  if (handle.promise().exception) {
    std::rethrow_exception(handle.promise().exception);
  }
  if (handle.done()) {
    throw PyError("StopIteration", "");
  }
  return handle.promise().value;
}

inline void CollectClassLineage(const ClassPtr & klass, std::set<Class *> & seen, std::vector<ClassPtr> & result) {
  if (!klass || !seen.insert(klass.get()).second) {
    return;
  }
  result.push_back(klass);
  for (const auto & base : klass->bases) {
    CollectClassLineage(base, seen, result);
  }
}

inline std::vector<ClassPtr> ClassLineage(const ClassPtr & klass) {
  std::vector<ClassPtr> result;
  std::set<Class *> seen;
  CollectClassLineage(klass, seen, result);
  return result;
}

inline bool IsSubclassOf(ClassPtr actual, const std::string & name) {
  for (const auto & current : ClassLineage(actual)) {
    if (current->name == name) {
      return true;
    }
  }
  return false;
}

inline bool exception_matches(const PyError & error, const std::string & type) {
  if (type.empty()) {
    return true;
  }
  ClassPtr actual;
  if (const auto instance = std::get_if<InstancePtr>(&error.value)) {
    actual =(*instance)->klass;
  } else {
    actual = ExceptionClass(error.type);
  }
  return IsSubclassOf(std::move(actual), type);
}

inline void setInstanceAttr(const InstancePtr & instance, const std::string & name, Value value) {
  for (auto & [key, attr] : instance->attrs) {
    if (key == name) {
      attr = std::move(value);
      return;
    }
  }
  instance->attrs.emplace_back(name, std::move(value));
}

inline void raise_exception(const Value & value, const Value & cause) {
  const Value context = CurrentExceptionContext();
  if (const auto instance = std::get_if<InstancePtr>(&value)) {
    std::string message =(*instance)->klass->name;
    for (const auto & [key, attr] :(*instance)->attrs) {
      if (key == "__message__") {
        message = to_string(attr);
        break;
      }
    }
    setInstanceAttr(*instance, "__cause__", cause);
    setInstanceAttr(*instance, "__context__", context);
    setInstanceAttr(*instance, "__suppress_context__",!std::holds_alternative<NoneType>(cause));
    throw PyError((*instance)->klass->name, message, value, cause, context);
  }
  if (const auto klass = std::get_if<ClassPtr>(&value)) {
    const Value instance = MakeExceptionInstance(*klass, {});
    setInstanceAttr(std::get<InstancePtr>(instance), "__cause__", cause);
    setInstanceAttr(std::get<InstancePtr>(instance), "__context__", context);
    setInstanceAttr(std::get<InstancePtr>(instance), "__suppress_context__",!std::holds_alternative<NoneType>(cause));
    throw PyError((*klass)->name,(*klass)->name, instance, cause, context);
  }
  throw PyError("TypeError", "exceptions must derive from BaseException");
}

inline void raise_exception(const Value & value) {
  raise_exception(value, None());
}

struct Finally {
  explicit Finally(std::function<void()> callback): fn(std::move(callback)) {}

  ~Finally() {
    if (fn) {
      fn();
    }
  }

  std::function<void()> fn;
};

inline Value Builtin(const std::string & name);

struct Frame {
  explicit Frame(FramePtr parentFrame = nullptr): parent(std::move(parentFrame)) {}

  Value get(const std::string & name) const {
    for (auto it = names.rbegin(); it != names.rend(); ++it) {
      if (it->first == name) {
        return it->second;
      }
    }
    if (parent) {
      return parent->get(name);
    }
    return Builtin(name);
  }

  void set(const std::string & name, Value value) {
    if (isGlobal(name)) {
      root()->setLocal(name, std::move(value));
      return;
    }
    if (isNonlocal(name)) {
      parent->setNonlocal(name, std::move(value));
      return;
    }
    setLocal(name, std::move(value));
  }

  void setLocal(const std::string & name, Value value) {
    for (auto & [key, existing] : names) {
      if (key == name) {
        existing = std::move(value);
        return;
      }
    }
    names.emplace_back(name, std::move(value));
  }

  void setNonlocal(const std::string & name, Value value) {
    for (Frame * frame = this; frame != nullptr; frame = frame->parent.get()) {
      for (auto & [key, existing] : frame->names) {
        if (key == name) {
          existing = std::move(value);
          return;
        }
      }
    }
    setLocal(name, std::move(value));
  }

  void declareGlobal(const std::string & name) {
    globalNames.push_back(name);
  }

  void declareNonlocal(const std::string & name) {
    nonlocalNames.push_back(name);
  }

  bool isGlobal(const std::string & name) const {
    return std::find(globalNames.begin(), globalNames.end(), name) != globalNames.end();
  }

  bool isNonlocal(const std::string & name) const {
    return std::find(nonlocalNames.begin(), nonlocalNames.end(), name) != nonlocalNames.end();
  }

  Frame * root() {
    Frame * frame = this;
    while (frame->parent) {
      frame = frame->parent.get();
    }
    return frame;
  }

  FramePtr parent;
  std::vector<std::pair<std::string, Value>> names;
  std::vector<std::string> globalNames;
  std::vector<std::string> nonlocalNames;
};

inline FramePtr MakeFrame(FramePtr parent = nullptr) {
  return std::make_shared<Frame>(std::move(parent));
}

inline std::int64_t as_int(const Value & value) {
  if (const auto number = std::get_if<std::int64_t>(&value)) {
    return *number;
  }
  if (const auto boolean = std::get_if<bool>(&value)) {
    return *boolean? 1: 0;
  }
  throw PyError("TypeError", "expected int");
}

inline double as_float(const Value & value) {
  if (const auto number = std::get_if<double>(&value)) {
    return *number;
  }
  if (const auto number = std::get_if<std::int64_t>(&value)) {
    return static_cast<double>(*number);
  }
  if (const auto boolean = std::get_if<bool>(&value)) {
    return *boolean? 1.0: 0.0;
  }
  throw PyError("TypeError", "expected float");
}

inline std::string as_string(const Value & value) {
  if (const auto text = std::get_if<std::string>(&value)) {
    return *text;
  }
  throw PyError("TypeError", "expected str");
}

using ModuleFactory = std::function<ModulePtr()>;

inline std::map<std::string, ModuleFactory> & ModuleFactories() {
  static std::map<std::string, ModuleFactory> factories;
  return factories;
}

inline void RegisterModule(std::string name, ModuleFactory factory) {
  ModuleFactories()[std::move(name)] = std::move(factory);
}

inline void setattr(const Value & object, const std::string & name, const Value & value);

inline ModulePtr GetModule(const std::string & name) {
  static std::map<std::string, ModulePtr> loaded;
  const auto found = loaded.find(name);
  if (found != loaded.end()) {
    return found->second;
  }

  ModulePtr parent;
  std::string child;
  const auto dot = name.rfind('.');
  if (dot != std::string::npos) {
    parent = GetModule(name.substr(0, dot));
    child = name.substr(dot + 1);
  }

  const auto factory = ModuleFactories().find(name);
  if (factory != ModuleFactories().end()) {
    auto module = factory->second();
    loaded[name] = module;
    if (parent) {
      setattr(parent, child, module);
    }
    return module;
  }

  auto module = MakeModule(name);
  if (name == "math") {
    module->attrs.emplace_back("pi", 3.14159265358979323846);
    module->attrs.emplace_back("e", 2.71828182845904523536);
    module->attrs.emplace_back("inf", std::numeric_limits<double>::infinity());
    module->attrs.emplace_back("nan", std::numeric_limits<double>::quiet_NaN());
    module->attrs.emplace_back(
      "sqrt",
      MakeFunction(
        "sqrt",
        [](std::vector<Value> args) -> Value {
          return std::sqrt(as_float(args.at(0)));
        }
      )
    );
    module->attrs.emplace_back(
      "sin",
      MakeFunction(
        "sin",
        [](std::vector<Value> args) -> Value {
          return std::sin(as_float(args.at(0)));
        }
      )
    );
    module->attrs.emplace_back(
      "cos",
      MakeFunction(
        "cos",
        [](std::vector<Value> args) -> Value {
          return std::cos(as_float(args.at(0)));
        }
      )
    );
    module->attrs.emplace_back(
      "tan",
      MakeFunction(
        "tan",
        [](std::vector<Value> args) -> Value {
          return std::tan(as_float(args.at(0)));
        }
      )
    );
    module->attrs.emplace_back(
      "floor",
      MakeFunction(
        "floor",
        [](std::vector<Value> args) -> Value {
          return Int(static_cast<std::int64_t>(std::floor(as_float(args.at(0)))));
        }
      )
    );
    module->attrs.emplace_back(
      "ceil",
      MakeFunction(
        "ceil",
        [](std::vector<Value> args) -> Value {
          return Int(static_cast<std::int64_t>(std::ceil(as_float(args.at(0)))));
        }
      )
    );
    module->attrs.emplace_back(
      "fabs",
      MakeFunction(
        "fabs",
        [](std::vector<Value> args) -> Value {
          return std::fabs(as_float(args.at(0)));
        }
      )
    );
    module->attrs.emplace_back(
      "log",
      MakeFunction(
        "log",
        [](std::vector<Value> args) -> Value {
          return std::log(as_float(args.at(0)));
        }
      )
    );
    module->attrs.emplace_back(
      "exp",
      MakeFunction(
        "exp",
        [](std::vector<Value> args) -> Value {
          return std::exp(as_float(args.at(0)));
        }
      )
    );
    module->attrs.emplace_back(
      "pow",
      MakeFunction(
        "pow",
        [](std::vector<Value> args) -> Value {
          return std::pow(as_float(args.at(0)), as_float(args.at(1)));
        }
      )
    );
    module->attrs.emplace_back(
      "log10",
      MakeFunction(
        "log10",
        [](std::vector<Value> args) -> Value {
          return std::log10(as_float(args.at(0)));
        }
      )
    );
    module->attrs.emplace_back(
      "log2",
      MakeFunction(
        "log2",
        [](std::vector<Value> args) -> Value {
          return std::log2(as_float(args.at(0)));
        }
      )
    );
    module->attrs.emplace_back(
      "hypot",
      MakeFunction(
        "hypot",
        [](std::vector<Value> args) -> Value {
          return std::hypot(as_float(args.at(0)), as_float(args.at(1)));
        }
      )
    );
    module->attrs.emplace_back(
      "degrees",
      MakeFunction(
        "degrees",
        [](std::vector<Value> args) -> Value {
          return as_float(args.at(0)) * 180.0 / 3.14159265358979323846;
        }
      )
    );
    module->attrs.emplace_back(
      "radians",
      MakeFunction(
        "radians",
        [](std::vector<Value> args) -> Value {
          return as_float(args.at(0)) * 3.14159265358979323846 / 180.0;
        }
      )
    );
    module->attrs.emplace_back(
      "trunc",
      MakeFunction(
        "trunc",
        [](std::vector<Value> args) -> Value {
          return Int(static_cast<std::int64_t>(std::trunc(as_float(args.at(0)))));
        }
      )
    );
    module->attrs.emplace_back(
      "isnan",
      MakeFunction(
        "isnan",
        [](std::vector<Value> args) -> Value {
          return std::isnan(as_float(args.at(0)));
        }
      )
    );
    module->attrs.emplace_back(
      "isinf",
      MakeFunction(
        "isinf",
        [](std::vector<Value> args) -> Value {
          return std::isinf(as_float(args.at(0)));
        }
      )
    );
    module->attrs.emplace_back(
      "isfinite",
      MakeFunction(
        "isfinite",
        [](std::vector<Value> args) -> Value {
          return std::isfinite(as_float(args.at(0)));
        }
      )
    );
    module->attrs.emplace_back(
      "factorial",
      MakeFunction(
        "factorial",
        [](std::vector<Value> args) -> Value {
          auto value = as_int(args.at(0));
          if (value < 0) {
            throw PyError("ValueError", "factorial() not defined for negative values");
          }
          std::int64_t result = 1;
          for (std::int64_t i = 2; i <= value; ++i) {
            result *= i;
          }
          return result;
        }
      )
    );
    module->attrs.emplace_back(
      "gcd",
      MakeFunction(
        "gcd",
        [](std::vector<Value> args) -> Value {
          auto left = as_int(args.at(0));
          auto right = as_int(args.at(1));
          left = std::abs(left);
          right = std::abs(right);
          while (right != 0) {
            const auto next = left % right;
            left = right;
            right = next;
          }
          return left;
        }
      )
    );
  } else if (name == "sys") {
    module->attrs.emplace_back("version", Str("pythonpp"));
    module->attrs.emplace_back("platform", Str("pythonpp"));
    module->attrs.emplace_back("maxsize", Int(std::numeric_limits<std::int64_t>::max()));
    module->attrs.emplace_back("argv", MakeList( {Str("")}));
    module->attrs.emplace_back("path", MakeList( {Str(".")}));
    module->attrs.emplace_back(
      "exit",
      MakeFunction(
        "exit",
        [](std::vector<Value> args) -> Value {
          throw PyError("SystemExit", args.empty()? std::string(): to_string(args.at(0)));
        }
      )
    );
  } else if (name == "time") {
    module->attrs.emplace_back(
      "time",
      MakeFunction(
        "time",
        [](std::vector<Value>) -> Value {
          return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
        }
      )
    );
    module->attrs.emplace_back(
      "perf_counter",
      MakeFunction(
        "perf_counter",
        [](std::vector<Value>) -> Value {
          return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
      )
    );
    module->attrs.emplace_back(
      "monotonic",
      MakeFunction(
        "monotonic",
        [](std::vector<Value>) -> Value {
          return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
      )
    );
    module->attrs.emplace_back(
      "sleep",
      MakeFunction(
        "sleep",
        [](std::vector<Value> args) -> Value {
          std::this_thread::sleep_for(std::chrono::duration<double>(as_float(args.at(0))));
          return None();
        }
      )
    );
  } else if (name == "string") {
    module->attrs.emplace_back("ascii_lowercase", Str("abcdefghijklmnopqrstuvwxyz"));
    module->attrs.emplace_back("ascii_uppercase", Str("ABCDEFGHIJKLMNOPQRSTUVWXYZ"));
    module->attrs.emplace_back("ascii_letters", Str("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"));
    module->attrs.emplace_back("digits", Str("0123456789"));
    module->attrs.emplace_back("hexdigits", Str("0123456789abcdefABCDEF"));
    module->attrs.emplace_back("octdigits", Str("01234567"));
    module->attrs.emplace_back("punctuation", Str("!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~"));
    module->attrs.emplace_back("whitespace", Str(" \t\n\r\v\f"));
    module->attrs.emplace_back(
      "printable",
      Str("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~ \t\n\r\v\f")
    );
  } else if (name == "os") {
    module->attrs.emplace_back(
      "getcwd",
      MakeFunction(
        "getcwd",
        [](std::vector<Value>) -> Value {
          return Str(std::filesystem::current_path().string());
        }
      )
    );
    module->attrs.emplace_back(
      "getenv",
      MakeFunction(
        "getenv",
        [](std::vector<Value> args) -> Value {
          const auto value = std::getenv(as_string(args.at(0)).c_str());
          return value == nullptr? None(): Str(value);
        }
      )
    );
    module->attrs.emplace_back("sep", Str("/"));
    module->attrs.emplace_back("linesep", Str("\n"));
    module->attrs.emplace_back("name", Str("posix"));
  } else if (name == "random") {
    static std::mt19937_64 engine(std::random_device{}());
    module->attrs.emplace_back(
      "seed",
      MakeFunction(
        "seed",
        [](std::vector<Value> args) -> Value {
          engine.seed(static_cast<std::uint64_t>(as_int(args.at(0))));
          return None();
        }
      )
    );
    module->attrs.emplace_back(
      "random",
      MakeFunction(
        "random",
        [](std::vector<Value>) -> Value {
          return std::uniform_real_distribution<double>(0.0, 1.0)(engine);
        }
      )
    );
    module->attrs.emplace_back(
      "uniform",
      MakeFunction(
        "uniform",
        [](std::vector<Value> args) -> Value {
          return std::uniform_real_distribution<double>(as_float(args.at(0)), as_float(args.at(1)))(engine);
        }
      )
    );
    module->attrs.emplace_back(
      "randint",
      MakeFunction(
        "randint",
        [](std::vector<Value> args) -> Value {
          const auto low = as_int(args.at(0));
          const auto high = as_int(args.at(1));
          return std::uniform_int_distribution<std::int64_t>(low, high)(engine);
        }
      )
    );
    module->attrs.emplace_back(
      "randrange",
      MakeFunction(
        "randrange",
        [](std::vector<Value> args) -> Value {
          std::int64_t start = 0;
          std::int64_t stop = 0;
          std::int64_t step = 1;
          if (args.size() == 1) {
            stop = as_int(args.at(0));
          } else if (args.size() == 2) {
            start = as_int(args.at(0));
            stop = as_int(args.at(1));
          } else if (args.size() == 3) {
            start = as_int(args.at(0));
            stop = as_int(args.at(1));
            step = as_int(args.at(2));
          } else {
            throw PyError("TypeError", "randrange() takes one to three arguments");
          }
          if (step == 0) {
            throw PyError("ValueError", "randrange() arg 3 must not be zero");
          }
          const auto count =(stop - start + step -(step > 0? 1: -1)) / step;
          if (count <= 0) {
            throw PyError("ValueError", "empty range for randrange()");
          }
          const auto index = std::uniform_int_distribution<std::int64_t>(0, count - 1)(engine);
          return start + index * step;
        }
      )
    );
    module->attrs.emplace_back(
      "choice",
      MakeFunction(
        "choice",
        [](std::vector<Value> args) -> Value {
          if (const auto list = std::get_if<ListPtr>(&args.at(0))) {
            if ((*list)->items.empty()) {
              throw PyError("IndexError", "cannot choose from an empty sequence");
            }
            const auto index = std::uniform_int_distribution<std::size_t>(0,(*list)->items.size() - 1)(engine);
            return (*list)->items[index];
          }
          if (const auto tuple = std::get_if<TuplePtr>(&args.at(0))) {
            if ((*tuple)->items.empty()) {
              throw PyError("IndexError", "cannot choose from an empty sequence");
            }
            const auto index = std::uniform_int_distribution<std::size_t>(0,(*tuple)->items.size() - 1)(engine);
            return (*tuple)->items[index];
          }
          if (const auto text = std::get_if<std::string>(&args.at(0))) {
            if (text->empty()) {
              throw PyError("IndexError", "cannot choose from an empty sequence");
            }
            const auto index = std::uniform_int_distribution<std::size_t>(0, text->size() - 1)(engine);
            return std::string(1,(*text)[index]);
          }
          throw PyError("TypeError", "choice() requires a sequence");
        }
      )
    );
    module->attrs.emplace_back(
      "shuffle",
      MakeFunction(
        "shuffle",
        [](std::vector<Value> args) -> Value {
          if (const auto list = std::get_if<ListPtr>(&args.at(0))) {
            std::shuffle((*list)->items.begin(),(*list)->items.end(), engine);
            return None();
          }
          throw PyError("TypeError", "shuffle() requires a list");
        }
      )
    );
  } else {
    throw PyError("ImportError", "No module named '" + name + "'");
  }

  loaded[name] = module;
  if (parent) {
    setattr(parent, child, module);
  }
  return module;
}

inline bool truth(const Value & value) {
  if (std::holds_alternative<NoneType>(value)) {
    return false;
  }
  if (const auto boolean = std::get_if<bool>(&value)) {
    return *boolean;
  }
  if (const auto number = std::get_if<std::int64_t>(&value)) {
    return *number != 0;
  }
  if (const auto number = std::get_if<double>(&value)) {
    return *number != 0.0;
  }
  if (const auto text = std::get_if<std::string>(&value)) {
    return !text->empty();
  }
  if (const auto list = std::get_if<ListPtr>(&value)) {
    return !(*list)->items.empty();
  }
  if (const auto tuple = std::get_if<TuplePtr>(&value)) {
    return !(*tuple)->items.empty();
  }
  if (const auto dict = std::get_if<DictPtr>(&value)) {
    return !(*dict)->items.empty();
  }
  if (const auto set = std::get_if<SetPtr>(&value)) {
    return !(*set)->items.empty();
  }
  return true;
}

inline bool equal(const Value & lhs, const Value & rhs) {
  if (std::holds_alternative<NoneType>(lhs) && std::holds_alternative<NoneType>(rhs)) {
    return true;
  }
  if (is_number(lhs) && is_number(rhs)) {
    return as_float(lhs) == as_float(rhs);
  }
  if (const auto left = std::get_if<std::string>(&lhs)) {
    if (const auto right = std::get_if<std::string>(&rhs)) {
      return *left == *right;
    }
  }
  if (const auto left = std::get_if<bool>(&lhs)) {
    if (const auto right = std::get_if<bool>(&rhs)) {
      return *left == *right;
    }
  }
  if (const auto left = std::get_if<ListPtr>(&lhs)) {
    if (const auto right = std::get_if<ListPtr>(&rhs)) {
      if ((*left)->items.size() !=(*right)->items.size()) {
        return false;
      }
      for (std::size_t i = 0; i <(*left)->items.size(); ++i) {
        if (!equal((*left)->items[i],(*right)->items[i])) {
          return false;
        }
      }
      return true;
    }
  }
  if (const auto left = std::get_if<TuplePtr>(&lhs)) {
    if (const auto right = std::get_if<TuplePtr>(&rhs)) {
      if ((*left)->items.size() !=(*right)->items.size()) {
        return false;
      }
      for (std::size_t i = 0; i <(*left)->items.size(); ++i) {
        if (!equal((*left)->items[i],(*right)->items[i])) {
          return false;
        }
      }
      return true;
    }
  }
  if (const auto left = std::get_if<DictPtr>(&lhs)) {
    if (const auto right = std::get_if<DictPtr>(&rhs)) {
      if ((*left)->items.size() !=(*right)->items.size()) {
        return false;
      }
      for (const auto & [key, value] :(*left)->items) {
        bool found = false;
        for (const auto & [otherKey, otherValue] :(*right)->items) {
          if (equal(key, otherKey) && equal(value, otherValue)) {
            found = true;
            break;
          }
        }
        if (!found) {
          return false;
        }
      }
      return true;
    }
  }
  if (const auto left = std::get_if<SetPtr>(&lhs)) {
    if (const auto right = std::get_if<SetPtr>(&rhs)) {
      if ((*left)->items.size() !=(*right)->items.size()) {
        return false;
      }
      for (const auto & item :(*left)->items) {
        bool found = false;
        for (const auto & other :(*right)->items) {
          if (equal(item, other)) {
            found = true;
            break;
          }
        }
        if (!found) {
          return false;
        }
      }
      return true;
    }
  }
  return false;
}

inline bool less(const Value & lhs, const Value & rhs) {
  if (is_number(lhs) && is_number(rhs)) {
    return as_float(lhs) < as_float(rhs);
  }
  if (const auto left = std::get_if<std::string>(&lhs)) {
    if (const auto right = std::get_if<std::string>(&rhs)) {
      return *left < *right;
    }
  }
  throw PyError("TypeError", "'<' not supported between these values");
}

inline std::size_t length(const Value & value) {
  if (const auto text = std::get_if<std::string>(&value)) {
    return text->size();
  }
  if (const auto list = std::get_if<ListPtr>(&value)) {
    return (*list)->items.size();
  }
  if (const auto tuple = std::get_if<TuplePtr>(&value)) {
    return (*tuple)->items.size();
  }
  if (const auto dict = std::get_if<DictPtr>(&value)) {
    return (*dict)->items.size();
  }
  if (const auto set = std::get_if<SetPtr>(&value)) {
    return (*set)->items.size();
  }
  throw PyError("TypeError", "object has no len()");
}

inline Value len(const Value & value) {
  return static_cast<std::int64_t>(length(value));
}

struct SliceBounds {
  std::int64_t length = 0;
  std::int64_t step = 1;
  std::int64_t start = 0;
  std::int64_t stop = 0;
};

inline SliceBounds ResolveSliceBounds(
  std::int64_t length,
  const Value & startValue,
  const Value & stopValue,
  const Value & stepValue
) {
  SliceBounds bounds;
  bounds.length = length;
  if (!std::holds_alternative<NoneType>(stepValue)) {
    bounds.step = as_int(stepValue);
    if (bounds.step == 0) {
      throw PyError("ValueError", "slice step cannot be zero");
    }
  }

  const auto resolve = [&](const Value & value, std::int64_t fallback) {
    if (std::holds_alternative<NoneType>(value)) {
      return fallback;
    }
    auto index = as_int(value);
    if (index < 0) {
      index += length;
    }
    if (bounds.step > 0) {
      return std::clamp(index, std::int64_t(0), length);
    }
    return std::clamp(index, std::int64_t(-1), length - 1);
  };

  bounds.start = resolve(startValue, bounds.step > 0? 0: length - 1);
  bounds.stop = resolve(stopValue, bounds.step > 0? length: -1);
  return bounds;
}

inline std::vector<std::int64_t> SliceIndices(const SliceBounds & bounds) {
  std::vector<std::int64_t> indices;
  if (bounds.step > 0) {
    for (auto index = bounds.start; index < bounds.stop; index += bounds.step) {
      indices.push_back(index);
    }
  } else {
    for (auto index = bounds.start; index > bounds.stop; index += bounds.step) {
      indices.push_back(index);
    }
  }
  return indices;
}

inline Value slice(const Value & object, const Value & startValue, const Value & stopValue, const Value & stepValue) {
  std::int64_t length = 0;
  bool isString = false;
  if (const auto text = std::get_if<std::string>(&object)) {
    length = static_cast<std::int64_t>(text->size());
    isString = true;
  } else if (const auto list = std::get_if<ListPtr>(&object)) {
    length = static_cast<std::int64_t>((*list)->items.size());
  } else if (const auto tuple = std::get_if<TuplePtr>(&object)) {
    length = static_cast<std::int64_t>((*tuple)->items.size());
  } else {
    throw PyError("TypeError", "object is not sliceable");
  }

  const auto bounds = ResolveSliceBounds(length, startValue, stopValue, stepValue);
  const auto indices = SliceIndices(bounds);

  if (isString) {
    const auto & text = std::get<std::string>(object);
    std::string result;
    for (const auto index : indices) {
      result.push_back(text[static_cast<std::size_t>(index)]);
    }
    return result;
  }
  if (const auto list = std::get_if<ListPtr>(&object)) {
    std::vector<Value> items;
    for (const auto index : indices) {
      items.push_back((*list)->items[static_cast<std::size_t>(index)]);
    }
    return MakeList(std::move(items));
  }
  const auto tuple = std::get_if<TuplePtr>(&object);
  std::vector<Value> items;
  for (const auto index : indices) {
    items.push_back((*tuple)->items[static_cast<std::size_t>(index)]);
  }
  return MakeTuple(std::move(items));
}

inline Value getitem(const Value & object, const Value & index) {
  if (const auto list = std::get_if<ListPtr>(&object)) {
    auto position = as_int(index);
    if (position < 0) {
      position += static_cast<std::int64_t>((*list)->items.size());
    }
    if (position < 0 || static_cast<std::size_t>(position) >=(*list)->items.size()) {
      throw PyError("IndexError", "list index out of range");
    }
    return (*list)->items[static_cast<std::size_t>(position)];
  }
  if (const auto tuple = std::get_if<TuplePtr>(&object)) {
    auto position = as_int(index);
    if (position < 0) {
      position += static_cast<std::int64_t>((*tuple)->items.size());
    }
    if (position < 0 || static_cast<std::size_t>(position) >=(*tuple)->items.size()) {
      throw PyError("IndexError", "tuple index out of range");
    }
    return (*tuple)->items[static_cast<std::size_t>(position)];
  }
  if (const auto text = std::get_if<std::string>(&object)) {
    auto position = as_int(index);
    if (position < 0) {
      position += static_cast<std::int64_t>(text->size());
    }
    if (position < 0 || static_cast<std::size_t>(position) >= text->size()) {
      throw PyError("IndexError", "string index out of range");
    }
    return std::string(1,(*text)[static_cast<std::size_t>(position)]);
  }
  if (const auto dict = std::get_if<DictPtr>(&object)) {
    for (const auto & [key, value] :(*dict)->items) {
      if (equal(key, index)) {
        return value;
      }
    }
    throw PyError("KeyError", "KeyError");
  }
  throw PyError("TypeError", "object is not subscriptable");
}

inline void setitem(const Value & object, const Value & index, const Value & value) {
  if (const auto list = std::get_if<ListPtr>(&object)) {
    auto position = as_int(index);
    if (position < 0) {
      position += static_cast<std::int64_t>((*list)->items.size());
    }
    if (position < 0 || static_cast<std::size_t>(position) >=(*list)->items.size()) {
      throw PyError("IndexError", "list assignment index out of range");
    }
    (*list)->items[static_cast<std::size_t>(position)] = value;
    return;
  }
  if (const auto dict = std::get_if<DictPtr>(&object)) {
    for (auto & [key, existing] :(*dict)->items) {
      if (equal(key, index)) {
        existing = value;
        return;
      }
    }
    (*dict)->items.emplace_back(index, value);
    return;
  }
  throw PyError("TypeError", "object does not support item assignment");
}

inline bool contains(const Value & container, const Value & item) {
  if (const auto list = std::get_if<ListPtr>(&container)) {
    for (const auto & value :(*list)->items) {
      if (equal(value, item)) {
        return true;
      }
    }
    return false;
  }
  if (const auto tuple = std::get_if<TuplePtr>(&container)) {
    for (const auto & value :(*tuple)->items) {
      if (equal(value, item)) {
        return true;
      }
    }
    return false;
  }
  if (const auto dict = std::get_if<DictPtr>(&container)) {
    for (const auto & [key, value] :(*dict)->items) {
      (void) value;
      if (equal(key, item)) {
        return true;
      }
    }
    return false;
  }
  if (const auto set = std::get_if<SetPtr>(&container)) {
    for (const auto & value :(*set)->items) {
      if (equal(value, item)) {
        return true;
      }
    }
    return false;
  }
  if (const auto text = std::get_if<std::string>(&container)) {
    if (const auto needle = std::get_if<std::string>(&item)) {
      return text->find(*needle) != std::string::npos;
    }
  }
  throw PyError("TypeError", "argument is not iterable");
}

inline std::vector<Value> iter(const Value & value) {
  if (const auto list = std::get_if<ListPtr>(&value)) {
    return (*list)->items;
  }
  if (const auto tuple = std::get_if<TuplePtr>(&value)) {
    return (*tuple)->items;
  }
  if (const auto dict = std::get_if<DictPtr>(&value)) {
    std::vector<Value> result;
    for (const auto & [key, item] :(*dict)->items) {
      (void) item;
      result.push_back(key);
    }
    return result;
  }
  if (const auto set = std::get_if<SetPtr>(&value)) {
    return (*set)->items;
  }
  if (const auto text = std::get_if<std::string>(&value)) {
    std::vector<Value> result;
    for (const char ch : *text) {
      result.push_back(std::string(1, ch));
    }
    return result;
  }
  if (const auto generator = std::get_if<GeneratorPtr>(&value)) {
    std::vector<Value> result;
    try {
      while (true) {
        result.push_back((*generator)->next());
      }
    } catch (const PyError & error) {
      if (error.type != "StopIteration") {
        throw;
      }
    }
    return result;
  }
  throw PyError("TypeError", "object is not iterable");
}

inline void setslice(
  const Value & object,
  const Value & startValue,
  const Value & stopValue,
  const Value & stepValue,
  const Value & value
) {
  const auto list = std::get_if<ListPtr>(&object);
  if (list == nullptr) {
    throw PyError("TypeError", "object does not support slice assignment");
  }
  auto replacement = iter(value);
  const auto bounds = ResolveSliceBounds(static_cast<std::int64_t>((*list)->items.size()), startValue, stopValue, stepValue);
  if (bounds.step == 1) {
    auto & items =(*list)->items;
    const auto stop = std::max(bounds.start, bounds.stop);
    items.erase(items.begin() + bounds.start, items.begin() + stop);
    items.insert(items.begin() + bounds.start, replacement.begin(), replacement.end());
    return;
  }
  const auto indices = SliceIndices(bounds);
  if (indices.size() != replacement.size()) {
    const std::string message = "attempt to assign sequence of size " + std::to_string(replacement.size())
      + " to extended slice of size " + std::to_string(indices.size());
    throw PyError("ValueError", message);
  }
  for (std::size_t i = 0; i < indices.size(); ++i) {
    (*list)->items[static_cast<std::size_t>(indices[i])] = replacement[i];
  }
}

inline void append(const Value & value, const Value & item) {
  if (const auto list = std::get_if<ListPtr>(&value)) {
    (*list)->items.push_back(item);
    return;
  }
  throw PyError("AttributeError", "object has no attribute 'append'");
}

inline void set_add(const Value & value, const Value & item) {
  if (const auto set = std::get_if<SetPtr>(&value)) {
    for (const auto & existing :(*set)->items) {
      if (equal(existing, item)) {
        return;
      }
    }
    (*set)->items.push_back(item);
    return;
  }
  throw PyError("AttributeError", "object has no attribute 'add'");
}

inline bool SetHas(const std::vector<Value> & items, const Value & item) {
  for (const auto & existing : items) {
    if (equal(existing, item)) {
      return true;
    }
  }
  return false;
}

inline void SetAddUnique(std::vector<Value> & items, const Value & item) {
  if (!SetHas(items, item)) {
    items.push_back(item);
  }
}

inline std::vector<Value> SetUnionItems(const SetPtr & set, const std::vector<Value> & args) {
  std::vector<Value> items = set->items;
  for (const auto & arg : args) {
    for (const auto & item : iter(arg)) {
      SetAddUnique(items, item);
    }
  }
  return items;
}

inline std::vector<Value> SetIntersectionItems(const SetPtr & set, const std::vector<Value> & args) {
  std::vector<Value> items = set->items;
  for (const auto & arg : args) {
    std::vector<Value> kept;
    for (const auto & item : items) {
      if (contains(arg, item)) {
        kept.push_back(item);
      }
    }
    items = std::move(kept);
  }
  return items;
}

inline std::vector<Value> SetDifferenceItems(const SetPtr & set, const std::vector<Value> & args) {
  std::vector<Value> items = set->items;
  for (const auto & arg : args) {
    std::vector<Value> kept;
    for (const auto & item : items) {
      if (!contains(arg, item)) {
        kept.push_back(item);
      }
    }
    items = std::move(kept);
  }
  return items;
}

inline std::vector<Value> SetSymmetricDifferenceItems(const SetPtr & set, const Value & other) {
  std::vector<Value> unique;
  for (const auto & item : iter(other)) {
    SetAddUnique(unique, item);
  }
  std::vector<Value> items = set->items;
  for (const auto & item : unique) {
    bool removed = false;
    for (auto it = items.begin(); it != items.end(); ++it) {
      if (equal(*it, item)) {
        items.erase(it);
        removed = true;
        break;
      }
    }
    if (!removed) {
      items.push_back(item);
    }
  }
  return items;
}

inline bool SetIsSubset(const SetPtr & set, const Value & other) {
  for (const auto & item : set->items) {
    if (!contains(other, item)) {
      return false;
    }
  }
  return true;
}

inline bool SetIsSuperset(const SetPtr & set, const Value & other) {
  for (const auto & item : iter(other)) {
    if (!SetHas(set->items, item)) {
      return false;
    }
  }
  return true;
}

inline bool SetIsDisjoint(const SetPtr & set, const Value & other) {
  for (const auto & item : iter(other)) {
    if (SetHas(set->items, item)) {
      return false;
    }
  }
  return true;
}

inline Value add(const Value & lhs, const Value & rhs) {
  if (is_int(lhs) && is_int(rhs)) {
    return as_int(lhs) + as_int(rhs);
  }
  if (is_number(lhs) && is_number(rhs)) {
    return as_float(lhs) + as_float(rhs);
  }
  if (const auto left = std::get_if<std::string>(&lhs)) {
    if (const auto right = std::get_if<std::string>(&rhs)) {
      return *left + *right;
    }
  }
  if (const auto left = std::get_if<ListPtr>(&lhs)) {
    if (const auto right = std::get_if<ListPtr>(&rhs)) {
      std::vector<Value> items =(*left)->items;
      items.insert(items.end(),(*right)->items.begin(),(*right)->items.end());
      return MakeList(std::move(items));
    }
  }
  throw PyError("TypeError", "unsupported operand type(s) for +");
}

inline Value sub(const Value & lhs, const Value & rhs) {
  if (const auto left = std::get_if<SetPtr>(&lhs)) {
    if (const auto right = std::get_if<SetPtr>(&rhs)) {
      std::vector<Value> items;
      for (const auto & item :(*left)->items) {
        if (!SetHas((*right)->items, item)) {
          items.push_back(item);
        }
      }
      return MakeSet(std::move(items));
    }
  }
  if (is_int(lhs) && is_int(rhs)) {
    return as_int(lhs) - as_int(rhs);
  }
  if (is_number(lhs) && is_number(rhs)) {
    return as_float(lhs) - as_float(rhs);
  }
  throw PyError("TypeError", "unsupported operand type(s) for -");
}

inline Value mul(const Value & lhs, const Value & rhs) {
  if (is_int(lhs) && is_int(rhs)) {
    return as_int(lhs) * as_int(rhs);
  }
  if (is_number(lhs) && is_number(rhs)) {
    return as_float(lhs) * as_float(rhs);
  }
  throw PyError("TypeError", "unsupported operand type(s) for *");
}

inline Value truediv(const Value & lhs, const Value & rhs) {
  if (is_number(lhs) && is_number(rhs)) {
    const auto right = as_float(rhs);
    if (right == 0.0) {
      throw PyError("ZeroDivisionError", "division by zero");
    }
    return as_float(lhs) / right;
  }
  throw PyError("TypeError", "unsupported operand type(s) for /");
}

inline Value floordiv(const Value & lhs, const Value & rhs) {
  if (is_int(lhs) && is_int(rhs)) {
    const auto left = as_int(lhs);
    const auto right = as_int(rhs);
    if (right == 0) {
      throw PyError("ZeroDivisionError", "integer division or modulo by zero");
    }
    const auto quotient = left / right;
    const auto remainder = left % right;
    return (remainder != 0 &&((remainder < 0) !=(right < 0)))? quotient - 1: quotient;
  }
  if (is_number(lhs) && is_number(rhs)) {
    return std::floor(as_float(lhs) / as_float(rhs));
  }
  throw PyError("TypeError", "unsupported operand type(s) for //");
}

inline Value mod(const Value & lhs, const Value & rhs) {
  if (is_int(lhs) && is_int(rhs)) {
    const auto left = as_int(lhs);
    const auto right = as_int(rhs);
    if (right == 0) {
      throw PyError("ZeroDivisionError", "integer division or modulo by zero");
    }
    auto remainder = left % right;
    if (remainder != 0 &&((remainder < 0) !=(right < 0))) {
      remainder += right;
    }
    return remainder;
  }
  if (is_number(lhs) && is_number(rhs)) {
    const auto left = as_float(lhs);
    const auto right = as_float(rhs);
    auto remainder = std::fmod(left, right);
    if (remainder != 0.0 &&((remainder < 0.0) !=(right < 0.0))) {
      remainder += right;
    }
    return remainder;
  }
  throw PyError("TypeError", "unsupported operand type(s) for %");
}

inline Value eq(const Value & lhs, const Value & rhs) {
  return equal(lhs, rhs);
}

inline Value ne(const Value & lhs, const Value & rhs) {
  return !equal(lhs, rhs);
}

inline Value lt(const Value & lhs, const Value & rhs) {
  return less(lhs, rhs);
}

inline Value le(const Value & lhs, const Value & rhs) {
  return less(lhs, rhs) || equal(lhs, rhs);
}

inline Value gt(const Value & lhs, const Value & rhs) {
  return less(rhs, lhs);
}

inline Value ge(const Value & lhs, const Value & rhs) {
  return less(rhs, lhs) || equal(lhs, rhs);
}

inline bool identical(const Value & lhs, const Value & rhs) {
  if (lhs.index() != rhs.index()) {
    return false;
  }
  if (std::holds_alternative<NoneType>(lhs)) {
    return true;
  }
  if (const auto left = std::get_if<bool>(&lhs)) {
    return *left == std::get<bool>(rhs);
  }
  if (const auto left = std::get_if<std::int64_t>(&lhs)) {
    return *left == std::get<std::int64_t>(rhs);
  }
  if (const auto left = std::get_if<double>(&lhs)) {
    return *left == std::get<double>(rhs);
  }
  if (const auto left = std::get_if<std::string>(&lhs)) {
    return *left == std::get<std::string>(rhs);
  }
  if (const auto left = std::get_if<ListPtr>(&lhs)) {
    return left->get() == std::get<ListPtr>(rhs).get();
  }
  if (const auto left = std::get_if<TuplePtr>(&lhs)) {
    return left->get() == std::get<TuplePtr>(rhs).get();
  }
  if (const auto left = std::get_if<DictPtr>(&lhs)) {
    return left->get() == std::get<DictPtr>(rhs).get();
  }
  if (const auto left = std::get_if<ClassPtr>(&lhs)) {
    return left->get() == std::get<ClassPtr>(rhs).get();
  }
  if (const auto left = std::get_if<InstancePtr>(&lhs)) {
    return left->get() == std::get<InstancePtr>(rhs).get();
  }
  if (const auto left = std::get_if<FunctionPtr>(&lhs)) {
    return left->get() == std::get<FunctionPtr>(rhs).get();
  }
  if (const auto left = std::get_if<BoundMethodPtr>(&lhs)) {
    return left->get() == std::get<BoundMethodPtr>(rhs).get();
  }
  if (const auto left = std::get_if<ModulePtr>(&lhs)) {
    return left->get() == std::get<ModulePtr>(rhs).get();
  }
  return false;
}

inline Value is_(const Value & lhs, const Value & rhs) {
  return identical(lhs, rhs);
}

inline Value is_not(const Value & lhs, const Value & rhs) {
  return !identical(lhs, rhs);
}

inline Value not_in(const Value & item, const Value & container) {
  return !contains(container, item);
}

inline Value pow_(const Value & lhs, const Value & rhs) {
  if (is_int(lhs) && is_int(rhs)) {
    auto exponent = as_int(rhs);
    if (exponent < 0) {
      return std::pow(as_float(lhs), as_float(rhs));
    }
    std::int64_t result = 1;
    std::int64_t base = as_int(lhs);
    while (exponent > 0) {
      if ((exponent & 1) != 0) {
        result *= base;
      }
      base *= base;
      exponent >>= 1;
    }
    return result;
  }
  if (is_number(lhs) && is_number(rhs)) {
    return std::pow(as_float(lhs), as_float(rhs));
  }
  throw PyError("TypeError", "unsupported operand type(s) for **");
}

inline Value bit_and(const Value & lhs, const Value & rhs) {
  if (const auto left = std::get_if<SetPtr>(&lhs)) {
    if (const auto right = std::get_if<SetPtr>(&rhs)) {
      std::vector<Value> items;
      for (const auto & item :(*left)->items) {
        if (SetHas((*right)->items, item)) {
          items.push_back(item);
        }
      }
      return MakeSet(std::move(items));
    }
  }
  return as_int(lhs) & as_int(rhs);
}

inline Value bit_or(const Value & lhs, const Value & rhs) {
  if (const auto left = std::get_if<SetPtr>(&lhs)) {
    if (const auto right = std::get_if<SetPtr>(&rhs)) {
      std::vector<Value> items =(*left)->items;
      for (const auto & item :(*right)->items) {
        SetAddUnique(items, item);
      }
      return MakeSet(std::move(items));
    }
  }
  return as_int(lhs) | as_int(rhs);
}

inline Value bit_xor(const Value & lhs, const Value & rhs) {
  if (const auto left = std::get_if<SetPtr>(&lhs)) {
    if (const auto right = std::get_if<SetPtr>(&rhs)) {
      return MakeSet(SetSymmetricDifferenceItems(*left, rhs));
    }
  }
  return as_int(lhs) ^ as_int(rhs);
}

inline Value shl(const Value & lhs, const Value & rhs) {
  return as_int(lhs) << as_int(rhs);
}

inline Value shr(const Value & lhs, const Value & rhs) {
  return as_int(lhs) >> as_int(rhs);
}

inline Value invert(const Value & value) {
  return ~as_int(value);
}

inline Value compare_op(const Value &, const Value &) {
  throw PyError("TypeError", "unsupported comparison");
}

inline Value neg(const Value & value) {
  if (is_int(value)) {
    return - as_int(value);
  }
  if (is_float(value)) {
    return - as_float(value);
  }
  throw PyError("TypeError", "bad operand type for unary -");
}

inline Value not_(const Value & value) {
  return !truth(value);
}

inline Value and_(const Value & lhs, const std::function<Value()> & rhs) {
  return truth(lhs)? rhs(): lhs;
}

inline Value or_(const Value & lhs, const std::function<Value()> & rhs) {
  return truth(lhs)? lhs: rhs();
}

inline std::vector<Value> range(const Value & start, const Value & stop, const Value & step) {
  const auto first = as_int(start);
  const auto last = as_int(stop);
  const auto increment = as_int(step);
  if (increment == 0) {
    throw PyError("ValueError", "range() arg 3 must not be zero");
  }
  std::vector<Value> result;
  if (increment > 0) {
    for (std::int64_t value = first; value < last; value += increment) {
      result.push_back(value);
    }
  } else {
    for (std::int64_t value = first; value > last; value += increment) {
      result.push_back(value);
    }
  }
  return result;
}

inline Value call(const Value & callable, const std::vector<Value> & args);

inline ClassPtr AsClass(const Value & value) {
  if (const auto klass = std::get_if<ClassPtr>(&value)) {
    return *klass;
  }
  throw PyError("TypeError", "expected class");
}

struct MethodRef {
  Value function;
  ClassPtr owner;
};

inline MethodRef FindMethodInfo(const ClassPtr & klass, const std::string & name) {
  for (const auto & current : ClassLineage(klass)) {
    for (const auto & [key, value] : current->methods) {
      if (key == name) {
        return MethodRef{value, current};
      }
    }
  }
  throw PyError("AttributeError", "class has no attribute '" + name + "'");
}

struct MethodContext {
  ClassPtr owner;
  Value self;
};

inline std::vector<MethodContext> & MethodContextStack() {
  static thread_local std::vector<MethodContext> stack;
  return stack;
}

struct MethodContextGuard {
  MethodContextGuard(ClassPtr owner, Value self) {
    MethodContextStack().push_back(MethodContext{std::move(owner), std::move(self)});
  }

  ~MethodContextGuard() {
    MethodContextStack().pop_back();
  }
};

inline Value getattr(const Value & object, const std::string & name) {
  if (const auto instance = std::get_if<InstancePtr>(&object)) {
    for (const auto & [key, value] :(*instance)->attrs) {
      if (key == name) {
        return value;
      }
    }
    return
      MakeBoundMethod(
        *instance,
        FindMethodInfo((*instance)->klass, name).function,
        FindMethodInfo((*instance)->klass, name).owner
      );
  }
  if (const auto klass = std::get_if<ClassPtr>(&object)) {
    return FindMethodInfo(*klass, name).function;
  }
  if (const auto super = std::get_if<SuperPtr>(&object)) {
    ClassPtr selfClass;
    if (const auto instance = std::get_if<InstancePtr>(&(*super)->self)) {
      selfClass =(*instance)->klass;
    } else {
      throw PyError("TypeError", "super() requires an instance");
    }
    const auto lineage = ClassLineage(selfClass);
    std::size_t start = 0;
    for (std::size_t i = 0; i < lineage.size(); ++i) {
      if (lineage[i] ==(*super)->owner) {
        start = i + 1;
        break;
      }
    }
    for (std::size_t i = start; i < lineage.size(); ++i) {
      for (const auto & [key, value] : lineage[i]->methods) {
        if (key == name) {
          return MakeBoundMethod((*super)->self, value, lineage[i]);
        }
      }
    }
    throw PyError("AttributeError", "super object has no attribute '" + name + "'");
  }
  if (const auto module = std::get_if<ModulePtr>(&object)) {
    for (const auto & [key, value] :(*module)->attrs) {
      if (key == name) {
        return value;
      }
    }
    if ((*module)->frame) {
      try {
        return (*module)->frame->get(name);
      } catch (const PyError &) {}
    }
    if ((*module)->isPackage) {
      try {
        return GetModule((*module)->name + "." + name);
      } catch (const PyError &) {}
    }
    throw PyError("AttributeError", "module has no attribute '" + name + "'");
  }
  if (const auto list = std::get_if<ListPtr>(&object)) {
    if (name == "append") {
      ListPtr listPtr = *list;
      return
        MakeFunction(
          "append",
          [listPtr](std::vector<Value> args) -> Value {
            append(Value(listPtr), args.at(0));
            return None();
          }
        );
    }
    throw PyError("AttributeError", "list has no attribute '" + name + "'");
  }
  if (const auto set = std::get_if<SetPtr>(&object)) {
    SetPtr setPtr = *set;
    if (name == "add") {
      return
        MakeFunction(
          "add",
          [setPtr](std::vector<Value> args) -> Value {
            set_add(Value(setPtr), args.at(0));
            return None();
          }
        );
    }
    if (name == "union") {
      return
        MakeFunction(
          "union",
          [setPtr](std::vector<Value> args) -> Value {
            return MakeSet(SetUnionItems(setPtr, args));
          }
        );
    }
    if (name == "intersection") {
      return
        MakeFunction(
          "intersection",
          [setPtr](std::vector<Value> args) -> Value {
            return MakeSet(SetIntersectionItems(setPtr, args));
          }
        );
    }
    if (name == "difference") {
      return
        MakeFunction(
          "difference",
          [setPtr](std::vector<Value> args) -> Value {
            return MakeSet(SetDifferenceItems(setPtr, args));
          }
        );
    }
    if (name == "symmetric_difference") {
      return
        MakeFunction(
          "symmetric_difference",
          [setPtr](std::vector<Value> args) -> Value {
            return MakeSet(SetSymmetricDifferenceItems(setPtr, args.at(0)));
          }
        );
    }
    if (name == "copy") {
      return
        MakeFunction(
          "copy",
          [setPtr](std::vector<Value>) -> Value {
            return MakeSet(setPtr->items);
          }
        );
    }
    if (name == "update") {
      return
        MakeFunction(
          "update",
          [setPtr](std::vector<Value> args) -> Value {
            setPtr->items = SetUnionItems(setPtr, args);
            return None();
          }
        );
    }
    if (name == "intersection_update") {
      return
        MakeFunction(
          "intersection_update",
          [setPtr](std::vector<Value> args) -> Value {
            setPtr->items = SetIntersectionItems(setPtr, args);
            return None();
          }
        );
    }
    if (name == "difference_update") {
      return
        MakeFunction(
          "difference_update",
          [setPtr](std::vector<Value> args) -> Value {
            setPtr->items = SetDifferenceItems(setPtr, args);
            return None();
          }
        );
    }
    if (name == "symmetric_difference_update") {
      return
        MakeFunction(
          "symmetric_difference_update",
          [setPtr](std::vector<Value> args) -> Value {
            setPtr->items = SetSymmetricDifferenceItems(setPtr, args.at(0));
            return None();
          }
        );
    }
    if (name == "discard") {
      return
        MakeFunction(
          "discard",
          [setPtr](std::vector<Value> args) -> Value {
            for (auto it = setPtr->items.begin(); it != setPtr->items.end(); ++it) {
              if (equal(*it, args.at(0))) {
                setPtr->items.erase(it);
                break;
              }
            }
            return None();
          }
        );
    }
    if (name == "remove") {
      return
        MakeFunction(
          "remove",
          [setPtr](std::vector<Value> args) -> Value {
            for (auto it = setPtr->items.begin(); it != setPtr->items.end(); ++it) {
              if (equal(*it, args.at(0))) {
                setPtr->items.erase(it);
                return None();
              }
            }
            throw PyError("KeyError", "KeyError");
          }
        );
    }
    if (name == "pop") {
      return
        MakeFunction(
          "pop",
          [setPtr](std::vector<Value>) -> Value {
            if (setPtr->items.empty()) {
              throw PyError("KeyError", "pop from an empty set");
            }
            const Value item = setPtr->items.front();
            setPtr->items.erase(setPtr->items.begin());
            return item;
          }
        );
    }
    if (name == "clear") {
      return
        MakeFunction(
          "clear",
          [setPtr](std::vector<Value>) -> Value {
            setPtr->items.clear();
            return None();
          }
        );
    }
    if (name == "issubset") {
      return
        MakeFunction(
          "issubset",
          [setPtr](std::vector<Value> args) -> Value {
            return SetIsSubset(setPtr, args.at(0));
          }
        );
    }
    if (name == "issuperset") {
      return
        MakeFunction(
          "issuperset",
          [setPtr](std::vector<Value> args) -> Value {
            return SetIsSuperset(setPtr, args.at(0));
          }
        );
    }
    if (name == "isdisjoint") {
      return
        MakeFunction(
          "isdisjoint",
          [setPtr](std::vector<Value> args) -> Value {
            return SetIsDisjoint(setPtr, args.at(0));
          }
        );
    }
    throw PyError("AttributeError", "set has no attribute '" + name + "'");
  }
  throw PyError("AttributeError", "object has no attribute '" + name + "'");
}

inline void setattr(const Value & object, const std::string & name, const Value & value) {
  if (const auto instance = std::get_if<InstancePtr>(&object)) {
    for (auto & [key, existing] :(*instance)->attrs) {
      if (key == name) {
        existing = value;
        return;
      }
    }
    (*instance)->attrs.emplace_back(name, value);
    return;
  }
  if (const auto klass = std::get_if<ClassPtr>(&object)) {
    for (auto & [key, existing] :(*klass)->methods) {
      if (key == name) {
        existing = value;
        return;
      }
    }
    (*klass)->methods.emplace_back(name, value);
    return;
  }
  if (const auto module = std::get_if<ModulePtr>(&object)) {
    if ((*module)->frame) {
      (*module)->frame->set(name, value);
      return;
    }
    for (auto & [key, existing] :(*module)->attrs) {
      if (key == name) {
        existing = value;
        return;
      }
    }
    (*module)->attrs.emplace_back(name, value);
    return;
  }
  throw PyError("AttributeError", "object does not support attribute assignment");
}

inline Value call_method(const Value & object, const std::string & name, const std::vector<Value> & args) {
  return call(getattr(object, name), args);
}

inline Value binary_op(const Value &, const Value &) {
  throw PyError("TypeError", "unsupported binary operation");
}

inline Value call(const Value & callable, const std::vector<Value> & args) {
  if (const auto klass = std::get_if<ClassPtr>(&callable)) {
    auto instance = std::make_shared<Instance>(Instance{*klass, {}});
    try {
      const auto init = FindMethodInfo(*klass, "__init__");
      std::vector<Value> initArgs;
      initArgs.reserve(args.size() + 1);
      initArgs.push_back(instance);
      initArgs.insert(initArgs.end(), args.begin(), args.end());
      MethodContextGuard guard(init.owner, instance);
      call(init.function, initArgs);
      return instance;
    } catch (const PyError &) {
      if (IsSubclassOf(*klass, "BaseException")) {
        return MakeExceptionInstance(*klass, args);
      }
      if (!args.empty()) {
        throw PyError("TypeError", "class takes no arguments");
      }
      return instance;
    }
  }
  if (const auto function = std::get_if<FunctionPtr>(&callable)) {
    return (*function)->fn(args);
  }
  if (const auto method = std::get_if<BoundMethodPtr>(&callable)) {
    std::vector<Value> methodArgs;
    methodArgs.reserve(args.size() + 1);
    methodArgs.push_back((*method)->self);
    methodArgs.insert(methodArgs.end(), args.begin(), args.end());
    MethodContextGuard guard((*method)->owner,(*method)->self);
    return call((*method)->function, methodArgs);
  }
  throw PyError("TypeError", "object is not callable");
}

inline ClassPtr BuiltinClass(const std::string & name) {
  static std::map<std::string, ClassPtr> classes;
  auto & slot = classes[name];
  if (!slot) {
    slot = MakeClassPtr(name);
  }
  return slot;
}

inline ClassPtr TypeOf(const Value & value) {
  if (std::holds_alternative<NoneType>(value)) {
    return BuiltinClass("NoneType");
  }
  if (std::holds_alternative<bool>(value)) {
    return BuiltinClass("bool");
  }
  if (std::holds_alternative<std::int64_t>(value)) {
    return BuiltinClass("int");
  }
  if (std::holds_alternative<double>(value)) {
    return BuiltinClass("float");
  }
  if (std::holds_alternative<std::string>(value)) {
    return BuiltinClass("str");
  }
  if (std::holds_alternative<ListPtr>(value)) {
    return BuiltinClass("list");
  }
  if (std::holds_alternative<TuplePtr>(value)) {
    return BuiltinClass("tuple");
  }
  if (std::holds_alternative<DictPtr>(value)) {
    return BuiltinClass("dict");
  }
  if (std::holds_alternative<SetPtr>(value)) {
    return BuiltinClass("set");
  }
  if (std::holds_alternative<ClassPtr>(value)) {
    return BuiltinClass("type");
  }
  if (const auto instance = std::get_if<InstancePtr>(&value)) {
    return (*instance)->klass;
  }
  if (std::holds_alternative<FunctionPtr>(value)) {
    return BuiltinClass("function");
  }
  if (std::holds_alternative<BoundMethodPtr>(value)) {
    return BuiltinClass("method");
  }
  if (std::holds_alternative<SuperPtr>(value)) {
    return BuiltinClass("super");
  }
  if (std::holds_alternative<GeneratorPtr>(value)) {
    return BuiltinClass("generator");
  }
  return BuiltinClass("module");
}

inline bool IsInstanceOf(const Value & value, const Value & type) {
  const auto actual = TypeOf(value);
  if (const auto klass = std::get_if<ClassPtr>(&type)) {
    if (IsSubclassOf(actual,(*klass)->name)) {
      return true;
    }
    return actual->name == "bool" &&(*klass)->name == "int";
  }
  if (const auto function = std::get_if<FunctionPtr>(&type)) {
    if (IsSubclassOf(actual,(*function)->name)) {
      return true;
    }
    return actual->name == "bool" &&(*function)->name == "int";
  }
  if (const auto tuple = std::get_if<TuplePtr>(&type)) {
    for (const auto & item :(*tuple)->items) {
      if (IsInstanceOf(value, item)) {
        return true;
      }
    }
    return false;
  }
  throw PyError("TypeError", "isinstance() arg 2 must be a type or tuple of types");
}

inline Value Builtin(const std::string & name) {
  static const std::map<std::string, Value> table = [] {
    std::map<std::string, Value> result;
    result.emplace(
      "len",
      MakeFunction(
        "len",
        [](std::vector<Value> args) -> Value {
          return len(args.at(0));
        }
      )
    );
    result.emplace(
      "print",
      MakeFunction(
        "print",
        [](std::vector<Value> args) -> Value {
          for (std::size_t i = 0; i < args.size(); ++i) {
            if (i > 0) {
              std::cout << ' ';
            }
            std::cout << to_string(args[i]);
          }
          std::cout << '\n';
          return None();
        }
      )
    );
    result.emplace(
      "abs",
      MakeFunction(
        "abs",
        [](std::vector<Value> args) -> Value {
          if (is_int(args.at(0))) {
            const auto value = as_int(args.at(0));
            return value < 0? - value: value;
          }
          return std::fabs(as_float(args.at(0)));
        }
      )
    );
    result.emplace(
      "all",
      MakeFunction(
        "all",
        [](std::vector<Value> args) -> Value {
          for (const auto & item : iter(args.at(0))) {
            if (!truth(item)) {
              return false;
            }
          }
          return true;
        }
      )
    );
    result.emplace(
      "any",
      MakeFunction(
        "any",
        [](std::vector<Value> args) -> Value {
          for (const auto & item : iter(args.at(0))) {
            if (truth(item)) {
              return true;
            }
          }
          return false;
        }
      )
    );
    result.emplace(
      "bool",
      MakeFunction(
        "bool",
        [](std::vector<Value> args) -> Value {
          return args.empty()? false: truth(args.at(0));
        }
      )
    );
    result.emplace(
      "int",
      MakeFunction(
        "int",
        [](std::vector<Value> args) -> Value {
          if (args.empty()) {
            return 0;
          }
          if (const auto text = std::get_if<std::string>(&args.at(0))) {
            return static_cast<std::int64_t>(std::stoll(*text));
          }
          if (is_float(args.at(0))) {
            return static_cast<std::int64_t>(as_float(args.at(0)));
          }
          return as_int(args.at(0));
        }
      )
    );
    result.emplace(
      "float",
      MakeFunction(
        "float",
        [](std::vector<Value> args) -> Value {
          if (args.empty()) {
            return 0.0;
          }
          if (const auto text = std::get_if<std::string>(&args.at(0))) {
            return std::stod(*text);
          }
          return as_float(args.at(0));
        }
      )
    );
    result.emplace(
      "str",
      MakeFunction(
        "str",
        [](std::vector<Value> args) -> Value {
          return args.empty()? Str(""): Str(to_string(args.at(0)));
        }
      )
    );
    result.emplace(
      "repr",
      MakeFunction(
        "repr",
        [](std::vector<Value> args) -> Value {
          return Str(repr(args.at(0)));
        }
      )
    );
    result.emplace(
      "list",
      MakeFunction(
        "list",
        [](std::vector<Value> args) -> Value {
          return args.empty()? MakeList( {}): MakeList(iter(args.at(0)));
        }
      )
    );
    result.emplace(
      "tuple",
      MakeFunction(
        "tuple",
        [](std::vector<Value> args) -> Value {
          return args.empty()? MakeTuple( {}): MakeTuple(iter(args.at(0)));
        }
      )
    );
    result.emplace(
      "set",
      MakeFunction(
        "set",
        [](std::vector<Value> args) -> Value {
          return args.empty()? MakeSet( {}): MakeSet(iter(args.at(0)));
        }
      )
    );
    result.emplace(
      "dict",
      MakeFunction(
        "dict",
        [](std::vector<Value> args) -> Value {
          if (args.empty()) {
            return MakeDict( {});
          }
          if (const auto source = std::get_if<DictPtr>(&args.at(0))) {
            return MakeDict((*source)->items);
          }
          std::vector<std::pair<Value, Value>> items;
          for (const auto & entry : iter(args.at(0))) {
            const auto pair = iter(entry);
            if (pair.size() != 2) {
              throw PyError("ValueError", "dictionary update sequence element has wrong length");
            }
            items.emplace_back(pair[0], pair[1]);
          }
          return MakeDict(std::move(items));
        }
      )
    );
    result.emplace(
      "range",
      MakeFunction(
        "range",
        [](std::vector<Value> args) -> Value {
          if (args.size() == 1) {
            return MakeList(range(Int(0), args.at(0), Int(1)));
          }
          if (args.size() == 2) {
            return MakeList(range(args.at(0), args.at(1), Int(1)));
          }
          if (args.size() == 3) {
            return MakeList(range(args.at(0), args.at(1), args.at(2)));
          }
          throw PyError("TypeError", "range() takes one to three arguments");
        }
      )
    );
    result.emplace(
      "enumerate",
      MakeFunction(
        "enumerate",
        [](std::vector<Value> args) -> Value {
          std::vector<Value> resultItems;
          std::int64_t index = 0;
          for (const auto & item : iter(args.at(0))) {
            resultItems.push_back(MakeTuple( {index, item}));
            ++index;
          }
          return MakeList(std::move(resultItems));
        }
      )
    );
    result.emplace(
      "zip",
      MakeFunction(
        "zip",
        [](std::vector<Value> args) -> Value {
          std::vector<std::vector<Value>> lists;
          std::size_t count = static_cast<std::size_t>(-1);
          for (const auto & arg : args) {
            lists.push_back(iter(arg));
            count = std::min(count, lists.back().size());
          }
          if (lists.empty()) {
            count = 0;
          }
          std::vector<Value> resultItems;
          for (std::size_t i = 0; i < count; ++i) {
            std::vector<Value> tupleItems;
            for (const auto & list : lists) {
              tupleItems.push_back(list[i]);
            }
            resultItems.push_back(MakeTuple(std::move(tupleItems)));
          }
          return MakeList(std::move(resultItems));
        }
      )
    );
    result.emplace(
      "map",
      MakeFunction(
        "map",
        [](std::vector<Value> args) -> Value {
          const auto values = iter(args.at(1));
          std::vector<Value> resultItems;
          for (const auto & value : values) {
            resultItems.push_back(call(args.at(0), {value}));
          }
          return MakeList(std::move(resultItems));
        }
      )
    );
    result.emplace(
      "filter",
      MakeFunction(
        "filter",
        [](std::vector<Value> args) -> Value {
          std::vector<Value> resultItems;
          for (const auto & value : iter(args.at(1))) {
            const bool keep = std::holds_alternative<NoneType>(args.at(0))? truth(value): truth(call(args.at(0), {value}));
            if (keep) {
              resultItems.push_back(value);
            }
          }
          return MakeList(std::move(resultItems));
        }
      )
    );
    result.emplace(
      "sum",
      MakeFunction(
        "sum",
        [](std::vector<Value> args) -> Value {
          Value total = args.size() > 1? args.at(1): Int(0);
          for (const auto & item : iter(args.at(0))) {
            total = add(total, item);
          }
          return total;
        }
      )
    );
    const auto minmax = [](std::vector<Value> args, bool wantMax) -> Value {
      std::vector<Value> values;
      if (args.size() == 1) {
        values = iter(args.at(0));
      } else {
        values = args;
      }
      if (values.empty()) {
        throw PyError("ValueError", "min()/max() arg is an empty sequence");
      }
      Value best = values.at(0);
      for (std::size_t i = 1; i < values.size(); ++i) {
        const bool better = wantMax? less(best, values[i]): less(values[i], best);
        if (better) {
          best = values[i];
        }
      }
      return best;
    };
    result.emplace(
      "min",
      MakeFunction(
        "min",
        [minmax](std::vector<Value> args) -> Value {
          return minmax(std::move(args), false);
        }
      )
    );
    result.emplace(
      "max",
      MakeFunction(
        "max",
        [minmax](std::vector<Value> args) -> Value {
          return minmax(std::move(args), true);
        }
      )
    );
    result.emplace(
      "sorted",
      MakeFunction(
        "sorted",
        [](std::vector<Value> args) -> Value {
          auto values = iter(args.at(0));
          std::sort(
            values.begin(),
            values.end(),
            [](const Value & lhs, const Value & rhs) {
              return less(lhs, rhs);
            }
          );
          return MakeList(std::move(values));
        }
      )
    );
    result.emplace(
      "reversed",
      MakeFunction(
        "reversed",
        [](std::vector<Value> args) -> Value {
          auto values = iter(args.at(0));
          std::reverse(values.begin(), values.end());
          return MakeList(std::move(values));
        }
      )
    );
    result.emplace(
      "round",
      MakeFunction(
        "round",
        [](std::vector<Value> args) -> Value {
          if (is_int(args.at(0))) {
            return args.at(0);
          }
          return static_cast<std::int64_t>(std::nearbyint(as_float(args.at(0))));
        }
      )
    );
    result.emplace(
      "chr",
      MakeFunction(
        "chr",
        [](std::vector<Value> args) -> Value {
          return std::string(1, static_cast<char>(as_int(args.at(0))));
        }
      )
    );
    result.emplace(
      "ord",
      MakeFunction(
        "ord",
        [](std::vector<Value> args) -> Value {
          return Int(static_cast<std::int64_t>(std::get<std::string>(args.at(0)).at(0)));
        }
      )
    );
    result.emplace(
      "hex",
      MakeFunction(
        "hex",
        [](std::vector<Value> args) -> Value {
          auto value = as_int(args.at(0));
          const bool negative = value < 0;
          const auto magnitude = negative? - value: value;
          std::ostringstream stream;
          stream << std::hex << magnitude;
          return Str((negative? "-0x": "0x") + stream.str());
        }
      )
    );
    result.emplace(
      "bin",
      MakeFunction(
        "bin",
        [](std::vector<Value> args) -> Value {
          auto value = as_int(args.at(0));
          const bool negative = value < 0;
          auto magnitude = negative? - value: value;
          std::string digits;
          do {
            digits.push_back(static_cast<char>('0' +(magnitude & 1)));
            magnitude >>= 1;
          } while (magnitude != 0);
          std::reverse(digits.begin(), digits.end());
          return Str((negative? "-0b": "0b") + digits);
        }
      )
    );
    result.emplace(
      "pow",
      MakeFunction(
        "pow",
        [](std::vector<Value> args) -> Value {
          return pow_(args.at(0), args.at(1));
        }
      )
    );
    result.emplace(
      "divmod",
      MakeFunction(
        "divmod",
        [](std::vector<Value> args) -> Value {
          return MakeTuple( {floordiv(args.at(0), args.at(1)), mod(args.at(0), args.at(1))});
        }
      )
    );
    result.emplace(
      "getattr",
      MakeFunction(
        "getattr",
        [](std::vector<Value> args) -> Value {
          return getattr(args.at(0), as_string(args.at(1)));
        }
      )
    );
    result.emplace(
      "setattr",
      MakeFunction(
        "setattr",
        [](std::vector<Value> args) -> Value {
          setattr(args.at(0), as_string(args.at(1)), args.at(2));
          return None();
        }
      )
    );
    result.emplace(
      "hasattr",
      MakeFunction(
        "hasattr",
        [](std::vector<Value> args) -> Value {
          try {
            (void) getattr(args.at(0), as_string(args.at(1)));
            return true;
          } catch (const PyError &) {
            return false;
          }
        }
      )
    );
    result.emplace(
      "callable",
      MakeFunction(
        "callable",
        [](std::vector<Value> args) -> Value {
          return
            std::holds_alternative<FunctionPtr>(
              args.at(0)
            ) || std::holds_alternative<ClassPtr>(args.at(0)) || std::holds_alternative<BoundMethodPtr>(args.at(0));
        }
      )
    );
    result.emplace(
      "type",
      MakeFunction(
        "type",
        [](std::vector<Value> args) -> Value {
          return TypeOf(args.at(0));
        }
      )
    );
    result.emplace(
      "isinstance",
      MakeFunction(
        "isinstance",
        [](std::vector<Value> args) -> Value {
          return IsInstanceOf(args.at(0), args.at(1));
        }
      )
    );
    result.emplace(
      "super",
      MakeFunction(
        "super",
        [](std::vector<Value> args) -> Value {
          if (args.empty()) {
            if (MethodContextStack().empty()) {
              throw PyError("RuntimeError", "super(): no current method");
            }
            const auto context = MethodContextStack().back();
            return MakeSuper(context.owner, context.self);
          }
          if (args.size() == 2) {
            return MakeSuper(AsClass(args.at(0)), args.at(1));
          }
          throw PyError("TypeError", "super() takes zero or two arguments");
        }
      )
    );
    result.emplace(
      "iter",
      MakeFunction(
        "iter",
        [](std::vector<Value> args) -> Value {
          return MakeList(iter(args.at(0)));
        }
      )
    );
    result.emplace(
      "next",
      MakeFunction(
        "next",
        [](std::vector<Value> args) -> Value {
          if (const auto generator = std::get_if<GeneratorPtr>(&args.at(0))) {
            try {
              return (*generator)->next();
            } catch (const PyError & error) {
              if (error.type == "StopIteration" && args.size() > 1) {
                return args.at(1);
              }
              throw;
            }
          }
          throw PyError("TypeError", "object is not an iterator");
        }
      )
    );
    return result;
  }();

  const auto found = table.find(name);
  if (found == table.end()) {
    throw PyError("NameError", "name '" + name + "' is not defined");
  }
  return found->second;
}

inline void print() {
  std::cout << '\n';
}

template <typename... Rest>
void print(const Value & first, const Rest &... rest) {
  std::cout << to_string(first);
  ((std::cout << ' ' << to_string(rest)),...);
  std::cout << '\n';
}
} // namespace py
