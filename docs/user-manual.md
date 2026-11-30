# macropp User Manual

A complete, beginner-friendly guide to the macropp macro processor.

This manual explains every feature of macropp. It is written for people who
have never studied programming-language theory and who may not know terms such
as "token", "precedence", or "template". Every technical word is explained in
plain language the first time it appears, and all of them are collected again
in the [Glossary](#glossary) at the end.

You do not need to read this manual from start to finish. If you are new to
macros, read [Part 1](#1-what-macropp-does) and
[Part 2](#2-installing-and-running) first, then follow the worked examples in
[Part 13](#13-worked-examples). If you already understand the idea, the
[Quick Reference](#15-quick-reference) near the end is a condensed summary.

---

## Table of contents

1. [What macropp does](#1-what-macropp-does)
2. [Installing and running](#2-installing-and-running)
3. [The shape of a macro definition](#3-the-shape-of-a-macro-definition)
4. [Directives](#4-directives)
5. [Patterns](#5-patterns)
6. [Fixity and precedence](#6-fixity-and-precedence)
7. [Templates](#7-templates)
8. [Blocks and recursive expansion](#8-blocks-and-recursive-expansion)
9. [Lexer profiles](#9-lexer-profiles)
10. [Scopes, visibility, and shadowing](#10-scopes-visibility-and-shadowing)
11. [Command-line reference](#11-command-line-reference)
12. [Errors and troubleshooting](#12-errors-and-troubleshooting)
13. [Worked examples](#13-worked-examples)
14. [Implementation notes](#14-implementation-notes)
15. [Quick reference](#15-quick-reference)
16. [Glossary](#glossary)

---

## 1. What macropp does

### 1.1 The one-sentence description

macropp reads a text file, finds places that match patterns you have described,
and replaces those places with text produced from templates you have written.

A **macro**, in this manual, is a named rule with two halves: a pattern that
says what to look for, and a template that says what to write instead.

If you have ever used the "find and replace" feature of a text editor, you
already know the basic idea. macropp is a far more precise version of it. A
normal text editor matches exact letters. macropp matches **structures**: a
symbol sitting between two pieces of code, a word followed by a name and a group
of lines, or a comma-separated list of anything.

### 1.2 A before-and-after example

Suppose you want every addition in a C-like file to be rewritten as a function
call. You write one rule:

```c
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
```

Then this input:

```c
int x = 1 + 41;
```

becomes this output:

```c
int x = add(1, 41);
```

Reading the rule from left to right, in ordinary words:

- `//@add` introduces a rule named `add`.
- `[infixl add]` says that `add` behaves like an operator written *between* two
  things (an "infix" operator) and that its tightness is the level called
  `add`.
- `:a "+" :b:mul` is the **pattern**: "remember something as `a`, then require
  a literal plus sign, then remember something as `b` that binds at least as
  tightly as multiplication".
- `=>` separates "what to find" from "what to produce". It is not a comparison;
  it simply means "replace the matched text with the following template".
- `add(:a, :b)` is the **template**: "write the word `add`, then an opening
  parenthesis, then the text remembered as `a`, then a comma and a space, then
  the text remembered as `b`, then a closing parenthesis".

The pieces that start with a colon, such as `:a` and `:b`, are called
**captures**. A capture is a named slot that remembers whatever text matched
there. In the example above, `:a` remembered `1` and `:b` remembered `41`.

### 1.3 Why "language-agnostic"

macropp does not contain a C parser, a Python parser, or a Java parser. A
**parser** is the part of a language tool that works out how the pieces of a
program fit together; a C parser knows C's rules, and a Python parser knows
Python's rules. macropp does not know what a "class" or a "function" is. It only
knows how to split text into **tokens** (small chunks such as names, numbers,
and punctuation) and how to match sequences of those tokens.

Because of this, the same idea works in many languages. You can define `add`
for C-like code, `def` for Python-like code, or a completely made-up notation
for a configuration file. The part that decides how text becomes tokens is
called a **lexer profile**, and it is configurable. This manual explains the
built-in profiles and how to add your own.

### 1.4 Implementation

macropp is implemented in C++23 at the repository root. It is built with
Meson, Conan, and Ninja, and uses clipp for the command line and glaze for
YAML configuration. This manual describes that implementation.
[Part 14](#14-implementation-notes) collects notes about its behaviour and its
configuration.

### 1.5 How the pieces fit together

It helps to have a mental picture of the journey from input text to output
text. macropp performs these steps:

1. **Scan for directives.** A directive is a special line, usually beginning
   with `//@` or `#@`, that tells macropp to define a rule, start a group of
   rules, set precedence levels, and so on. Directive lines are removed from the
   text that will be rewritten (by default they are replaced with spaces so
   that line numbers stay the same).
2. **Split the remaining code into tokens.** A token is the smallest unit the
   matcher cares about: a name, a number, a string, an operator, or a single
   punctuation character. The part that does this splitting is called a
   **lexer** or **tokenizer**. Whitespace and comments are skipped. The rules
   for deciding what a token is come from a **lexer profile**.
3. **Match patterns and work out the structure.** Starting at every token,
   macropp tries to match the patterns of the currently visible rules. When a
   pattern matches, it records the captured pieces and notes how they are
   grouped.
4. **Render templates.** For each match, macropp evaluates the template,
   substituting captures and processing template tags and filters.
5. **Splice the results back into the text.** Everything that did not match is
   copied through unchanged. This is why macropp is described as a
   **splice-based** rewriter: it edits the original text in place instead of
   printing a newly generated file.

The next chapters explain each of these steps in the order in which you are
likely to meet them.

---

## 2. Installing and running

### 2.1 Prerequisites

macropp is implemented in C++23. Building it requires:

- a C++23 compiler;
- Meson and Ninja;
- Conan 2.

Conan fetches the `clipp` and `glaze` libraries automatically.

### 2.2 Build and test

From the repository root:

```bash
conan install . --output-folder=build --build=missing
meson setup builddir --native-file build/conan_meson_native.ini
meson compile -C builddir
meson test -C builddir --print-errorlogs
```

The executable is `builddir/macropp`. The examples in this manual assume you
are at the repository root.

### 2.3 Your first run

The repository contains two example inputs:

- `examples/inline_sample.cpp` defines its macros inside the same file, at the
  top.
- `examples/sample.cpp` expects the macros from `examples/ops.macro`.

Try both:

```bash
./builddir/macropp examples/inline_sample.cpp
./builddir/macropp --macros examples/ops.macro examples/sample.cpp
```

You should see arithmetic operators rewritten as calls, and a made-up
three-part operator called `wrogglify` replaced as well.

### 2.4 Reading from standard input

If no input path is given, macropp reads standard input. This is convenient for
small experiments:

```bash
printf '//@add [infixl add] :a "+" :b:mul => add(:a, :b)\n1 + 2\n' | ./builddir/macropp
```

### 2.5 Writing to a file

Use `--output` (or `-o`) to write the result to a file instead of printing it:

```bash
./builddir/macropp --macros examples/ops.macro \
  --output rewritten.cpp examples/sample.cpp
```

### 2.6 Conventions used in this manual

- Examples marked `c` use the default C-like profile and `//@` directives.
- Examples marked `python` use the Python-like lexer profile and `#@`
  directives.
- A block labelled "output" shows what macropp produces. Directive lines are
  usually blanked, so you may see lines containing only spaces; the examples
  often show only the meaningful lines to keep them readable.
- Three dots `...` in prose mean "and so on". Inside code, `...` has a specific
  meaning: it is the repetition operator, explained in
  [Section 5.5](#55-optional-and-repeated-captures).
- Angle brackets such as `<file>` stand for a value you provide. They are not
  typed literally.

---

## 3. The shape of a macro definition

### 3.1 The anatomy of a definition

Every definition has the same overall shape:

```text
name [fixity level] pattern => template
```

For example:

```text
add [infixl add] :a "+" :b:mul => add(:a, :b)
```

The four parts are:

1. **The name.** A label for the rule. It is used in error messages and when
   inspecting the loaded rules. It must start with a letter or an underscore and
   may contain letters, digits, and underscores.
2. **The optional header in square brackets.** It can contain a **fixity** (the
   position of the rule's **trigger**, the token it looks for, relative to the
   things it consumes), a **precedence level** (how tightly it binds), or both.
   Both are optional. If you omit the brackets entirely, macropp guesses a
   sensible fixity and uses level `0`.
3. **The pattern.** The description of what to find. It is everything between
   the header and the arrow.
4. **The arrow and the template.** The arrow is the two characters `=>`. The
   template is everything after it: the text to produce.

The **trigger** is the literal token, or set of literal tokens, that a rule
looks for. In the `add` example, the trigger is `+`. In a rule that begins with
the word `return`, the trigger is `return`.

In plain words: "When you see this pattern, replace it with this template."

### 3.2 Names

A macro name must match this shape:

```text
[a-zA-Z_][a-zA-Z0-9_]*
```

That means:

- The first character must be an ASCII letter (`a` to `z` or `A` to `Z`) or an
  underscore (`_`).
- Every following character may also be an ASCII digit (`0` to `9`).
- Spaces, hyphens, dots, and non-English letters are not allowed.

The name does not appear in the output unless your template writes it. It is
mostly a label for humans and for error messages. Two different rules may use
the same trigger tokens, for example one for `+` and one for `*`; their names
are what distinguish them when you list rules.

### 3.3 The arrow

The arrow is an unquoted `=>`. macropp looks for the first `=>` that is not
inside a quoted literal. This means you can match a literal arrow if you quote
it:

```text
//@arrow [infixl add] :a "=>" :b:mul => arrow(:a, :b)
```

In that definition, the first `=>` inside double quotes is part of the pattern,
and the second, unquoted one separates the pattern from the template. If you
write a definition with no unquoted `=>`, macropp reports
`macro definition is missing '=>'`.

### 3.4 Omitting the square-bracket header

You may write a definition without any header:

```text
//@add :a "+" :b:mul => add(:a, :b)
```

macropp then guesses the fixity:

- If the pattern begins with a literal token (exact text to match), the rule is
  treated as **prefix** (the trigger comes first).
- Otherwise, if there are captures after the first literal, the rule is treated
  as **infixl** (left-associative infix).
- Otherwise it is treated as **postfix**.

Guessing is convenient for tiny experiments, but for anything you intend to
keep, write the fixity explicitly. It makes your intention clear and avoids
surprises. [Part 6](#6-fixity-and-precedence) explains every fixity.

You may provide only a fixity:

```text
//@neg [prefix] "-" :x:unary => neg(:x)
```

Or only a level:

```text
//@add [add] :a "+" :b:mul => add(:a, :b)
```

Or both:

```text
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
```

The header accepts at most two words. The first is either a fixity or a level.
If it is a fixity, the second word, when present, is the level. If the first
word is not a recognized fixity, it is treated as the level and there may be no
second word.

### 3.5 Whitespace in definitions

Spaces and tabs between the parts of a definition are not significant. These
two definitions mean the same thing:

```text
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
//@add    [infixl   add]    :a   "+"   :b:mul   =>   add(:a, :b)
```

Whitespace *inside a template* is significant, because it becomes part of the
output. Whitespace inside a quoted pattern literal is also part of that literal,
although a literal must still correspond to a single token (see
[Section 5.1](#51-literals)).

### 3.6 Multi-line definitions

A definition may be split across several directive lines. macropp keeps
collecting lines until it sees an unquoted `=>`:

```c
//@add [infixl add]
//@  :a "+" :b:mul
//@  => add(:a, :b)
```

All the pieces are joined with a single space before parsing, so the position
of the line breaks does not matter. A blank directive line or a comment line in
the middle of an unfinished definition is simply skipped. A non-directive
(normal code) line ends the definition, and macropp reports the missing `=>`.

This feature is useful for long patterns, but you can always keep a definition
on one line if you prefer.

---

## 4. Directives

### 4.1 What a directive is

A **directive** is a line that instructs macropp rather than being rewritten.
In the default C-like profile, a directive line begins with `//@` after optional
leading whitespace. In a Python profile it begins with `#@`. In a raw profile it
begins with `%%@`.

Directives are recognized only when the prefix is the first non-whitespace text
on the line, and only when the line is not inside a string or a block comment.
This state-aware behaviour prevents a `//@` that happens to appear inside a
quoted string from being mistaken for a definition.

### 4.2 One-line definitions

The most common directive is a one-line rule definition:

```c
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
```

A definition takes effect from that point onward and lasts to the end of the
current **scope**. A scope is a region of the file in which a definition is
visible. The outermost scope covers the whole file. A block (explained next)
creates a smaller scope inside it. This "takes effect from here" behaviour is
sometimes called **just-in-time** or **JIT** definition. The term means only
that macropp does not look ahead: text above the definition is processed
without it.

For example:

```c
1 + 2
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
3 + 4
```

produces:

```text
1 + 2
add(3, 4)
```

The first line is left alone because the rule did not exist yet.

### 4.3 Multi-line definitions

As explained in [Section 3.6](#36-multi-line-definitions), macropp accumulates
directive lines until it finds an unquoted `=>`. Every line of a multi-line
definition must carry the directive prefix (in a non-raw profile), because each
line is scanned on its own.

### 4.4 Directive blocks

Definitions can be grouped in a block:

```c
//@{
//@ levels atom > postfix > unary > mul > add > mixfix > cmp > assign
//@ add [infixl add] :a "+" :b:mul => add(:a, :b)
//@ wrogglify [infixl mixfix] :a "*%" :b:add "-&" :c:atom => wrogglify(:a, :b, :c)
//@}
```

The opening line is the directive prefix followed by `{`. The closing line is
the directive prefix followed by `}`. Everything between them belongs to the
block. In the usual (non-raw) profiles, every line inside still needs the
prefix.

A block creates a new scope. Definitions inside it are **block-local**: they
are visible inside the block and in nested blocks, but not after the block
closes. This is useful for grouping related definitions, for switching lexer
profiles temporarily, and for exporting a prepared set of rules with `export`.

Blocks may be nested. Each nested block gets its own scope.

### 4.5 `export`: making block definitions survive

A block-local definition disappears when the block closes. If you want its
definitions to remain visible afterwards, add the word `export` to the opening
line:

```c
//@{ export
//@mul [infixl mul] :a "*" :b:unary => mul(:a, :b)
//@}
1 * 2
```

The output is:

```text
mul(1, 2)
```

Without `export`, `1 * 2` would be left unchanged because `mul` would no longer
be visible.

`export` is a **metadata** word. Metadata is extra information written on the
opening line of a block. A bare word such as `export` means "true". You can also
write `export=true` explicitly.

Exported definitions are copied into the enclosing scope. If a definition with
the same name already exists there, the exported one replaces it. This is
intentional: an explicit export is a deliberate override.

### 4.6 `files=`: restricting a block to certain input files

The opening line may contain a `files=` entry. Its value is a **glob**, which is
a wildcard pattern such as `*.cpp` or `test_*.py`. When macropp processes a file,
rules carrying a `files=` pattern are used only if the file path (or just the
file name) matches the glob.

```c
//@{ files=*.cpp export
//@ add [infixl add] :a "+" :b:mul => add(:a, :b)
//@}
```

If this block is loaded from a macro library, the `add` rule will be active for
`sample.cpp` but not for `sample.py`.

The match is case-sensitive on case-sensitive systems. The pattern is compared
both with the full path and with the base name, so `*.cpp` works whether you
pass a short or a long path.

`files=` is metadata on the block, and it applies to every rule defined inside
that block. It is most useful together with `export`, because otherwise the
rules disappear at the end of the block anyway.

### 4.7 `profile=`: switching the lexer inside a block

The opening line may contain `profile=NAME`. Inside the block, code is split
into tokens using that lexer profile instead of the surrounding one. The block
also uses that profile's directive prefix.

```c
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
//@{ profile=python_indent
#@def [prefix] "def" :name:ident "(" ")" ":" :body:block => def :name():\n:body|expand
def foo():
    1 + 2
#@}
1 + 2
```

Two important details:

- Because the block switched to the Python profile, the closing directive is
  `#@}`, not `//@}`. In general, the opening line uses the *outer* profile's
  prefix, and every following line inside the block uses the *inner* profile's
  prefix.
- Rules defined in the outer scope remain visible inside the block, so the
  `add` rule still applies to `1 + 2` inside the Python block.

If the profile name is not known, macropp reports
`unknown lexer profile '...' in block`.

[Part 9](#9-lexer-profiles) describes profiles in detail.

### 4.8 `levels`: choosing precedence names

Precedence is the idea that some operators bind more tightly than others:
multiplication before addition, for example. macropp lets you name the
precedence levels you want and then refer to those names in rule headers and
captures.

A `levels` directive declares the entire ladder, from tightest to loosest:

```text
levels atom > postfix > unary > mul > add > mixfix > cmp > assign
```

The order is most important first. `atom` is the tightest and `assign` the
loosest in this example.

If you omit the `>` signs, you may separate names with spaces or commas:

```text
levels atom postfix unary mul add mixfix cmp assign
levels atom, postfix, unary, mul, add, mixfix, cmp, assign
```

Level declarations are **global to the session**: they are not confined to the
block in which they appear. A rule remembers the numeric tightness it was
compiled with, so it is best to declare levels once near the top of a file,
before any rules that use them.

If no `levels` directive appears, macropp uses this default ladder:

```text
atom > postfix > unary > mul > add > mixfix > cmp > assign
```

[Part 6](#6-fixity-and-precedence) explains how levels are used.

### 4.9 Directive lines and blanking

By default, a directive line is replaced by spaces in the output, with the
line break preserved. This keeps the output aligned with the input: line
numbers and column positions of surrounding code do not shift.

For example:

```c
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
int x = 1 + 41;
```

produces:

```text
                                                          
int x = add(1, 41);
```

The first line is all spaces. If you would rather keep the directive text in
the output (for debugging, or because you are writing a literate document), use
`--keep-directives`. Then the directive lines are copied through unchanged.

### 4.10 Raw directives

Some profiles are **raw** profiles. In a raw profile, a block opened with
`%%@{` does not require the prefix on every line inside. Every line is treated
as directive content until the matching `%%@}`. This is convenient for macro
libraries that are mostly definitions.

```text
%%@{
add [infixl add] :a "+" :b:mul => add(:a, :b)
mul [infixl mul] :a "*" :b:unary => mul(:a, :b)
%%@}
```

Blank lines and lines beginning with `#` or `//` are ignored inside a raw block.
Raw blocks may be nested. The built-in `raw_c_like` and `json` profiles use raw
directives with the `%%@` prefix.

A raw block is for definitions, not for normal code. Every non-comment line
inside it is read as a definition (or a `levels` line), so you cannot put
arbitrary source code there.

### 4.11 Where directives may appear

A directive may appear:

- at the very beginning of a line, after optional spaces or tabs;
- outside strings and block comments;
- in a non-raw profile, on every line of a multi-line definition;
- in a raw block, with or without the prefix, on any line.

A line that merely *contains* `//@` in the middle is not a directive. This is
why the prefix is designed to look like a comment: it is unobtrusive in the
original language, and macropp removes it before the code is used.

### 4.12 Directive summary

| Directive form | Meaning |
|---|---|
| `//@name [fixity level] pattern => template` | Define one rule. |
| `//@{` ... `//@}` | Open and close a block scope. |
| `//@{ export` ... `//@}` | Export the block's rules to the enclosing scope. |
| `//@{ files=GLOB export` ... `//@}` | Export rules only for matching input files. |
| `//@{ profile=NAME` ... `#@}` | Use a different lexer profile inside the block. |
| `//@levels a > b > c` | Declare precedence levels, tightest first. |

The exact prefix (`//@`, `#@`, `%%@`, or a custom one) depends on the lexer
profile.

---

## 5. Patterns

The pattern is the "find" half of a rule. It is a sequence of items that must
appear one after another in the token stream. This part of the manual explains
each kind of item and how they combine.

### 5.1 Literals

A **literal** is exact token text that must appear in the input. In the pattern
below, `+` is a literal:

```text
:a "+" :b:mul
```

Literals must be quoted when they contain characters that have a special
meaning in patterns. It is always safe to quote a literal, so when in doubt,
quote it. The examples in this manual often quote operators such as `"+"`
precisely because it is clearer.

Every literal must correspond to exactly **one token** in the active lexer
profile. This is checked when the rule is defined. For example, in the default
C-like profile, `"@@"` lexes as two separate `@` punctuation tokens, so it is
rejected with:

```text
pattern literal '@@' is not a single token in profile 'c_like'
```

If `@@` were a registered multi-character operator in your profile, the same
literal would be accepted. This is why custom profiles list their operators:
doing so lets rules use those operators as single literals.

### 5.2 Quoting and escaping pattern text

A quoted literal uses single or double quotes:

```text
"+"   '+'   "=>"   "::"   "my name"
```

Inside a quoted literal, a backslash escapes the next character. The sequences
`\n`, `\t`, and `\r` produce a newline, a tab, and a carriage return. Any other
backslash sequence produces the following character itself, so `\"` produces a
double quote and `\\` produces a backslash.

Quote a literal when it is one of these:

- an operator that is also a repetition marker: `*`, `+`, `?`, or `...`;
- text containing `:`, `|`, `(`, `)`, or `=>`;
- text containing whitespace;
- any text you are unsure about.

The repetition markers are the most common source of confusion. A capture
followed immediately by `*` is a repetition, not an operator match:

```text
:xs*          repeat the capture xs zero or more times
:x "*"        match a literal asterisk after the capture x
```

Likewise, `("foo") "+"` matches a literal plus after a group, while
`("foo")+` repeats the group.

A quoted `|` is a literal pipe, so you can match a pipe without triggering
alternation:

```text
//@or [infixl add] :a "|" :b:mul => or(:a, :b)
```

A quoted `=>` is a literal arrow, so a pattern may contain an arrow without
ending the definition early.

### 5.3 Captures

A **capture** is a named slot that remembers whatever matched there. It begins
with a colon:

```text
:a
```

A capture with no constraint matches an **expression** at the rule's default
tightness. An expression is a piece of code that produces a value, such as
`1 + 2`, `x`, or `foo(3)`. What "default tightness" means is explained in
[Section 6.9](#69-how-captures-see-precedence), but the short version is: it
matches a reasonable piece of an expression, not the entire rest of the line.

Captures are how a rule refers to the text it found. In the template, `:a`
inserts the remembered text:

```text
//@wrap [prefix] "wrap" :x:expr => wrapped(:x)
wrap 1 + 2
```

produces:

```text
wrapped(1 + 2)
```

The same capture name may appear more than once in a pattern. In that case the
captures are **merged**: if the repeated occurrences each match something, the
template sees one list containing all of them in order. This is useful for
collecting items across repeated groups.

### 5.4 Capture constraints

A capture may carry a **constraint** after a second colon:

```text
:name:constraint
```

The constraint narrows what may match. There are several families.

#### 5.4.1 Token-kind constraints

These match exactly one token of a particular kind:

| Constraint | Matches |
|---|---|
| `:x:ident` | one identifier token, such as `foo` |
| `:x:number` | one number token, such as `42` or `3.14` |
| `:x:string` | one string token, including the quotes |
| `:x:punct` | one punctuation token that is not a registered operator |
| `:x:op` | one registered operator token |

Examples:

```text
//@name [prefix] "name" :n:ident => label(:n)
//@text [prefix] "text" :s:string => echo(:s)
```

Token-kind constraints are the most precise kind. They are often used for the
parts of a pattern that should not absorb an expression, such as a function
name or a string literal.

#### 5.4.2 `expr` and `any`: a full expression

```text
:e:expr
:e:any
```

Both mean "match as much expression as possible at this point". They are
effectively synonyms in the current implementations. They are useful at the end
of a pattern that describes a complete instruction, where you want the whole
rest of the expression:

```text
//@assign [infixr assign] :a:add "=" :b:expr => assign(:a, :b)
a = b = c
```

produces:

```text
assign(a, assign(b, c))
```

Because `:b` is `expr`, it is allowed to contain another `=`, which is how the
right-associative nesting arises.

#### 5.4.3 `list` and `exprlist`: a comma-separated list

```text
:args:list
:args:exprlist
```

These match zero or more expressions separated by commas. They are the natural
choice for argument lists:

```c
//@call [infixl postfix] :f:atom "(" :args:list ")" => :f(:args)
//@add [infixl add] :a "+" :b:mul => add(:a, :b)

foo(1 + 2, 3, 4)
foo()
```

produces:

```text
foo(add(1, 2), 3, 4)
foo()
```

A list capture binds a **list node**. By default, a list renders with `, `
between its entries. The `join` filter can choose a different separator
([Section 7.2](#72-filters)).

An empty list is allowed when the next token is one of the pattern's stopping
tokens, which is why `foo()` works above.

#### 5.4.4 `block`: a braced or indented block

```text
:body:block
```

This matches a self-contained block of code. In the C-like profile, that is
normally a balanced pair of braces:

```text
//@wrap [stmt 0] "wrap" :body:block => wrapped :body
wrap { 1 + 2; }
```

produces:

```text
wrapped { 1 + 2; }
```

The block capture is **raw** by default: it keeps the original text exactly,
including the braces, without rewriting the macros inside. To rewrite inside,
use the `expand` filter or a global expansion switch
([Part 8](#8-blocks-and-recursive-expansion)).

In an indentation-aware profile such as `python_indent`, `:block` also matches
an **indented suite**: the indented lines that follow a line where the
indentation increases. In Python-like code, this is usually a line ending in a
colon. For example:

```python
#@def [prefix] "def" :name:ident "(" ")" ":" :body:block => def :name():\n:body|expand
def foo():
    1 + 2
```

` :body:block` captures the indented `    1 + 2` line. `:block` also accepts a
parenthesised or bracketed group when one appears where a block is expected.

#### 5.4.5 Precedence-level constraints

```text
:b:mul
:b:add
:b:50
```

A level name such as `mul` means "match an expression whose operators bind at
least as tightly as the `mul` level". This is how a rule can let a looser
operator appear in one slot but not another.

A number is a direct **binding power** threshold. Binding power is a numeric
measure of how tightly something binds; it is explained in
[Section 6.6](#66-binding-power). `:b:50` means the same kind of restriction as
a level name, but expressed as a number instead of a name.

This is the key to making `+` stop before `*`, or making a middle capture accept
`+` while the final capture does not. It is explained fully in
[Section 6.9](#69-how-captures-see-precedence).

#### 5.4.6 No constraint

```text
:a
```

With no constraint, the capture uses the rule's default tightness. This is a
good default for simple rules. For advanced precedence control, add an explicit
level.

### 5.5 Optional and repeated captures

A capture or a group may be followed by a **quantifier**. A quantifier says how
many times the item may appear. The quantifier is written immediately after the
capture name or after the closing parenthesis of a group.

For a single capture:

| Form | Meaning |
|---|---|
| `:x?` | zero or one occurrence |
| `:x...` | zero or more occurrences |
| `:x*` | zero or more occurrences (same as `...` without a separator) |
| `:x+` | one or more occurrences |
| `:x...(",")` | zero or more, separated by a comma |
| `:x*(",")` | zero or more, separated by a comma |
| `:x+(",")` | one or more, separated by a comma |

The optional form `:x?` binds either the single matched value or "nothing". In a
template, substituting a missing optional capture produces an empty string, and
`{% if :x %}` can test whether it was present.

The repeated forms bind a **list**. By default, a list renders with `, `
between entries:

```text
//@many [prefix] "many" :xs... => list(:xs)
many a b c
```

produces:

```text
list(a, b, c)
```

Use `join` to change the separator:

```text
//@args [prefix] "args" :xs...(",") => list(:xs|join("; "))
args a, b, c
```

produces:

```text
list(a; b; c)
```

The separator must be written in parentheses immediately after the quantifier.
It is a literal token, so comma, semicolon, and pipe are all possible. A
separator is not allowed with `?`, because "zero or one separated by something"
has no useful meaning.

Minimum counts matter. `:x+` requires at least one item. If the input has none,
the rule simply does not match, and macropp tries other rules or leaves the
text alone. There is no error merely because a `+` capture found nothing; the
match just fails.

Group repetition uses the same quantifiers after the closing parenthesis:

```text
(:x:expr ";")+          one or more of "expression followed by semicolon"
(:x:expr)...(",")       zero or more, separated by a comma
(";" "x")*              zero or more of the literal sequence "; x"
(:e:expr)?              an optional expression
```

### 5.6 Groups

Parentheses group pattern items together:

```text
( :a:expr "+" :b:expr )
```

A group is useful for three purposes:

1. **Alternation.** A group can contain alternatives, as explained next.
2. **Repetition.** A group can be repeated with a quantifier.
3. **Clarity.** Parentheses make it clear which items belong together, even
   when no alternation or repetition is involved.

A group without a quantifier does not change what is matched; it is just a
container.

### 5.7 Alternation

The vertical bar `|` means "or". Inside a group, it separates alternatives.
Each alternative is called a **branch**.

```text
("+"|"-")
```

This matches either a plus or a minus. A group can contain more than two
alternatives:

```text
("if"|"while"|"for")
```

Alternation can also connect larger pattern branches. For example:

```text
//@op [infixl add] :a "+" :b:mul | :a "-" :b:mul => op(:a, :b)
```

Both branches share the same template. This definition matches both `a + b`
and `a - b`, producing `op(a, b)` in either case.

When an alternation changes the *shape* of the trigger, macropp splits the
definition into several **rule variants**. A variant is a separate compiled
rule that shares the same name and template. For example:

```text
//@form "(" :a:expr ")" | :f:atom "(" :args:list ")" => form(:a, :f, :args)
```

The first branch begins with `(`, and the second begins with a captured atom.
These cannot be combined into one trigger, so macropp creates two variants, one
for each branch. Captures that do not belong to the branch that matched render
as empty strings, which is why the template can mention all of them.

Variants are an advanced feature. Most rules use a single branch or a simple
literal alternation such as `("+"|"-")`.

### 5.8 Captures that should not match anything

In a template, a capture that was not bound (because it belonged to a different
alternation branch, or because an optional capture found nothing) renders as an
empty string. This is deliberate: it lets one template serve several branches.

Use `{% if :x %}` when you want to avoid awkward punctuation around an empty
capture:

```text
//@opt [prefix] "opt" :x:expr? => {% if :x %}yes(:x){% else %}none{% endif %}
```

### 5.9 Repeated groups with captures

A repeated group may contain captures. Each iteration records its own values,
and the values from all iterations are merged into lists by capture name:

```text
//@seq [prefix] "seq" (:x:expr ";")+ => seq(:x)
seq a; b;
```

produces:

```text
seq(a, b)
```

The same merging happens for a single capture written in several places:

```text
//@args [prefix] "args" "(" :xs:expr ("," :xs:expr)* ")" => list(:xs)
args(a, b, c)
```

produces:

```text
list(a, b, c)
```

### 5.10 Backtracking

**Backtracking** means that when a pattern has a choice, macropp can undo a
choice and try a smaller one. This matters for repetitions followed by another
capture.

Consider:

```text
//@split [prefix] "split" :xs... :last:expr => xs=[:xs] last=[:last]
split a b c
```

The first capture could greedily take all three words, but then `:last` would
have nothing. macropp therefore tries the longest repetition first, then a
shorter one, until the following capture can match. The result is:

```text
xs=[a, b] last=[c]
```

The same works with a separator:

```text
//@split [prefix] "split" :xs...(",") :last:expr => xs=[:xs] last=[:last]
split a, b, c
```

produces the same grouping: `xs=[a, b] last=[c]`.

There is one deliberate restriction: a trailing separator before a following
*literal* delimiter (a boundary symbol such as a closing parenthesis) is not
silently accepted. For example, `args(a, b,)` is rejected for a pattern like
`"args" "(" (:x:expr)...(",") ")"`, because macropp will not treat the final
comma as an empty extra item. This keeps malformed
input from being accepted by accident.

### 5.11 Stopping tokens

While matching a capture, macropp must know where the captured expression ends.
It uses two sources of information:

1. **The next literal in the pattern.** In `:a "+" :b:mul`, the literal `+`
   stops the parsing of `:a`; otherwise `:a` would try to consume the `+` too.
2. **Enclosing delimiters.** A delimiter is a symbol that marks a boundary,
   such as an opening or closing parenthesis. Inside parentheses or brackets,
   the closing delimiter is a stopping token for everything nested within.

This is why patterns are read left to right and why the next literal has a
strong influence on where a capture stops. If a capture seems to stop too early
or too late, inspect the nearest following literal.

### 5.12 Pattern recipes

Here are patterns for common shapes. They are written without the surrounding
`name [fixity]` and `=> template` so that you can focus on the pattern part.

| Goal | Pattern |
|---|---|
| Binary operator | `:a "+" :b:mul` |
| Unary prefix operator | `"-" :x:unary` |
| Postfix operator | `:x:ident "!"` |
| Function call | `:f:atom "(" :args:list ")"` |
| Keyword instruction | `"return" :e:expr? ";"` |
| Comma list | `:xs...(",")` |
| Semicolon-terminated sequence | `(:x:expr ";")+` |
| Two operators with a middle part | `:a "*%" :b:add "-&" :c:atom` |
| Optional suffix | `:x:expr?` |
| Keyword alternation | `("if"\|"while") :c:expr` |
| Block-capturing instruction | `"wrap" :body:block` |

---

## 6. Fixity and precedence

This part explains how macropp decides which operator to apply first when
several are present. It uses a few traditional words, so each is introduced
carefully.

### 6.1 The problem precedence solves

Consider:

```text
1 + 2 * 3
```

Should this mean `(1 + 2) * 3`, or `1 + (2 * 3)`? Almost every programming
language chooses the second, because multiplication is said to **bind more
tightly** than addition. The rule that decides this is called **precedence**.

Now consider:

```text
10 - 3 - 2
```

Should this mean `(10 - 3) - 2 = 5`, or `10 - (3 - 2) = 9`? Most languages choose
the first. The rule that decides the grouping of repeated operators of the same
tightness is called **associativity**.

macropp does not hard-code these choices. You describe them with a **fixity**,
a **precedence level**, and, where needed, **capture constraints**.

### 6.2 Operands, operators, and positions

An **operand** is a value that an operator works on. In `1 + 2`, the operands
are `1` and `2`.

An **operator** is the symbol that combines or changes operands. In `1 + 2`,
the operator is `+`.

Operators are classified by where they sit relative to their operands:

- A **prefix** operator comes before its operand: `-x`.
- An **infix** operator comes between two operands: `x + y`.
- A **postfix** operator comes after its operand: `x!`.

macropp extends these ideas slightly to describe whole macro shapes, not just
symbols.

### 6.3 The seven fixities

| Fixity | Shape | Example definition | Example use |
|---|---|---|---|
| `prefix` | trigger first, then captures | `[prefix unary] "-" :x:unary` | `-x` |
| `stmt` | like prefix, but at statement tightness | `[stmt 0] "return" :e:expr` | `return x` |
| `postfix` | one leading capture, then trigger | `[postfix postfix] :f:ident "!"` | `x!` |
| `infixl` | left capture, trigger, right captures | `[infixl add] :a "+" :b:mul` | `a + b` |
| `infixr` | same shape, groups to the right | `[infixr assign] :a "=" :b:expr` | `a = b = c` |
| `infixn` | same shape, chaining is an error | `[infixn cmp] :a:add "==" :b:add` | `a == b` |
| `mixfix` | infix with extra literal parts | `[infixl mixfix] :a "*%" :b:add "-&" :c:atom` | `a *% b -& c` |

The capture before the trigger is called the **leading capture**; it is the
expression on the left of the operator. Captures after the trigger are
**right-hand captures**.

A few notes:

- **`prefix`** rules must start with their trigger. They are matched when the
  parser is looking for the beginning of an expression.
- **`stmt`** is a prefix rule intended for statement keywords. A **statement**
  is a complete instruction, such as `return x;`, rather than a value. The
  right-hand captures of a `stmt` rule are parsed as complete expressions
  (tightness zero), so `return 1 + 2` captures the whole addition. The rule's
  own precedence defaults to zero, so it behaves like a statement rather than a
  tight expression.
- **`postfix`** rules must have exactly one leading capture and no captures
  after the trigger. `x!` is postfix; `x! y` is not.
- **`infixl`, `infixr`, and `infixn`** all have exactly one leading capture,
  the trigger, and at least one capture after the trigger. They differ in
  associativity.
- **`mixfix`** behaves like an infix rule whose pattern has extra literal
  tokens (and possibly extra captures) after the first right-hand capture. It is
  the most expressive infix form.

### 6.4 Automatic fixity inference

If you omit the fixity, macropp infers it:

- trigger at the start of the pattern → `prefix`;
- trigger not at the start, and at least one capture after it → `infixl`;
- trigger not at the start, and no captures after it → `postfix`.

This is a convenience, not a recommendation. Explicit fixities document your
intent and produce clearer error messages.

### 6.5 Precedence levels

A level is a name for a position in a ladder. You declare the ladder with a
`levels` directive, from tightest to loosest:

```text
levels atom > postfix > unary > mul > add > mixfix > cmp > assign
```

In this ladder:

- `atom` is the tightest. Single tokens and parenthesised groups are treated as
  atoms.
- `mul` is tighter than `add`.
- `assign` is the loosest.

A rule header names the level at which the rule itself sits:

```text
//@mul [infixl mul] :a "*" :b:unary => mul(:a, :b)
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
```

Because `mul` is tighter than `add`, the parser groups `1 + 2 * 3` as
`add(1, mul(2, 3))`.

If you declare no levels at all, the default ladder above is used.

### 6.6 Binding power

Internally, each level is converted to a number called a **binding power**. A
larger number means "binds more tightly". With eight levels, the default
binding powers are:

| Level | Binding power |
|---|---|
| `atom` | 80 |
| `postfix` | 70 |
| `unary` | 60 |
| `mul` | 50 |
| `add` | 40 |
| `mixfix` | 30 |
| `cmp` | 20 |
| `assign` | 10 |

The exact numbers are not important. What matters is their order. The formula
for a ladder of `n` levels is `(n - index) * 10`, counting from zero at the
tightest end. The special name `atom` also maps to a very high value when it is
not explicitly listed.

You may write a number in place of a level name:

```text
//@add [infixl 50] :a "+" :b:mul => add(:a, :b)
```

This is occasionally useful when you want a one-off tightness without naming a
level. Named levels are usually clearer.

### 6.7 Associativity

Associativity decides how repeated operators of the same tightness group.

**Left-associative** operators group from the left:

```text
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
a + b + c
```

produces:

```text
add(add(a, b), c)
```

**Right-associative** operators group from the right:

```c
//@levels atom > postfix > unary > pow > mul > add > mixfix > cmp > assign
//@pow [infixr pow] :a "^" :b => pow(:a, :b)

a ^ b ^ c
```

produces:

```text
pow(a, pow(b, c))
```

**Non-associative** operators refuse to chain without parentheses:

```text
//@eq [infixn cmp] :a:add "==" :b:add => eq(:a, :b)
a == b == c
```

macropp reports:

```text
non-associative operator 'eq' cannot be chained
```

Use parentheses if you really mean `(a == b) == c` or `a == (b == c)`. With
parentheses, the grouping is explicit and the non-associativity check does not
fire.

### 6.8 Mixfix rules

A **mixfix** rule is an infix rule with more than one literal piece. The name
`wrogglify` below is a made-up three-part operator:

```c
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
//@wrogglify [infixl mixfix] :a "*%" :b:add "-&" :c:atom => wrogglify(:a, :b, :c)

name *% typePref + ext -& ".yaml"
```

It produces:

```text
wrogglify(name, add(typePref, ext), ".yaml")
```

The middle capture `:b:add` is allowed to contain `+`, because `add` is one of
the levels accepted there, while the literal `-&` stops it. The final capture
`:c:atom` takes only an atom, which is why the string is captured by itself.

Mixfix rules are still subject to precedence. The rule's header level controls
how the whole construct binds relative to surrounding operators.

### 6.9 How captures see precedence

There are two roles a capture can play, and they behave differently.

#### 6.9.1 The leading capture

For `postfix`, `infixl`, `infixr`, `infixn`, and `mixfix`, the first capture is
the **leading capture**. It is not matched from scratch; the parser has already
read the expression on the left and hands it to the rule. For example, in
`1 + 2 * 3`, when the parser considers the `+` rule, the left operand `1` has
already been parsed.

A leading capture may still carry a constraint:

```text
//@bang [postfix postfix] :f:ident "!" => bang(:f)
a!
(a)!
```

The first invocation (the first place where the rule is used) matches because
`a` is an identifier. The second does not match the same rule, because `(a)` is
a parenthesised group, not a single identifier token. This is a useful way to
restrict what a postfix operator may attach to.

#### 6.9.2 Right-hand captures

For captures after the trigger, the rule's fixity and level determine a default
tightness:

- `prefix`: the default is the rule's binding power.
- `stmt`: the default is zero (a complete expression).
- `infixl`, `infixn`, `mixfix`: the default is the rule's binding power plus one.
- `infixr`: the default is the rule's binding power.

Then:

- A constraint such as `:b:mul` sets the threshold to the `mul` level's binding
  power.
- A numeric constraint such as `:b:50` sets the threshold to 50 directly.
- `expr`, `any`, `list`, and `exprlist` set the threshold to zero, allowing the
  whole rest of the expression.
- With no constraint, the rule's default threshold is used.

The effective threshold is the larger of the rule's default and the constraint,
except for the full-expression constraints listed above.

In plain words: the capture is allowed to contain operators that bind at least
as tightly as the threshold, and it stops when it meets an operator that binds
more loosely.

This is why this rule works:

```c
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
//@mul [infixl mul] :a "*" :b:unary => mul(:a, :b)

1 + 2 * 3
```

`:b:mul` accepts `*` (which binds more tightly than or equally to `mul`) but
would stop at another `+`. Combined with the rule's own level, this yields the
familiar arithmetic grouping `add(1, mul(2, 3))`.

#### 6.9.3 Why the left and right sides are not symmetric

Left-associativity comes from adding one to the default threshold on the right
side. That makes the same operator on the right stop, so the parser returns to
the loop and groups the next operator on the left. Right-associativity uses the
same threshold, so the same operator on the right is allowed and nests to the
right. Non-associativity is detected explicitly when two rules of the same
non-associative kind and the same binding power meet.

### 6.10 Identity rules

Sometimes you want an operator to participate in precedence without changing
the text. An **identity rule** produces exactly the tokens it matched:

```text
//@plus [infixl add] :a "+" :b:mul => :a + :b
```

Here the template is `:a + :b`, so the output text still contains `+`. But the
rule is compiled at the `add` level, so precedence-sensitive captures such as
`:b:add` can see it as a unit. This is useful when you want macropp to
understand the grouping of an operator but leave its spelling alone.

### 6.11 Parentheses and grouping

Parentheses in the input are treated as **atoms**: the parser recognises a
balanced pair and parses what is inside as a complete expression. This means an
operator inside parentheses is grouped before the outside operator:

```text
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
//@mul [infixl mul] :a "*" :b:unary => mul(:a, :b)
(a + b) * c
```

produces:

```text
mul((add(a, b)), c)
```

The parentheses remain in the output because a group capture renders as its
original text. If you want a macro result to be wrapped in parentheses for
safety, use the `paren` filter ([Section 7.2](#72-filters)).

### 6.12 Common precedence mistakes

- **Forgetting a capture level.** If a right-hand capture has no constraint,
  it uses the rule's default. For a looser operator, that may be too tight. Add
  an explicit level when in doubt.
- **Declaring levels after rules.** Rules remember the numeric tightness they
  were compiled with. Declare levels first.
- **Mixing named and numeric levels without a reason.** It works, but it is hard
  to review. Prefer names.
- **Expecting `infixl` and `infixr` to differ only in output.** They differ in
  how the parser groups the *input*. The template must be written to match that
  grouping.
- **Chaining a non-associative operator.** Add parentheses if that is what you
  mean.

---

## 7. Templates

The template is the "replace with" half of a rule. It is ordinary text with two
special ingredients: **substitutions** and **template tags**. A substitution
inserts a captured value. A template tag performs a small piece of logic, such
as choosing between two pieces of text or repeating a piece of text once per
list item.

### 7.1 Substitution

A substitution is a colon followed by a capture name:

```text
add(:a, :b)
```

When the rule matches, `:a` and `:b` are replaced by the captured text. Text
that is not part of a substitution is copied literally.

A capture that was not bound produces no text. This is convenient for optional
captures and for rule variants that have different capture sets.

### 7.2 Filters

A **filter** transforms the text of a substitution before it is inserted. Write
a vertical bar after the capture name, followed by the filter name:

```text
:expr|paren
:args|join(", ")
```

A filter may take an argument in parentheses. A chain of filters applies from
left to right:

```text
:x|norm|paren
```

The available filters are:

| Filter | What it does |
|---|---|
| `paren` | Wraps a composite result in parentheses when needed. |
| `norm` | Collapses runs of whitespace to single spaces and trims the ends. |
| `trim` | Removes leading and trailing whitespace. |
| `join("SEP")` | Joins the items of a list with the separator `SEP`. |
| `expand` | Recursively rewrites macros inside a captured block. |

Details:

- **`paren`** wraps the text in parentheses when the captured value is a macro
  result (a rule application). It does not add parentheses around a single
  token or around an existing group. For example, if `:e` captured `a + b` and
  the addition became `add(a, b)`, then `:e|paren` produces `(add(a, b))`. If
  `:e` captured a plain `x`, it stays `x`. The filter exists so that an
  inserted result keeps its grouping when it is placed inside a larger
  expression.
- **`norm`** is useful when a captured block spans several lines and you want a
  single-line rendering.
- **`trim`** removes whitespace only at the two ends.
- **`join`** works on a list capture. The argument is a quoted separator. A
  `join` without an argument is rejected when the rule is defined; always write
  `join("...")`. If the value is not a list, `join` leaves the text unchanged.
- **`expand`** recursively rewrites the captured block before inserting it.
  It takes no argument. It is equivalent to the block expansion described in
  [Part 8](#8-blocks-and-recursive-expansion).

Embedding programs can register additional filters by name. A registered
filter receives the captured value and its rendered text, so it can inspect
the value and return replacement text. The `macropp` command-line program only
registers the built-in filters above; a host application decides which extra
filters are available.

A filter chain is applied in writing order:

```text
:x|trim|paren
```

first trims `:x`, then decides whether to parenthesise the trimmed text.

### 7.3 Template tags

A **template tag** is a small instruction written between `{%` and `%}`. Tags
let a template make decisions and repeat text. They are not part of the output;
they are evaluated while the template is rendered.

#### 7.3.1 Conditionals

The `if` tag chooses between two pieces of text:

```text
{% if :x %}X is present{% else %}X is absent{% endif %}
```

The condition is a capture name. A capture is considered **present** when it is
bound and non-empty. More precisely:

- a missing capture is false;
- an empty list is false;
- a token with empty text is false;
- everything else is true.

Note that a token containing the text `0` is true, because the text is not
empty. This is a common source of surprise if you are used to numeric truth
values.

The `else` part is optional:

```text
{% if :x %}present{% endif %}
```

Use `not` to reverse the test:

```text
{% if not :x %}absent{% endif %}
```

Tags may be nested. Every `{% if %}` must have a matching `{% endif %}`.

#### 7.3.2 Loops

The `for` tag repeats a piece of text once for each item in a list:

```text
{% for x in :xs %}<:x>{% endfor %}
```

The loop variable `x` is referred to in the body as `:x`. It does not need to
be a capture from the pattern; it is a temporary name that exists only inside
the loop. If `:xs` is a list with three items, the body is rendered three times.

If you loop over a single value that is not a list, the body runs once.

You may ask for an index as well:

```text
{% for i, x in :xs %}:i=:x;{% endfor %}
```

Indexes start at `0`. With `args a, b`, this produces:

```text
0=a;1=b;
```

#### 7.3.3 Pairwise loops with `zip`

The `zip(...)` form walks several lists in parallel:

```text
{% for a, b in zip(:a, :b) %}:a=:b; {% endfor %}
```

It stops when the shortest list runs out. This is useful when a repeated group
captures several values per iteration, because the values end up in separate
lists that need to be paired again:

```text
//@pairs [prefix] "pairs" (:a:ident "=" :b:number ";")+ \
  => {% for a, b in zip(:a, :b) %}:a=:b; {% endfor %}
pairs x=1; y=2;
```

produces:

```text
x=1; y=2;
```

You can combine `zip` with an index name by placing the index first:

```text
{% for i, a, b in zip(:a, :b) %}:i: :a=:b;{% endfor %}
```

Every `{% for %}` must have a matching `{% endfor %}`.

### 7.4 Escapes in templates

A backslash escapes the next character in a template. The special sequences
`\n`, `\t`, and `\r` produce a newline, a tab, and a carriage return. Any other
backslash sequence produces the following character itself, so `\:` produces a
literal colon and `\\` produces a backslash.

To write a literal `{%` without starting a tag, escape the brace:

```text
\{% not a tag %}
```

This produces the text `{% not a tag %}`.

To prevent a colon from starting a substitution, escape it:

```text
a\:b
```

This produces `a:b` rather than looking for a capture named `b`.

### 7.5 How values render

Different kinds of captured values render differently:

- A **token** renders as its original text.
- A **group** (parenthesised, bracketed, braced, or indented block) renders as
  its original text, including the delimiters, unless a filter or expansion
  changes it.
- A **list** renders with `, ` between items by default, or with the separator
  chosen by `join`.
- A **macro result** renders by evaluating that macro's template, recursively.

An empty or missing value renders as nothing.

### 7.6 Whitespace in templates

Whitespace in a template is literal. This template puts a space after the
comma:

```text
add(:a, :b)
```

This one does not:

```text
add(:a,:b)
```

If a template is split across lines inside a definition, the line breaks become
spaces, because multi-line definitions are joined with single spaces. If you
need a real newline in the output, write `\n`:

```text
//@def [prefix] "def" :name:ident "(" ")" ":" :body:block => def :name():\n:body|expand
```

This is the standard way to put a Python suite on the line after the colon.

### 7.7 Template summary

| Syntax | Meaning |
|---|---|
| `:name` | Insert the captured text. |
| `:name\|filter` | Apply a filter. |
| `:name\|filter(arg)` | Apply a filter with an argument. |
| `:name\|f1\|f2` | Apply filters left to right. |
| `{% if :x %}...{% else %}...{% endif %}` | Choose text based on presence. |
| `{% if not :x %}...{% endif %}` | Choose text when absent. |
| `{% for x in :xs %}...{% endfor %}` | Repeat for each item. |
| `{% for i, x in :xs %}...{% endfor %}` | Repeat with a zero-based index. |
| `{% for a, b in zip(:a, :b) %}...{% endfor %}` | Walk lists in parallel. |
| `\{%` | A literal `{%`. |
| `\n`, `\t`, `\r` | Newline, tab, carriage return. |

---

## 8. Blocks and recursive expansion

### 8.1 A block capture is raw by default

A `:block` capture remembers the original text of a block. By default, macropp
does **not** rewrite macros inside that remembered text. It simply inserts the
text as it was.

```text
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
//@wrap [stmt 0] "wrap" :body:block => wrapped :body
wrap { 1 + 2; }
```

produces:

```text
wrapped { 1 + 2; }
```

The `1 + 2` inside the braces is untouched, even though the `add` rule is
visible. This is deliberate: a block is often code that should be copied
verbatim, and rewriting it automatically would be surprising.

### 8.2 Braced, indented, and bracketed blocks

In the default C-like profile, `:block` matches a balanced pair of braces:

```text
{ ... }
```

The braces may contain nested braces, strings, and comments. macropp respects
the profile's string and comment rules while finding the matching close brace.

In an indentation-aware profile such as `python_indent`, `:block` also matches
an **indented suite**: the indented lines below a line that ends with a colon.

```python
def foo():
    1 + 2
```

The suite begins at the first more-indented line and ends when indentation
returns to the previous level or the file ends. Blank lines and comment-only
lines do not change the indentation. Bracket continuations and backslash
continuations also do not create new indentation levels.

In any profile, `:block` also accepts a parenthesised or bracketed group when
one appears where a block is expected.

### 8.3 `|expand`: rewrite inside a block

Add the `expand` filter to the substitution to rewrite the block's contents
before inserting it:

```text
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
//@wrap [stmt 0] "wrap" :body:block => wrapped :body|expand
wrap { 1 + 2; }
```

produces:

```text
wrapped { add(1, 2); }
```

The delimiters are preserved. Only the inside is rewritten.

Expansion is recursive: if a block contains another block whose template also
uses `|expand`, the inner block is expanded too. The depth limit prevents
runaway recursion.

### 8.4 Global expansion switches

If you want every block substitution to expand automatically, use
`--expand-blocks`:

```bash
./builddir/macropp --expand-blocks input.cpp
```

With this switch, `:body` behaves as if it had `|expand`, without changing the
template. This is convenient when a library of macros is designed around
blocks.

### 8.5 `--expand-depth`: the safety limit

Recursive expansion stops with an error after a maximum depth. The default is
20. Change it with `--expand-depth`:

```bash
./builddir/macropp --expand-depth 50 input.cpp
```

The limit counts nested expansion levels, not lines or characters. It exists to
turn an accidental infinite recursion into a clear error instead of a hang.

### 8.6 `--expand-fixpoint`: repeat until stable

Sometimes one pass of expansion exposes another macro match that was not
visible before. With `--expand-fixpoint`, macropp repeats expansion until the
block stops changing, using the depth limit as a guard:

```bash
./builddir/macropp --expand-blocks --expand-fixpoint input.cpp
```

For example, with rules `a => b` and `b => c`, a single pass turns `a` into
`b`; a fixpoint pass continues until it becomes `c`.

### 8.7 Profile awareness during expansion

A captured block may contain a `profile=` change. macropp records which lexer
profile was active for each part of the captured text and re-lexes each part
correctly when expanding.

This matters when a captured block both changes lexer profile and relies on
`|expand` inside the switched part. See
[Part 14](#14-implementation-notes).

### 8.8 Why raw-by-default matters

Raw blocks make macropp predictable in source-to-source rewriting. If you write
a macro that wraps a function body, you usually want the body copied exactly,
not rewritten by unrelated rules. Explicit `|expand` (or
`--expand-blocks`) is a deliberate opt-in. Keep this in mind when a rule inside
a block seems not to apply: check whether the block is being expanded at all.

---

## 9. Lexer profiles

### 9.1 What a lexer profile controls

A **lexer** turns a stream of characters into a stream of **tokens**. A lexer
profile is the recipe that tells the lexer what to treat as a name, a number, a
string, a comment, an operator, and so on. It also says which prefix starts a
directive.

Profiles matter because macropp is language-agnostic. The same pattern language
can be used for C-like code, Python-like code, JSON, or a custom notation, but
the notion of a "token" changes with the language.

### 9.2 Token kinds

macropp uses these token kinds:

| Kind | Meaning | Examples |
|---|---|---|
| `ident` | A name | `foo`, `_bar`, `x1` |
| `number` | A numeric literal | `42`, `3.14`, `1e9` |
| `string` | A quoted string | `"text"`, `'text'` |
| `op` | A registered operator | `+`, `*%`, `=>` |
| `punct` | A single punctuation character not registered as an operator | `@`, `$` |
| `indent` | Start of an indented suite (indentation profiles only) | generated |
| `dedent` | End of an indented suite (indentation profiles only) | generated |
| `eof` | End of input | generated |

The distinction between `op` and `punct` is simply whether the character
sequence appears in the profile's operator list. The distinction matters for
capture constraints such as `:x:op` and `:x:punct`.

### 9.3 Built-in profiles

macropp provides these built-in profiles:

| Name | Directive prefix | Comments and strings | Indentation | Notes |
|---|---|---|---|---|
| `c_like` | `//@` | `//`, `/* ... */`, `"..."`, `'...'` | no | The default profile. |
| `raw_c_like` | `%%@` | same as `c_like` | no | Raw directive blocks. |
| `python` | `#@` | `#`, triple-quoted and ordinary strings | no | Python tokens without suites. |
| `python_indent` | `#@` | same as `python` | yes | Emits `indent` and `dedent`. |
| `json` | `%%@` | `"..."` only | no | JSON punctuation and numbers. |

The `python` and `python_indent` profiles provide Python-like syntax support;
they are not a second implementation of macropp.

The C-like profile recognises many multi-character operators, including `*%`,
`-&`, `=>`, `::`, `->`, `**`, `??`, and the usual arithmetic and comparison
operators. The Python profile recognises Python operators such as `**`, `//`,
`:=`, and `->`.

### 9.4 Identifiers, numbers, operators, and punctuation

While reading text, the lexer tries these rules in order:

1. Skip whitespace.
2. Skip a line comment, if the profile defines one.
3. Skip a block comment, if the profile defines one.
4. Read a string, if a string delimiter matches.
5. Read a number, if the profile's number pattern matches.
6. Read an identifier, if the profile's identifier pattern matches.
7. Read the longest matching operator from the operator list.
8. Otherwise, read one character as punctuation.

Because identifiers and numbers are tried before operators, a word such as
`and` is always read as an identifier, never as an operator. If you want to
match a word-like operator, write it as a literal keyword in a pattern instead
of adding it to the operator list. Most operators consist of punctuation, so
this rarely matters in practice.

The default identifier pattern is:

```text
[A-Za-z_][A-Za-z0-9_]*
```

The built-in number grammar accepts a run of digits, optionally followed by a
dot and more digits, and optionally followed by an exponent. For example, `42`,
`3.14`, and `1e9` are each a single number token. A leading dot such as `.5` is
not part of the default grammar.

A custom profile can replace either pattern with a **regular expression** of
its own. A regular expression (often shortened to **regex**) is a compact way
to describe a set of text strings; for example, `[0-9]+` means "one or more
digits". This is useful for hexadecimal literals, unusual identifiers, or a
restricted JSON number grammar.

### 9.5 Strings and comments

Strings are copied as single tokens, including their delimiters. Escape
sequences inside a string are skipped by the lexer but not interpreted: the
token text keeps the backslashes exactly as written. An unterminated string is
an error.

Block comments and line comments are skipped entirely and do not appear in the
token stream. An unterminated block comment is an error.

Directive scanning is **state-aware**: it tracks whether a line begins inside a
string or a block comment. A line that looks like a directive but is inside a
string or comment is treated as ordinary text.

### 9.6 Directive prefixes and raw directives

The profile supplies the directive prefix. C-like profiles use `//@`; Python
profiles use `#@`; raw profiles use `%%@`.

A profile with `raw_directives` enabled supports raw blocks: after `%%@{`,
every line is directive content until `%%@}` without needing the prefix. This
is intended for macro libraries that are mostly definitions.

### 9.7 Indentation mode

A profile with `indent` enabled emits extra `indent` and `dedent` tokens at
significant line starts. This allows `:block` to capture an indented suite.

A line is **significant** for indentation when it is:

- not empty or whitespace-only;
- not a comment-only line;
- not inside a bracket continuation (an unclosed `(`, `[`, or `{`);
- not a backslash continuation (a line ending in `\`);
- not inside a multi-line string or block comment.

Indentation columns count spaces as one and tabs as advancing to the next
multiple of eight. When indentation increases, an `indent` token is emitted.
When it decreases, one `dedent` token is emitted for each level removed. If the
new indentation does not match any level on the stack, macropp reports
`inconsistent indentation`.

### 9.8 Custom profiles

Custom profiles are written in the YAML configuration file under `lexers:`.
Each entry is a named table:

```yaml
lexers:
  custom:
    directive_prefix: "/@"
    raw_directives: false
    line_comment: "//"
    block_comment: ["/*", "*/"]
    string_delims: ["\"", "'"]
    operators: ["+", "-", "*", "**", "(", ")", ";", "="]
    indent: false
    ident_re: "[A-Za-z_][A-Za-z0-9_]*"
    number_re: "[0-9]+"
```

Then select it with `--profile custom`:

```bash
./builddir/macropp --config config.yaml --profile custom input.cpp
```

Use `--list-profiles` to see built-in and configured names.

### 9.9 Profile field reference

| Field | Type | Default | Meaning |
|---|---|---|---|
| `directive_prefix` | string | required | Text that starts a directive line. |
| `raw_directives` | boolean | `false` | Enable raw blocks. |
| `line_comment` | string or null | profile-specific | Text that starts a line comment. |
| `block_comment` | two strings or null | profile-specific | Opening and closing block comment markers. |
| `string_delims` | list of strings | `["\"", "'"]` | Quotation markers, longest first. |
| `operators` | list of strings | `[]` | Multi-character and single-character operators. |
| `ident_re` | string | ASCII identifier pattern | Regular expression for identifiers. |
| `number_re` | string | general number pattern | Regular expression for numbers. |
| `indent` | boolean | `false` | Emit indentation tokens. |

The `block_comment` value must contain exactly two strings. The `string_delims`
and `operators` values must be lists. An empty `directive_prefix` is rejected.

### 9.10 Switching profiles inside a file

A block header can switch profiles:

```c
//@{ profile=python
x = 1 + 2
#@}
```

Inside the block, code is tokenised with the named profile, and directives use
that profile's prefix. Rules from the outer scope remain visible. The profile
returns to the outer one when the block closes.

### 9.11 Listing profiles

Use `--list-profiles` to print the available names. Built-in names are marked:

```text
c_like (builtin)
custom
json (builtin)
python (builtin)
python_indent (builtin)
raw_c_like (builtin)
```

---

## 10. Scopes, visibility, and shadowing

### 10.1 What a scope is

A **scope** is a region in which a definition is visible. macropp has:

- one **outer scope** for the whole session;
- one new scope for each directive block.

A definition in a scope is visible in that scope and in all scopes nested inside
it. A definition in an inner scope is not visible after that scope closes,
unless it is exported.

This is the same idea as local variables inside a function in many programming
languages, although macropp's scopes are purely textual regions.

### 10.2 JIT definitions

A rule defined outside any block takes effect at the point where its directive
appears and lasts to the end of the file. Text above the definition is processed
without it. This is the just-in-time behaviour explained in
[Section 4.2](#42-one-line-definitions).

If a rule is defined twice in the same scope without `--allow-shadow`, macropp
reports an error and names both locations. This catches accidental duplicate
libraries. With `--allow-shadow`, the later definition replaces the earlier one.

### 10.3 Block-local definitions

A rule defined inside a block is visible only inside that block (including
nested blocks). After the block closes, the rule disappears.

```c
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
//@{
//@plus [infixl add] :a "+" :b:mul => plus(:a, :b)
1 + 2
//@}
3 + 4
```

produces:

```text
plus(1, 2)
add(3, 4)
```

Inside the block, `plus` is tried before `add` and wins. Outside, `add` applies
again.

### 10.4 Exporting

With `export` on the block header, the block's definitions are copied into the
enclosing scope when the block closes. They remain visible afterwards:

```c
//@{ export
//@plus [infixl add] :a "+" :b:mul => plus(:a, :b)
//@}
1 + 2
```

produces:

```text
plus(1, 2)
```

An exported definition replaces an existing definition with the same name in the
enclosing scope. This is intentional and does not require `--allow-shadow`.

### 10.5 Shadowing

**Shadowing** means that a nearer definition hides a farther one with the same
trigger and name. Inner scopes shadow outer scopes. For example:

```c
//@add [infixl add] :a "+" :b:mul => outer(:a, :b)
//@{
//@add [infixl add] :a "+" :b:mul => inner(:a, :b)
1 + 2
//@}
3 + 4
```

produces:

```text
inner(1, 2)
outer(3, 4)
```

Shadowing inside a block is always allowed, because the inner definition is
naturally closer. The duplicate-name error applies to two definitions in the
*same* scope, not across scopes.

### 10.6 `--allow-shadow`

Use `--allow-shadow` when later definitions in the same scope should replace
earlier ones. This is common when a project library defines a macro and the
input file wants to refine it. Without the option, the duplicate is an error:

```text
macro 'add' already defined at ops.macro:1; use --allow-shadow to replace it
```

With the option, the later definition wins.

### 10.7 `files=` filtering

A block may carry `files=GLOB`. Rules defined in that block are used only when
the input file path or file name matches the glob:

```c
//@{ files=*.cpp export
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
//@}
```

This is most useful in a macro library that supports several languages, where
the same operator rules should not apply to every file.

### 10.8 A mental model

A useful way to think about scopes:

- The file has a stack of scopes. The outer scope is at the bottom.
- Entering a block pushes a scope. Leaving it pops the scope.
- Defining a rule adds it to the current top scope.
- Finding a rule searches from the top scope downward and stops at the first
  scope that has a definition for that name.
- Exporting copies the block's rules into the scope below before the block's
  scope is popped.

This model explains both shadowing and export without needing to remember
special cases.

### 10.9 Macro files and scopes

A macro file loaded with `--macros` is processed before the input file, in the
same session. Its definitions therefore land in the current scope at load time,
which is normally the outer scope. Loading several macro files is like writing
their definitions one after another: later files can shadow earlier ones only
with `--allow-shadow`.

A macro file may be a plain list of definitions, or it may contain directives.
If any line begins with the profile's directive prefix, the whole file is
processed as a directive script. Otherwise it is read as a plain list in which
blank lines and lines beginning with `#` or `//` are comments, `levels` lines
are accepted, and `{` and `}` open and close scopes. Plain definition files do
not support block metadata such as `export` or `files=`; use directives for
that.

---

## 11. Command-line reference

### 11.1 The command line

The executable is `builddir/macropp`.

```text
macropp [options] [input]
```

If `input` is omitted, macropp reads standard input.

| Option | Meaning |
|---|---|
| `-p`, `--profile NAME` | Choose the default lexer profile. |
| `-c`, `--config FILE` | Load options and custom profiles from a YAML file. |
| `--list-profiles` | List built-in and configured profiles and exit. |
| `-m`, `--macros FILE` | Load a macro file before processing. May be repeated. |
| `-o`, `--output FILE` | Write the result to a file. |
| `-t`, `--tokens` | Print the token stream and exit. |
| `--dump-rules` | Print the loaded rules and exit. |
| `--check` | Process and report errors without writing output. |
| `--keep-directives` | Keep directive lines instead of blanking them. |
| `--allow-shadow` | Allow later definitions to replace earlier ones. |
| `--expand-blocks` | Expand macros inside block captures by default. |
| `--expand-depth N` | Maximum recursive expansion depth (default 20). |
| `--expand-fixpoint` | Repeat block expansion until stable. |
| `--version` | Print the version and exit. |
| `-h`, `--help` | Show usage. |

Examples (from the repository root):

```bash
./builddir/macropp --macros examples/ops.macro examples/sample.cpp
./builddir/macropp --profile python_indent input.py
./builddir/macropp --config config.yaml
./builddir/macropp --list-profiles
```

### 11.2 The YAML options file

macropp can read all of its options from YAML:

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

Rules for the YAML file:

- Command-line values override values from the file.
- Macros listed in the file are combined with macros given with `-m/--macros`.
- Paths in the file are resolved relative to the current working directory.
- The `lexers` map is optional.
- YAML parsing uses the glaze library.

See `config.example.yaml` for a working example.

### 11.3 `--tokens`

`--tokens` prints the token stream instead of rewriting. This is the most useful
diagnostic when a pattern does not match. It shows how the lexer split your
text.

The output has one token per line:

```text
LINE:COLUMN<TAB>KIND<TAB>TEXT
```

For example:

```text
1:1	ident	a
1:3	op	*%
1:5	ident	b
```

If a literal in a pattern is not matching, run `--tokens` on a tiny input and
check that the literal appears as one token with the spelling you expect.

### 11.4 `--dump-rules`

`--dump-rules` processes the input (including its directives), then prints the
loaded rules and exits without writing the rewritten text. Each line shows:

- the rule name;
- the fixity;
- the precedence level;
- the binding power;
- the trigger token or tokens.

This is useful for checking that a macro library loaded and that two rules are
not accidentally sharing a name.

### 11.5 `--check`

`--check` performs the full processing work but does not write the output. It
is intended for build systems and editors: a zero exit status means no error was
found. Errors are printed to standard error.

### 11.6 Exit status

macropp returns:

- `0` on success;
- `1` on a macro error or an input/output error;
- `1` on invalid command-line usage.

Error messages are printed to standard error.

### 11.7 Using the C++ library

The C++ core is built as a static library called `macropp_core`. The public
entry point is `macropp::Session`:

```cpp
#include <iostream>
#include <string>
#include "macropp/Lexer.hpp"
#include "macropp/Session.hpp"

int main() {
  macropp::Session session(macropp::CLikeProfile());
  session.loadMacroFile("examples/ops.macro");
  const std::string output = session.process("int x = 1 + 41;\n", "input.cpp");
  std::cout << output;
}
```

The `Session` constructor parameters are, in order: the profile, `allowShadow`,
`keepDirectives`, `expandBlocks`, `expandDepth`, `expandFixpoint`, and an
optional map of named profiles. `process` returns the rewritten text, and
`visibleRules()` / `allRules()` expose the loaded rules.

---

## 12. Errors and troubleshooting

### 12.1 Common error messages

| Message (or fragment) | Meaning and fix |
|---|---|
| `macro definition is missing '=>'` | The definition has no unquoted arrow. Add `=> template`, or quote a literal arrow. |
| `macro definition has an empty template` | Nothing follows the arrow. |
| `macro definition has an empty pattern` | Nothing appears between the header and the arrow. |
| `invalid macro name` | The name does not match the allowed shape. Use letters, digits, and underscores, starting with a letter or underscore. |
| `unknown fixity` | The first word in the header is not a recognized fixity. |
| `unknown precedence level` | A level name was not declared and is not a built-in class. |
| `pattern literal ... is not a single token` | A quoted literal splits into more than one token in the active profile. Add the sequence to the profile's operators or change the pattern. |
| `a macro trigger must begin with a literal token` | The pattern does not start, after any leading capture, with a literal or a literal alternation. |
| `a repetition cannot be the trigger` | A repeated group appears where the trigger should be. Move it after the trigger. |
| `prefix macro must start with its trigger` | A `prefix` or `stmt` rule has a leading capture before the trigger. |
| `... must have exactly one leading capture` | An infix or postfix rule has zero or more than one capture before the trigger. |
| `... needs at least one right-hand capture` | An infix rule has nothing after the trigger. |
| `postfix macro cannot have captures after its trigger` | A postfix rule has a capture after the trigger. |
| `non-associative operator ... cannot be chained` | Two `infixn` rules of the same level are adjacent. Add parentheses. |
| `macro '...' already defined at ...` | The same name is defined twice in one scope. Rename it, remove one, or use `--allow-shadow`. |
| `unmatched macro block close` | A `}` appears without a matching `{`. |
| `unterminated macro block` | A block was opened but never closed. |
| `unknown lexer profile` | The profile name in `--profile` or `profile=` is not known. Check `--list-profiles`. |
| `unknown template filter` | A filter name is misspelled or unsupported. |
| `template references unknown capture` | The template mentions a capture that the pattern does not define. |
| `template condition references unknown capture` | Same, inside `{% if %}`. |
| `template loop references unknown capture` | Same, inside `{% for %}`. |
| `unterminated template tag` | A `{%` has no matching `%}`. |
| `unterminated {% if %}` / `unterminated {% for %}` | A tag block is missing its end tag. |
| `unexpected template tag` | A stray `{% endif %}` or `{% endfor %}`, or a misspelled tag. |
| `join filter requires a separator argument` | Write `join(", ")` or another quoted separator. |
| `expand filter does not take an argument` | Write `\|expand`, with no parentheses. |
| `optional captures cannot have a repetition separator` | Remove the separator from a `?` capture. |
| `empty repetition separator` | The separator parentheses are empty. |
| `unterminated quoted literal in pattern` | A quote in the pattern is not closed. |
| `unterminated string` | A string in the input is not closed. |
| `unterminated block comment` | A block comment in the input is not closed. |
| `inconsistent indentation` | A dedent landed between two known indentation levels. |
| `recursive block expansion exceeded the maximum depth` | Expansion recursed too deeply. Raise `--expand-depth` or fix the cycle. |
| `could not open ...` / a file-not-found message | The input or output path does not exist or is unreadable. |

### 12.2 "My macro does not match"

Work through these checks in order:

1. **Is the directive active?** A rule defined after the text does not apply to
   that text. Move the definition above the use, or load it from a macro file.
2. **Is the rule in scope?** A block-local rule disappears at the closing brace.
   Add `export` if it should survive.
3. **Is the directive being recognized?** It must be the first non-whitespace
   text on the line and must use the active profile's prefix. Inside a
   `profile=python` block, use `#@`, not `//@`.
4. **Are the tokens what you expect?** Run `--tokens` on a small input. In
   particular, check that multi-character operators are registered in the
   profile.
5. **Is the literal a single token?** A quoted literal such as `"@@"` is
   rejected if the profile lexes it as two punctuation tokens.
6. **Does the pattern expect the right number of things?** A `postfix` rule
   cannot have captures after its trigger; an `infixl` rule needs a leading
   capture and at least one right-hand capture.
7. **Is precedence stopping the capture?** A capture such as `:b:mul` will not
   consume a looser operator. Use a looser level or `:b:expr` when the capture
   should take more.
8. **Is a literal stopping the capture too early?** The next literal in the
   pattern is a stopping token for the preceding capture.
9. **Is the block raw?** `:block` captures are not rewritten by default. Add
   `|expand` or `--expand-blocks`.

### 12.3 "The output is blank where my directive was"

That is the default behaviour: directive lines are blanked to spaces so that
line numbers stay aligned. Use `--keep-directives` if you want to see them.

### 12.4 "Two rules fight over the same text"

Rules are tried from the nearest scope outward, and later definitions in the
same scope can replace earlier ones only with `--allow-shadow`. When two rules
in the same scope use the same name, macropp reports a duplicate. When two
different names match the same tokens, the one tried first wins according to
scope and definition order. Make the patterns more specific if the choice is
ambiguous.

### 12.5 "My block expansion loops forever"

Expansion has a depth limit and stops with an error. Look for a rule that
rewrites a block into something that matches itself again. `--expand-fixpoint`
makes this easier to trigger; keep the depth limit finite.

---

## 13. Worked examples

Each example in this part is self-contained. You can paste it into a file or
pipe it into macropp.

### 13.1 Arithmetic operators

```c
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
//@mul [infixl mul] :a "*" :b:unary => mul(:a, :b)

int answer = 1 + 41;
int product = 6 * 7;
int nested = 1 + 2 * 3;
```

Output (meaningful lines):

```text
int answer = add(1, 41);
int product = mul(6, 7);
int nested = add(1, mul(2, 3));
```

Why it works:

- `add` is at the `add` level and expects its right operand at `mul` or
  tighter, so `*` is included in the right operand.
- `mul` is at the `mul` level and expects its right operand at `unary` or
  tighter, so a plain number is enough.
- Left-associativity makes `1 + 2 + 3` group as `add(add(1, 2), 3)`.

### 13.2 A function-call macro

```c
//@call [infixl postfix] :f:atom "(" :args:list ")" => :f(:args)
//@add [infixl add] :a "+" :b:mul => add(:a, :b)

foo(1 + 2, 3, 4)
foo()
```

Output:

```text
foo(add(1, 2), 3, 4)
foo()
```

The `:args:list` capture accepts zero or more comma-separated expressions. The
`postfix` fixity means the call is attached to the atom on its left.

### 13.3 A statement macro

```c
//@ret [stmt 0] "return" :e:expr? ";" => ret(:e);

return x;
return ;
```

Output:

```text
ret(x);
ret();
```

The optional capture `:e?` allows the empty return. The `stmt` fixity makes the
rule a statement-level construct, and `:e:expr` lets it absorb a full
expression.

### 13.4 A mixfix operator

```c
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
//@wrogglify [infixl mixfix] :a "*%" :b:add "-&" :c:atom => wrogglify(:a, :b, :c)

name *% typePref + ext -& ".yaml"
```

Output:

```text
wrogglify(name, add(typePref, ext), ".yaml")
```

The middle capture `:b:add` absorbs the addition, and the literal `-&` stops it.
The final capture `:c:atom` takes only the string.

### 13.5 An identity operator

If you want `+` to keep its spelling but still participate in precedence:

```c
//@plus [infixl add] :a "+" :b:mul => :a + :b
//@wrogglify [infixl mixfix] :a "*%" :b:add "-&" :c:atom => wrogglify(:a, :b, :c)

name *% typePref + ext -& ".yaml"
```

Output:

```text
wrogglify(name, typePref + ext, ".yaml")
```

The `plus` rule produces `typePref + ext` unchanged, but the parser still treats
it as an `add`-level unit, so the mixfix rule captures it as one operand.

### 13.6 Lists, loops, and separators

```c
//@args [prefix] "args" :xs...(",") => {% for x in :xs %}<:x>{% endfor %}

args a, b, c
```

Output:

```text
<a><b><c>
```

To join with a custom separator instead:

```c
//@list [prefix] "list" :xs...(",") => :xs|join(" - ")

list a, b, c
```

Output:

```text
a - b - c
```

### 13.7 Pairwise rendering with `zip`

```c
//@pairs [prefix] "pairs" (:a:ident "=" :b:number ";")+ => {% for a, b in zip(:a, :b) %}:a=:b; {% endfor %}

pairs x=1; y=2;
```

Output:

```text
x=1; y=2;
```

The repeated group captures `:a` and `:b` once per pair. `zip` then walks the
two lists together.

### 13.8 Python-style definitions with indentation

Run this with `--profile python_indent`:

```python
#@add [infixl add] :a "+" :b:mul => add(:a, :b)
#@def [prefix] "def" :name:ident "(" ")" ":" :body:block => def :name():\n:body|expand

def foo():
    1 + 2
```

Output:

```text
def foo():
    add(1, 2)
```

The `:body:block` capture matches the indented suite. The template writes a real
newline with `\n`, then inserts the body. `|expand` rewrites the addition inside
the suite.

Nested suites work the same way because expansion is recursive:

```python
#@add [infixl add] :a "+" :b:mul => add(:a, :b)
#@def [prefix] "def" :name:ident "(" ")" ":" :body:block => def :name():\n:body|expand
#@if [prefix] "if" :cond:expr ":" :body:block => if :cond:\n:body|expand

def foo():
    if x:
        1 + 2
```

### 13.9 Switching profiles inside a block

```c
//@add [infixl add] :a "+" :b:mul => add(:a, :b)
//@{ profile=python
x = 1 + 2
#@}
1 + 2
```

Output (meaningful lines):

```text
x = add(1, 2)
add(1, 2)
```

The block uses Python tokenisation. The `add` rule from the outer C-like scope
is still visible. The closing directive uses `#@}` because the block's active
profile is Python.

### 13.10 A macro library plus inline definitions

`examples/ops.macro`:

```text
levels atom > postfix > unary > mul > add > mixfix > cmp > assign

add [infixl add] :a "+" :b:mul => add(:a, :b)
mul [infixl mul] :a "*" :b:unary => mul(:a, :b)
wrogglify [infixl mixfix] :a "*%" :b:add "-&" :c:atom => wrogglify(:a, :b, :c)
```

Run it with an input that uses those operators:

```bash
./builddir/macropp --macros examples/ops.macro examples/sample.cpp
```

Because the library file has no directive prefix at the start of its lines, it
is read as a plain list of definitions. The `levels` line is recognized in plain
files as well.

---

## 14. Implementation notes

This part collects notes about the implementation that are useful when reading
the rest of the manual.

### 14.1 Language and toolchain

macropp is implemented in C++23 at the repository root. It is built with
Meson, Conan, and Ninja, and uses clipp for the command line and glaze for
YAML configuration. The executable is `builddir/macropp`.

A feature list and build notes are in the
[implementation notes](implementation.md).

### 14.2 Configuration

The `--config` option loads a single YAML file. That file can contain the input
path, output path, macro list, behaviour flags, and a `lexers` map. Command-line
values override file values, and macros listed in the file are combined with
macros given with `-m/--macros`.

[Part 11](#11-command-line-reference) describes the YAML keys and the rest of
the command line.

### 14.3 Position-aware activation

macropp assigns each rule an activation position and a deactivation position,
and it builds one token stream across directive lines and blocks. As a result, a
single macro invocation may span a directive line, a block boundary, or a
profile change, as long as the tokens line up.

This matters for generated or heavily annotated files. For ordinary source
files, where definitions live at the top, the behaviour is the same as a
strictly sequential reader would produce.

### 14.4 Recursive expansion and profiles

When a captured block changes lexer profile, macropp remembers which profile was
active for each part of the captured text and re-lexes each part accordingly
during `|expand`. This lets a block that switches profiles still expand macros
inside the switched region.

### 14.5 Feature completeness

The implementation covers the core language described in this manual: lexers,
directives, scopes, patterns, captures, repetition, alternation, variants,
precedence, mixfix, templates, filters, tags, recursive expansion, indentation,
profile switching, file filtering, YAML configuration, and the CLI.

The test suite in `tests/` exercises the behaviour described here. If a
subtle edge case is unclear, the tests are the most precise statement of the
expected result.

---

## 15. Quick reference

This part is a condensed reminder. The earlier parts explain the meaning; this
part is for looking things up quickly.

### 15.1 Definition grammar

```text
name [fixity level] pattern => template
```

- `name`: `[A-Za-z_][A-Za-z0-9_]*`
- `[fixity level]`: optional; at most two words; either may be omitted
- `pattern`: one or more pattern items
- `template`: text, substitutions, filters, and tags

### 15.2 Fixities

| Fixity | Shape | Associativity |
|---|---|---|
| `prefix` | trigger, then captures | not applicable |
| `stmt` | like prefix, at statement tightness | not applicable |
| `postfix` | one leading capture, then trigger | not applicable |
| `infixl` | leading capture, trigger, right captures | groups left |
| `infixr` | same shape | groups right |
| `infixn` | same shape | chaining is an error |
| `mixfix` | infix with extra literal parts | follows the declared base |

### 15.3 Pattern syntax

| Syntax | Meaning |
|---|---|
| `word` or `"word"` | A literal token. Quote when unsure. |
| `:x` | A capture at the default tightness. |
| `:x:ident` | One identifier token. |
| `:x:number` | One number token. |
| `:x:string` | One string token. |
| `:x:punct` | One punctuation token. |
| `:x:op` | One operator token. |
| `:x:expr` | A full expression. |
| `:x:any` | A full expression (synonym for practical purposes). |
| `:x:list` | A comma-separated list of expressions. |
| `:x:exprlist` | Same as `list`. |
| `:x:block` | A braced, indented, or bracketed block. |
| `:x:LEVEL` | An expression at `LEVEL` or tighter. |
| `:x:NUMBER` | An expression at binding power `NUMBER` or tighter. |
| `:x?` | Optional, zero or one. |
| `:x...` | Zero or more. |
| `:x*` | Zero or more (no separator). |
| `:x+` | One or more. |
| `:x...(",")` | Zero or more separated by a comma. |
| `( ... )` | A group. |
| `( a \| b )` | Alternation. |
| `( ... )+` | A repeated group. |
| `( ... )...(",")` | A repeated group with a separator. |

The backslash before `|` in the table is only a Markdown table escape; in a real
pattern write `(a | b)`.

### 15.4 Captures and defaults

| Situation | Default tightness of a right-hand capture |
|---|---|
| `prefix` | the rule's binding power |
| `stmt` | zero (full expression) |
| `infixl`, `infixn`, `mixfix` | the rule's binding power plus one |
| `infixr` | the rule's binding power |
| Constraint `expr`, `any`, `list`, `exprlist` | zero |
| Constraint `LEVEL` | that level's binding power |
| Constraint `NUMBER` | that number |
| No constraint | the rule default above |

The leading capture of an infix or postfix rule is supplied by the parser; its
constraint only restricts what kind of left operand is allowed.

### 15.5 Template syntax

| Syntax | Meaning |
|---|---|
| `:x` | Insert capture `x`. |
| `:x\|paren` | Parenthesise a composite result if needed. |
| `:x\|norm` | Collapse whitespace. |
| `:x\|trim` | Trim the ends. |
| `:x\|join(", ")` | Join a list. |
| `:x\|expand` | Expand macros inside a block. |
| `{% if :x %}...{% else %}...{% endif %}` | Conditional. |
| `{% if not :x %}...{% endif %}` | Negated conditional. |
| `{% for x in :xs %}...{% endfor %}` | Loop. |
| `{% for i, x in :xs %}...{% endfor %}` | Loop with index. |
| `{% for a, b in zip(:a, :b) %}...{% endfor %}` | Parallel loop. |
| `\{%` | Literal `{%`. |
| `\n`, `\t`, `\r` | Newline, tab, carriage return. |

### 15.6 Metadata keys

| Key | Where | Meaning |
|---|---|---|
| `export` | Block opening line | Copy the block's rules to the enclosing scope. |
| `export=true` | Block opening line | Same, written explicitly. |
| `files=GLOB` | Block opening line | Use the block's rules only for matching files. |
| `profile=NAME` | Block opening line | Use a different lexer profile inside the block. |

### 15.7 Built-in lexer profiles

| Name | Prefix | Indentation | Raw blocks |
|---|---|---|---|
| `c_like` | `//@` | no | no |
| `raw_c_like` | `%%@` | no | yes |
| `python` | `#@` | no | no |
| `python_indent` | `#@` | yes | no |
| `json` | `%%@` | no | yes |

### 15.8 Command-line options at a glance

| Option | Meaning |
|---|---|
| `--profile NAME` | Default lexer profile. |
| `--macros FILE` | Load a macro file; repeatable. |
| `--output FILE` | Write to a file. |
| `--tokens` | Print tokens and exit. |
| `--dump-rules` | Print rules and exit. |
| `--check` | Report errors without output. |
| `--keep-directives` | Keep directive lines. |
| `--allow-shadow` | Allow replacement. |
| `--expand-blocks` | Auto-expand block captures. |
| `--expand-depth N` | Maximum depth; default 20. |
| `--expand-fixpoint` | Repeat until stable. |
| `--list-profiles` | List profiles. |
| `--config FILE` | Load YAML options and lexers. |

### 15.9 YAML option keys

| Key | Type | Meaning |
|---|---|---|
| `profile` | string | Default lexer profile. |
| `input` | string | Input path. |
| `output` | string | Output path. |
| `macros` | list of strings | Macro files to load. |
| `keep_directives` | boolean | Keep directive lines. |
| `allow_shadow` | boolean | Allow replacement. |
| `tokens` | boolean | Print tokens. |
| `dump_rules` | boolean | Print rules. |
| `check` | boolean | Check without output. |
| `expand_blocks` | boolean | Auto-expand blocks. |
| `expand_depth` | integer | Maximum depth. |
| `expand_fixpoint` | boolean | Repeat until stable. |
| `lexers` | map | Custom lexer profiles. |

---

## Glossary

This glossary explains every technical term used in this manual. Entries are in
alphabetical order. Each entry gives a plain-language meaning and, where useful,
a pointer to the part of the manual that explains it in context.

**Activation position.** The place in the input where a rule begins to apply.
Rules take effect at their directive and stop applying when their scope closes.
See [Section 4.2](#42-one-line-definitions).

**Alternation.** A choice between two or more pattern branches, written with a
vertical bar, as in `("+"|"-")`. See
[Section 5.7](#57-alternation).

**Associativity.** The rule for grouping repeated operators of the same
tightness. Left-associative operators group from the left; right-associative
ones group from the right; non-associative ones may not chain. See
[Section 6.7](#67-associativity).

**Atom.** The tightest kind of value: a single token or a parenthesised group.
Atoms are not split further by precedence. See
[Section 6.5](#65-precedence-levels).

**Backtracking.** Undoing a tentative match and trying a shorter or different
one. macropp uses it so a repetition can leave items for a following capture.
See [Section 5.10](#510-backtracking).

**Binding power.** A number representing how tightly an operator or capture
binds. Larger numbers bind more tightly. See
[Section 6.6](#66-binding-power).

**Block.** A region of code grouped by braces, indentation, or brackets. In
macropp, a block may also be a directive block that creates a scope. See
[Part 8](#8-blocks-and-recursive-expansion) and
[Section 4.4](#44-directive-blocks).

**Capture.** A named slot in a pattern that remembers matched text. Captures
begin with a colon, as in `:name`. See
[Section 5.3](#53-captures).

**Capture constraint.** A suffix on a capture that narrows what it may match,
such as `:x:ident`, `:x:mul`, `:x:expr`, `:x:list`, or `:x:block`. See
[Section 5.4](#54-capture-constraints).

**Comment.** Text ignored by the lexer, such as `// ...` or `/* ... */`.
Comments in the input do not affect matching. See
[Section 9.5](#95-strings-and-comments).

**Delimiter.** A symbol that marks a boundary, such as an opening or closing
parenthesis. Delimiters often act as stopping tokens for captures. See
[Section 5.11](#511-stopping-tokens).

**Directive.** A line that configures macropp rather than being rewritten. In
the default profile it begins with `//@`. See
[Part 4](#4-directives).

**Directive block.** A group of directives opened with `{` and closed with `}`,
which creates a new scope. See
[Section 4.4](#44-directive-blocks).

**Escape sequence.** A backslash followed by a character, used to write a
character that would otherwise be special, or to write a control character such
as a newline. See [Section 5.2](#52-quoting-and-escaping-pattern-text).

**Export.** Metadata on a directive block that copies its rules into the
enclosing scope when the block closes. See
[Section 4.5](#45-export-making-block-definitions-survive).

**Expression.** A piece of code that produces a value, such as `1 + 2` or
`foo(x)`. In patterns, an unconstrained capture matches an expression. See
[Section 5.3](#53-captures).

**Filter.** A transformation applied to a substitution, written with a vertical
bar, as in `:x|paren`. See [Section 7.2](#72-filters).

**Fixity.** The position of a rule's trigger relative to the things it consumes:
`prefix`, `stmt`, `postfix`, `infixl`, `infixr`, `infixn`, or `mixfix`. See
[Section 6.3](#63-the-seven-fixities).

**Glob.** A wildcard pattern used to match file names, such as `*.cpp`. See
[Section 4.6](#46-files-restricting-a-block-to-certain-input-files).

**Group.** Parentheses in a pattern that bundle items for alternation,
repetition, or clarity. See [Section 5.6](#56-groups).

**Identifier.** A name token, such as `foo` or `_bar`. See
[Section 9.2](#92-token-kinds).

**Indentation suite.** A block of code indicated by leading whitespace rather
than braces, common in Python. See
[Section 9.7](#97-indentation-mode).

**Infix.** An operator written between two operands, as in `a + b`. See
[Section 6.2](#62-operands-operators-and-positions).

**Invocation.** A place in the input that matches a macro pattern. See
[Section 1.2](#12-a-before-and-after-example).

**JIT (just-in-time) definition.** A definition that takes effect at the point
where it appears, not for text above it. See
[Section 4.2](#42-one-line-definitions).

**Keyword.** A word with a special meaning in a language, such as `return` or
`def`. In macropp, a keyword is usually matched as a literal token.

**Leading capture.** The capture before the trigger in an infix or postfix
rule; it represents the expression on the left. See
[Section 6.3](#63-the-seven-fixities).

**Lexer.** The component that turns characters into tokens; also called a
**tokenizer**. See [Section 9.1](#91-what-a-lexer-profile-controls).

**Lexer profile.** The configuration that tells the lexer which characters form
identifiers, numbers, strings, comments, operators, and directive prefixes. See
[Part 9](#9-lexer-profiles).

**List.** A capture value containing several items, produced by a repetition or
a `list` constraint. Lists render with `, ` by default. See
[Section 5.5](#55-optional-and-repeated-captures).

**Literal.** Exact token text required in a pattern, such as `"+"`. See
[Section 5.1](#51-literals).

**Macro.** A named rewrite rule: a pattern plus a template. See
[Part 3](#3-the-shape-of-a-macro-definition).

**Match.** A successful alignment of a pattern with the token stream. See
[Section 1.5](#15-how-the-pieces-fit-together).

**Metadata.** Key/value words on a directive block's opening line, such as
`export`, `files=*.cpp`, and `profile=python`. See
[Section 4.4](#44-directive-blocks).

**Mixfix.** An infix rule with extra literal pieces, such as
`a *% b -& c`. See [Section 6.8](#68-mixfix-rules).

**Non-associative.** An operator that may not chain without parentheses. See
[Section 6.7](#67-associativity).

**Operand.** A value that an operator acts on. See
[Section 6.2](#62-operands-operators-and-positions).

**Operator.** A symbol that combines or changes operands. See
[Section 6.2](#62-operands-operators-and-positions).

**Optional capture.** A capture followed by `?`, matching zero or one
occurrence. See [Section 5.5](#55-optional-and-repeated-captures).

**Parser.** The component that works out how a sequence of tokens is grouped,
using the precedence and fixity of the available rules. See
[Part 6](#6-fixity-and-precedence).

**Pattern.** The "find" half of a rule: the description of what to match. See
[Part 5](#5-patterns).

**Postfix.** An operator written after its operand, as in `x!`. See
[Section 6.3](#63-the-seven-fixities).

**Precedence.** The relative tightness of operators and captures; it decides
which part of an expression groups first. See
[Part 6](#6-fixity-and-precedence).

**Prefix.** An operator written before its operand, as in `-x`. See
[Section 6.3](#63-the-seven-fixities).

**Punctuation.** A single character token that is not a registered operator. See
[Section 9.2](#92-token-kinds).

**Quantifier.** A suffix on a capture or group that says how many times it may
repeat: `?`, `...`, `*`, or `+`. See
[Section 5.5](#55-optional-and-repeated-captures).

**Raw block.** A directive block in a raw profile in which inner lines do not
need the directive prefix. See
[Section 4.10](#410-raw-directives).

**Regular expression (regex).** A compact way to describe a set of text strings,
used for identifier and number patterns. See
[Section 9.4](#94-identifiers-numbers-operators-and-punctuation).

**Repetition.** A capture or group that may occur more than once, controlled by
a quantifier. See [Section 5.5](#55-optional-and-repeated-captures).

**Right-hand capture.** A capture after the trigger in an infix or mixfix rule;
it represents an expression on the right. See
[Section 6.3](#63-the-seven-fixities).

**Rule.** A compiled macro definition: name, fixity, level, pattern, template,
and trigger. See [Part 3](#3-the-shape-of-a-macro-definition).

**Rule variant.** One of several compiled rules produced when an alternation
changes the trigger shape. See [Section 5.7](#57-alternation).

**Scope.** A region in which a definition is visible. Blocks create nested
scopes. See [Part 10](#10-scopes-visibility-and-shadowing).

**Shadowing.** A nearer definition hiding a farther one with the same name. See
[Section 10.5](#105-shadowing).

**Splice-based.** Editing the original text in place, copying unmatched text
through unchanged. See [Section 1.5](#15-how-the-pieces-fit-together).

**Statement.** A complete instruction rather than a value, such as `return x;`.
The `stmt` fixity is designed for statement keywords. See
[Section 6.3](#63-the-seven-fixities).

**String.** A quoted sequence of characters treated as one token. See
[Section 9.5](#95-strings-and-comments).

**Substitution.** Inserting a capture into a template, written as `:name`. See
[Section 7.1](#71-substitution).

**Tag (template tag).** A small instruction in a template between `{%` and
`%}`, used for conditions and loops. See
[Section 7.3](#73-template-tags).

**Template.** The "replace with" half of a rule: the text and instructions that
produce the output. See [Part 7](#7-templates).

**Token.** The smallest unit the matcher works with: a name, number, string,
operator, punctuation character, or a generated structural marker. See
[Section 9.2](#92-token-kinds).

**Trigger.** The literal token or tokens that start a rule's match. For an infix
rule, it is the operator between the operands. See
[Section 6.3](#63-the-seven-fixities).

**Variant.** See rule variant.

**Whitespace.** Spaces, tabs, and line breaks. Whitespace is not a token; it is
skipped by the lexer but preserved in output outside matches. See
[Section 9.4](#94-identifiers-numbers-operators-and-punctuation).

**`zip`.** A template-loop helper that walks several lists in parallel until
the shortest ends. See [Section 7.3.3](#733-pairwise-loops-with-zip).
