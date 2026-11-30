# macropp

A small, language-agnostic macro processor that rewrites token patterns with
templates, using Pratt-style precedence.

[![C++](https://img.shields.io/badge/C%2B%2B-23-blue)](https://isocpp.org/)
[![CI](https://github.com/jwezel/macropp/actions/workflows/ci.yml/badge.svg)](https://github.com/jwezel/macropp/actions/workflows/ci.yml)
[![License](https://img.shields.io/badge/license-GPL--2.0-blue)](https://www.gnu.org/licenses/old-licenses/gpl-2.0.html)
[![Status](https://img.shields.io/badge/status-prototype-orange)](#known-issues-and-limitations)

## Table of contents

* [Introduction](#introduction)
* [Installation](#installation)
* [Quick start](#quick-start)
* [Usage](#usage)
* [Known issues and limitations](#known-issues-and-limitations)
* [Getting help](#getting-help)
* [Contributing](#contributing)
* [License](#license)
* [Acknowledgments](#acknowledgments)

## Introduction

Many software projects need to rewrite source text: turning an operator into a
function call, attaching behaviour to a keyword, generating boilerplate, or
adapting one notation to another. Plain text replacement is usually too blunt,
while writing a parser for every target language is a large amount of work.

macropp sits between those extremes. It splits text into tokens (names,
numbers, strings, operators, and punctuation), matches sequences of tokens, and
replaces each match with a template. It does not need to understand the grammar
of the surrounding language, so the same rules can work with C-like code,
Python-like code, JSON, or a notation of your own.

macropp is implemented in C++23 at the repository root. The
[user manual](docs/user-manual.md) is the full reference; this README is the
short version.

## Installation

### Prerequisites

You need a C++23 compiler, Meson, Ninja, and Conan 2. Conan fetches the `clipp`
and `glaze` dependencies automatically.

### Build and test

From the repository root:

```sh
conan install . --output-folder=build --build=missing
meson setup builddir --native-file build/conan_meson_native.ini
meson compile -C builddir
meson test -C builddir --print-errorlogs
```

The executable is `builddir/macropp`.

## Quick start

No configuration is required. The repository includes a small macro library and
an input that uses it. From the repository root:

```sh
./builddir/macropp --macros examples/ops.macro examples/sample.cpp
```

The library defines arithmetic operators as macros. For example, this rule:

```c
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
```

rewrites `int x = 1 + 41;` as `int x = add(1, 41);`.

The second example defines its rules in the same file:

```sh
./builddir/macropp examples/inline_sample.cpp
```

For a one-line experiment, pipe text into the executable:

```sh
printf '//@add [infixl add] :a "+" :b:mul => add(:a, :b)\n1 + 2\n' \
  | ./builddir/macropp
```

The output is `add(1, 2)`.

## Usage

macropp reads directives, which define macros or control the processor, and
rewrites the remaining code. The [user manual](docs/user-manual.md) explains the
whole language; the sections below introduce the main ideas.

### Basic operation

A definition has the form:

```text
name [fixity level] pattern => template
```

For example:

```c
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
```

The `//@` prefix marks a directive in the default C-like profile. Python-like
profiles use `#@`, and raw profiles use `%%@`. Definitions take effect at the
point where they appear and last until the current scope closes.

Definitions may span several directive lines and may be grouped in blocks:

```c
//@{
//@ levels atom > postfix > unary > mul > add > mixfix > cmp > assign
//@ add [infixl add] :a "+" :b:mul => add(:a, :b)
//@ mul [infixl mul] :a "*" :b:unary => mul(:a, :b)
//@}
```

Blocks are local by default. Add `export` to the opening line to keep their
rules after the block closes. The opening line also accepts `files=GLOB` to
restrict rules to matching files and `profile=NAME` to switch lexer profiles
inside the block.

A **capture** is a named slot in a pattern:

```text
:a              an expression at the default precedence
:b:mul          an expression at the `mul` level or tighter
:s:string       one string token
:args:list      a comma-separated expression list
:body:block     a braced, indented, or bracketed block
:xs...(",")     zero or more, separated by commas
:x?             zero or one
```

The available fixities are:

| Fixity | Shape |
|---|---|
| `prefix` | trigger first, then captures |
| `stmt` | prefix-like, at statement precedence |
| `postfix` | one leading capture, then trigger |
| `infixl` | left-associative infix |
| `infixr` | right-associative infix |
| `infixn` | non-associative infix |
| `mixfix` | infix with extra literal parts |

Precedence levels are declared from tightest to loosest. A rule's header level
controls how it binds; a capture's level controls what may appear inside it:

```text
levels atom > postfix > unary > mul > add > mixfix > cmp > assign
```

Templates substitute captures and may apply filters:

```text
add(:a, :b)
:expr|paren
:args|join(", ")
```

The filters are `paren`, `norm`, `trim`, `join("...")`, and `expand`.
Conditionals and loops are also available:

```text
{% if :x %}...{% else %}...{% endif %}
{% for x in :xs %}...{% endfor %}
{% for a, b in zip(:a, :b) %}...{% endfor %}
```

The built-in lexer profiles are `c_like`, `raw_c_like`, `python`,
`python_indent`, and `json`. The names `python` and `python_indent` refer to
Python-like syntax support, not to a separate implementation. Custom profiles
are written in YAML under the `lexers:` map. Setting `indent = true` enables
indentation tokens, which let `:block` capture an indented suite.

Useful commands:

```sh
./builddir/macropp --help
./builddir/macropp --tokens examples/sample.cpp
./builddir/macropp --dump-rules --macros examples/ops.macro examples/sample.cpp
./builddir/macropp --check examples/sample.cpp
./builddir/macropp --list-profiles
```

`--tokens` shows how the lexer split the input, which is the quickest way to
diagnose a pattern that does not match. `--dump-rules` lists the loaded rules,
and `--check` parses without writing output.

### More options

The [user manual](docs/user-manual.md) covers capture constraints, repetition
backtracking, rule variants, precedence details, template tags, indentation
mode, scopes, file filtering, and the complete command-line reference. It also
includes worked examples and an alphabetical glossary.

The [`examples/`](examples) directory contains runnable macro libraries and
inputs.

All options can be read from a YAML file:

```yaml
profile: custom
input: examples/sample.cpp
output: out.cpp
macros:
  - examples/ops.macro
expand_blocks: false
expand_depth: 20

lexers:
  custom:
    directive_prefix: "/@"
    line_comment: "//"
    block_comment: ["/*", "*/"]
    string_delims: ["\"", "'"]
    operators: ["+", "-", "*", "*%", "-&", "(", ")", ";", ",", "=", "."]
```

From the repository root:

```sh
./builddir/macropp --config config.example.yaml
```

Command-line values override the file, and macros listed in the file are
combined with `-m/--macros`. See `config.example.yaml` and the
[implementation notes](docs/implementation.md) for more.

Recursive block expansion is controlled by `|expand`, `--expand-blocks`,
`--expand-depth`, and `--expand-fixpoint`.

### Python++

The repository also contains a small staged Python-to-C++ experiment called
Python++ under [`pythonpp/`](pythonpp). It uses macropp as its front end and
compiles Python syntax into an emitter that writes final C++ backed by a Python
value runtime. See [`pythonpp/README.md`](pythonpp/README.md) for the current
slice and its limitations.

## Known issues and limitations

macropp is a prototype, not a complete parser for every language.

* A `:block` capture is raw by default. Macros inside it are not rewritten
  unless the template uses `|expand` or the session enables `--expand-blocks`.
* Repetitions backtrack so a following capture can match, but a trailing
  separator is rejected before a closing literal.
* Inside a `profile=` block, directive lines use the switched profile's prefix,
  so a `python_indent` block is closed with `#@}`.
* Custom lexer profiles are currently configured through YAML rather than a
  dedicated profile file format.
* Output is splice-based: text outside macro matches is preserved exactly.

## Getting help

Start with the [user manual](docs/user-manual.md) and the
[`examples/`](examples) directory. If you still need help, open an issue in the
project's issue tracker and include the command you ran, a reduced input, the
macro definitions involved, the output or error message, and your compiler and
platform.

## Contributing

Contributions are welcome. The implementation is at the repository root; the
public language reference is `docs/user-manual.md`.

Build and test:

```sh
conan install . --output-folder=build --build=missing
meson setup builddir --native-file build/conan_meson_native.ini
meson compile -C builddir
meson test -C builddir --print-errorlogs
```

Code is formatted with `c++format` using a 128-column limit and two-space
indentation:

```sh
c++format --config c++format.yaml -i include src
c++format --config c++format.yaml --check include src
```

Please add a test for any behaviour you change. Tests use
[doctest](https://github.com/doctest/doctest) and live in `tests/`.
Documentation changes are welcome too; the manual is `docs/user-manual.md`.

## License

macropp is distributed under the GNU General Public License, version 2
(GPL-2.0-only). Copyright (c) macropp contributors.

See [LICENSE](LICENSE) for the full license text.

## Acknowledgments

The structure of this README follows
[READMINE](https://github.com/mhucka/readmine), a suggested README template by
Michael Hucka. READMINE is distributed under CC0 and is intended to be copied
and adapted.

macropp uses [clipp](https://github.com/muellan/clipp) for command-line parsing
and [glaze](https://github.com/stephenberry/glaze) for YAML configuration, and
is built with Meson, Ninja, and Conan.
