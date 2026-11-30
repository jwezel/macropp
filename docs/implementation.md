# macropp implementation notes

Notes about the C++23 implementation of the macropp macro processor.

For a complete, beginner-friendly explanation of the language and the command
line, see the [user manual](user-manual.md).

## Features

- C-like lexer with comments, strings, and multi-character operators.
- JIT directives and block scopes:
  ```c
  //@add [infixl add] :a "+" :b:mul => add(:a, :b)
  ```
- Prefix, postfix, infix, and mixfix rules.
- Named precedence levels and Pratt parsing.
- Pattern groups, alternation, and rule variants.
- Group repetition: `(:x ";")+`, `(:x)...(",")`.
- Capture constraints: `:x`, `:x:mul`, `:x:50`, `:s:string`,
  `:args:list`, `:body:block`.
- Capture repetition: `:x?`, `:x...`, `:x*`, `:x+`, `:x...(",")`, with
  backtracking when a following capture needs items.
- Template substitution and filters: `|paren`, `|norm`, `|trim`,
  `|join("...")`.
- Template tags: `{% if %}`, `{% else %}`, `{% for %}`, `zip(...)`.
- Recursive `:block` expansion with `|expand`, `--expand-blocks`,
  `--expand-depth`, and `--expand-fixpoint`.
- A registered-filter callback API for embedding programs. The `macropp` CLI
  registers only the built-in filters; hosts can add their own.
- A staged Python-to-C++ compiler experiment under `pythonpp/`, using macropp
  as its syntax front end and a C++ emitter for scope and declaration
  analysis.
- Indentation-aware `:block` suites via `python_indent` or YAML `indent: true`.
- Block-level `profile=` switching and `files=` rule filtering.
- Position-aware JIT activation; macro invocations can span directives, blocks,
  and nested scopes, including blocks that change lexer profile.
- Profile-aware recursive `|expand` of captured bodies across profile changes.
- Template escapes for newlines, tabs, and carriage returns (`\n`, `\t`, `\r`).
- Custom identifier and number regexes in YAML lexer profiles.
- YAML configuration with `glaze/9.1.0`.
- Built-in lexer profiles `c_like`, `raw_c_like`, `python`, `python_indent`,
  and `json`, plus custom profiles from YAML.
- `--list-profiles` for discovering built-in and configured profiles.
- Splice-based output.
- CLI built with [clipp](https://github.com/muellan/clipp).

## Build

Requirements:

- C++23 compiler
- Meson and Ninja
- Conan 2 (fetches clipp 1.2.3, glaze 9.1.0, and doctest 2.4.11)

From the repository root:

```bash
conan install . --output-folder=build --build=missing
meson setup builddir --native-file build/conan_meson_native.ini
meson compile -C builddir
meson test -C builddir --print-errorlogs
```

## Testing

The test suite uses [doctest](https://github.com/doctest/doctest). `meson test`
runs it through the build system; for the per-test report, run:

```bash
./builddir/test_core
```

## Run

```bash
./builddir/macropp --macros examples/ops.macro examples/sample.cpp
./builddir/macropp examples/inline_sample.cpp
./builddir/macropp --profile python_indent input.py
./builddir/macropp --config config.example.yaml
./builddir/macropp --tokens examples/sample.cpp
./builddir/macropp --dump-rules examples/inline_sample.cpp
```

## YAML configuration

Options can be loaded from YAML with `--config`:

```yaml
profile: custom
input: examples/sample.cpp
output: out.cpp
macros:
  - examples/ops.macro
keep_directives: false
allow_shadow: false
tokens: false
dump_rules: false
check: false
expand_blocks: false
expand_depth: 20
expand_fixpoint: false

lexers:
  custom:
    directive_prefix: "/@"
    raw_directives: false
    line_comment: "//"
    block_comment: ["/*", "*/"]
    string_delims: ["\"", "'"]
    operators: ["+", "-", "*", "*%", "-&", "(", ")", ";", ",", "=", "."]
    indent: false
    ident_re: "[A-Za-z_][A-Za-z0-9_]*"
    number_re: "[0-9]+"
```

```bash
./builddir/macropp --config config.example.yaml
```

See `config.example.yaml` for a complete example.

CLI values override config values. Macros from the config are combined with
`-m/--macros` given on the command line. Paths in the config are relative to
the current working directory. Built-in profiles are `c_like`, `raw_c_like`,
`python`, `python_indent`, and `json`; custom profiles come from the `lexers`
map. The `python` and `python_indent` profiles provide Python-like syntax
support. Set `indent: true` on a custom lexer to enable indentation tokens. Use
`ident_re` and `number_re` to override the default ASCII identifier and number
rules. YAML parsing uses [glaze](https://github.com/stephenberry/glaze) `9.1.0`.

## Template tags

Templates support conditionals and loops:

```text
{% if :x %}...{% else %}...{% endif %}
{% if not :x %}...{% endif %}
{% for x in :xs %}...{% endfor %}
{% for i, x in :xs %}...{% endfor %}
{% for a, b in zip(:a, :b) %}...{% endfor %}
```

Loop variables use `:name`. `zip(...)` iterates until the shortest list ends.
Escape a literal tag with `\{%`.

## Recursive block expansion

A `:block` capture is raw by default. Use `|expand` to rewrite macros inside it:

```c
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
//@wrap [stmt 0] "wrap" :body:block => wrapped :body|expand

wrap { 1 + 2; }
```

```text
wrapped { add(1, 2); }
```

Global switches:

```bash
./builddir/macropp --expand-blocks input.cpp
./builddir/macropp --expand-blocks --expand-depth 50 input.cpp
./builddir/macropp --expand-blocks --expand-fixpoint input.cpp
```

## Python++

`pythonpp/` is a small staged Python-to-C++ experiment. macropp translates
Python syntax into an IR-builder program; `pythonpp/codegen.cpp` collects
scopes and emits final C++; `pythonpp/runtime.hpp` provides Python values.
The current slice covers arithmetic including `**`, bitwise operators,
comparisons including `is`/`is not`/`in`/`not in`, augmented assignment,
`if`/`elif`/`else`, `while`, `for ... in range(...)`, general `for` iteration
over lists, tuples, dicts, sets, and strings, list/tuple/dict/set literals,
indexing, slices, slice assignment, set algebra, list/set/dict comprehensions, eager generator expressions,
generator functions with `yield` and `yield from`, functions, nested functions and closures,
`global`/`nonlocal`, classes with single and multiple inheritance and
`super()`, methods and attributes, a built-in exception hierarchy with custom
exception classes, bare `except:`, `raise ... from ...`, implicit
`__context__`/`__suppress_context__`, imports of the built-in
`math`/`sys`/`random`/`time`/`string`/`os` modules, user modules, and packages
with dotted imports, a broad builtin set, and `print`. Functions and methods
execute with runtime `py::Frame` scopes, so returned closures keep their captured
scope alive.
The Python++ front-end driver registers an `ir` filter that wraps bare
identifiers, numbers, and strings as IR nodes, so the macro layer does not need
a separate parser. The filter lives in `pythonpp/filter.cpp`; macropp core
stays language-agnostic.

Build and run the smoke test with:

```bash
meson compile -C builddir
./pythonpp/pythonpp pythonpp/test.py
```

See [`pythonpp/README.md`](../pythonpp/README.md) for the supported slice and
its limitations.

## Known limitations

- Built-in profiles are `c_like`, `raw_c_like`, `python`, `python_indent`, and
  `json`, plus custom YAML `lexers`. Use `--list-profiles` to inspect them.
- Inside a `profile=` block, directive lines use the switched profile's prefix,
  so a `python_indent` block is closed with `#@}`.
- Custom lexer profiles are configured through YAML rather than a dedicated
  profile file format.

## Style

Top-level names (classes, enums, free functions) use PascalCase. Members,
methods, nested types, and local identifiers use camelCase.

Formatting is configured in `c++format.yaml` with a 128-column limit and
2-space indentation. From the repository root:

```bash
c++format --config c++format.yaml -i include src
c++format --config c++format.yaml --check include src
```

The test sources are excluded from `c++format` because its parser does not
understand doctest's `TEST_CASE` macros.
