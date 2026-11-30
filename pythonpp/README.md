# Python++ (working title)

Python++ is a staged Python-to-C++ compiler built on macropp.

It does not add C++ types or Cython-style features to Python. It compiles
ordinary Python syntax into C++ that uses a runtime which emulates Python
values and behavior.

The current implementation is a deliberately small vertical slice. It proves
the pipeline:

```text
Python source
    |
    v
macropp + pythonpp.macro
    |
    v
C++ emitter program
    |
    v
compile and run the emitter
    |
    v
final C++ source
    |
    v
compile and link pythonpp/runtime.hpp
    |
    v
native executable
```

## Run the slice

Build the project first:

```sh
meson compile -C builddir
```

Then:

```sh
./pythonpp/pythonpp pythonpp/test.py
```

Output:

```text
3
```

`pythonpp/pythonpp` orchestrates the stages. It writes intermediate files under
`builddir/pythonpp/`.

## What the slice supports

- integer and string literals
- `True`, `False`, and `None`
- bare names
- assignment
- arithmetic: `+`, `-`, `*`, `/`, `//`, `%`, `**`
- bitwise operators: `&`, `|`, `^`, `~`, `<<`, `>>`
- comparisons: `==`, `!=`, `<`, `<=`, `>`, `>=`, `is`, `is not`, `in`, `not in`
- augmented assignment: `+=`, `-=`, `*=`, `/=`, `//=`, `%=`, `**=`, `&=`, `|=`, `^=`, `<<=`, `>>=`
- boolean operators: `and`, `or`, `not`, with short-circuit evaluation
- unary minus
- `if` / `elif` / `else`
- `while`
- `for ... in range(...)` and `for ... in` over lists, tuples, dicts, sets, and strings
- `break`, `continue`, and `pass`
- list, tuple, dict, and set literals
- indexing, item assignment, slices, and slice assignment
- `len`, `in`, `tuple(...)`, `list(...)`, `set(...)`, `dict(...)`, `range(...)` as a value, list `.append(...)`, and set `.add(...)`
- set algebra with `|`, `&`, `-`, and `^`, plus `union`, `intersection`, `difference`, `symmetric_difference`, their `*_update` forms, `copy`, `discard`, `remove`, `pop`, `clear`, `issubset`, `issuperset`, and `isdisjoint`
- common builtins: `abs`, `all`, `any`, `bool`, `int`, `float`, `str`, `repr`, `enumerate`, `zip`, `map`, `filter`, `sum`, `min`, `max`, `sorted`, `reversed`, `round`, `chr`, `ord`, `hex`, `bin`, `pow`, `divmod`, `getattr`, `setattr`, `hasattr`, `callable`, `type`, `isinstance`, `iter`
- list, set, and dict comprehensions with one `for` clause and an optional `if`
- generator functions with `yield` and statement-form `yield from`
- lazy `next(generator)` with optional default
- generator iteration and `StopIteration`
- generator expressions, currently evaluated eagerly
- `def` with positional parameters
- nested functions and returned closures
- `global` and `nonlocal`
- `return`
- classes with single and multiple inheritance, `super()`, `__init__`, methods, instance attributes, and method calls
- `raise`, `raise ... from ...`, and bare re-raise
- `try` / `except` / `else` / `finally`
- built-in exception hierarchy including `Exception`, `ArithmeticError`, `LookupError`, and their subclasses
- custom exception classes derived from `Exception` or its subclasses
- bare `except:`
- exception handlers with `as name`
- imports of built-in modules `math`, `sys`, `random`, `time`, `string`, and `os`
- expanded `math` trigonometry, logarithms, factorial, gcd, and constants
- `random` seeding, integers, floats, choice, randrange, and shuffle
- `time` time, perf_counter, monotonic, and sleep
- `string` character-class constants
- minimal `os` access: `getcwd`, `getenv`, `sep`, `linesep`, and `name`
- imports of user modules found next to the importing file
- package directories with `__init__.py`
- dotted imports and nested packages such as `pkg.sub.mod`
- module globals, functions, state, and one-time initialization
- package attributes for imported submodules
- `import x`, `import x as y`, `import x, y`
- `from x import a`, `from x import a as b`, and multiple plain names
- `import pkg.mod`, `import pkg.mod as m`, `from pkg import mod`, `from pkg.mod import a`
- `print`
- frame-based local variables
- multiple `print` arguments

Example:

```python
def greet(name):
    return "hi, " + name

x = 1
print(greet("world"))
print(x + 2)
```

## How it works

### 1. macropp emits IR-builder code

`pythonpp/pythonpp.macro` translates Python syntax into C++ calls that build an
intermediate representation.

For example:

```python
x = 1
```

becomes:

```cpp
__block.add(py::ir::assign(py::ir::name("x"), py::ir::number("1")));
```

Function calls and operators become IR nodes:

```cpp
py::ir::binary("+", py::ir::name("a"), py::ir::name("b"))
py::ir::call(py::ir::name("add"), { py::ir::name("x"), py::ir::number("2") })
```

The `|ir` template filter is registered by the Python++ front-end driver, not
by macropp. It wraps bare names and literals into IR nodes, so the macros can
hand structured atoms to the emitter without a Python parser in macropp core.

### 2. The emitter understands the whole program

`pythonpp/codegen.cpp` walks the IR. It:

- collects function names and emits C++ prototypes
- collects assigned names per scope and emits declarations
- maps Python names to C++ variable/function names
- emits direct C++ calls for known Python functions
- emits runtime calls for Python operations such as addition and printing

For the example above it produces:

```cpp
#include <pythonpp/runtime.hpp>
#include <iostream>

py::Value pyfn_add(py::Value, py::Value);

py::Value pyfn_add(py::Value __v_a, py::Value __v_b) {
  return py::add(__v_a, __v_b);
}

int main() {
  py::Value __v_x;
  __v_x = py::Int("1");
  py::print(pyfn_add(__v_x, py::Int("2")));
  return 0;
}
```

### 3. The runtime provides Python values

`pythonpp/runtime.hpp` currently provides:

- `py::Value`
- integers, doubles, strings, and `None`
- `py::add`, `py::sub`, `py::mul`, `py::truediv`
- `py::print`

Operations stay runtime calls for now. This keeps Python semantics independent
of C++ types.

## Why the staged design

The emitter has whole-program information, so it can solve problems that a
local macro expansion cannot:

- where to declare variables
- which names are functions and which are values
- which calls can be direct C++ calls
- which operations must go through the runtime
- future scope, closure, class, and exception handling

The macro layer stays focused on syntax. The emitter handles semantics and
code generation.

## Language extensions

Because the front end is macropp, a syntax extension is a macro definition. For
example, a `repeat` statement can lower to existing IR:

```text
#@repeat [prefix] "repeat" :n:expr ":" :body:block =>
for (auto __i = 0; __i < py::as_int(:n); ++__i) {
  :body|expand
}
```

Extensions that need new behavior can lower to runtime calls. Extensions that
need new control-flow semantics can add an IR node and a codegen rule.

## Current limitations

This is a proof of the pipeline, not a Python implementation yet.

- no dict algebra such as merging with `|`
- no generator `send` or lazy generator expressions; `yield from` is statement-only and does not expose the delegated return value
- bare `return` is not supported; return a value or omit it
- no class attributes, properties, or special methods beyond `__init__`
- exception chaining exposes `__cause__`, `__context__`, and `__suppress_context__`; traceback formatting is not implemented
- no `open`, `input`, or most third-party modules
- `random` uses the C++ engine rather than CPython's RNG
- all handlers in one `try` must be uniformly named, plain, or bare
- no relative imports, `PYTHONPATH`, or circular imports
- no wildcard imports or mixed alias/plain multi-imports
- native packages are resolved from the main script directory only
- an unparenthesized negative exponent such as `2 ** -1` is not accepted; write `2 ** (-1)`
- integers are 64-bit
- strings are byte strings
- allocation is not yet modeled
- expression statements are limited to `print` and `list.append(...)`
- `break` and `continue` cannot appear inside a `finally` body

The next milestone is implicit exception context and more standard-library
modules.

## Tests

`pythonpp/tests/` contains small programs with expected output. Run them with:

```sh
./pythonpp/run_tests.sh
```

The Meson test target runs the same suite:

```sh
meson test -C builddir pythonpp --print-errorlogs
```

## Files

```text
pythonpp/
  ir.hpp          IR nodes and builder functions
  codegen.cpp     scopes, declarations, final C++ emission
  runtime.hpp     Python value runtime
  pythonpp.macro  Python syntax -> IR builder calls
  driver.cpp      macropp front-end host; registers the ir filter
  filter.cpp      Python++-specific ir filter callback
  filter.hpp      filter registration entry point
  pythonpp        pipeline driver
  run_tests.sh    integration test runner
  tests/          Python programs and expected output
  test.py         quick manual smoke test
```
