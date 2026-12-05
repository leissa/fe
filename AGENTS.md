# FE repository instructions

`fe` is a CMake-based C++23 library of reusable building blocks for language frontends: arena allocation, string interning, source locations, UTF-8 lexer/parser CRTP bases, diagnostics.
It builds as a single target, `fe` - API in `include/fe/`, implementations in `src/fe/` - and is typically consumed as a git submodule (a checkout may live under e.g. `submodules/fe`).

## Build, test, and formatting

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

The build needs the bundled `submodules/svector` and `submodules/unordered_dense`, the tests `submodules/doctest` as well. If configure or the build fails on a missing one, run `git submodule update --init --recursive` first.

Run a single test through CTest (`ctest --test-dir build -R '^Lexer$' --output-on-failure`) or the test binary (`./build/bin/fe-test --test-case=Lexer`).
`doctest_discover_tests` registers each `TEST_CASE` name verbatim, so several contain spaces: `--test-case='Lexer buffer starts'`.

Docs are optional: `cmake -S . -B build -DFE_BUILD_DOCS=ON && cmake --build build --target docs` (needs Doxygen and Graphviz `dot`).

Formatting/lint-style checks live in `.pre-commit-config.yaml` and run via `pre-commit run --all-files`: `clang-format` (see `.clang-format`) plus the whitespace/YAML hooks. There is no CMake lint target.

CI (`.github/workflows/`) builds one compiler per platform in Debug and Release - gcc-15 on Linux, Apple clang on macOS, MSVC on Windows - and runs `fe-test` under Valgrind as well as ASan/LSan/UBSan.
Each of those jobs also installs into a prefix and builds `tests/consumer` - a three-line `find_package(fe)` project that is not part of the fe build - against it, so a broken install rule fails CI instead of a downstream project.
A change is only done when it is leak- and UB-clean, not merely when `ctest` passes.

## Build options & toolchain

- **C++23** is required (`target_compile_features` in `CMakeLists.txt`).
- `FE_BUILD_DOCS` (default `OFF`): Doxygen docs.
- `BUILD_TESTING` (CTest default `ON`): builds `fe-test`, the only executable.
- `FE_INSTALL` (default: `ON` only for a top-level build): install rules plus the `fe-config` package - `find_package(fe)` then yields `fe::fe`, which is also an `ALIAS` in the build tree so both consumption modes spell the target alike. An embedded `fe` links its objects into its consumer, so it installs nothing by default; forced on, it installs headers and usage requirements but no objects. The package is `SameMinorVersion`-compatible: pre-1.0, every minor may break the API.
- `FE_USE_SYSTEM_UNORDERED_DENSE` (default `OFF`): use an installed `unordered_dense` via `find_package` instead of the bundled one; the install then ships neither its headers nor its license, and `fe-config` looks it up as a dependency.
- MSVC gets `/utf-8 /wd4146 /wd4245` and `_CTYPE_DISABLE_MACROS`. Keep new headers MSVC-clean; UTF-8 source handling is assumed.

## High-level architecture

`fe` is an `OBJECT` library on purpose: link it into exactly one shared library of yours and every other consumer resolves those symbols there instead of carrying a copy - CMake hands the objects only to whoever links `fe` directly.

The library is a few frontend-building blocks designed to be composed:

- `fe::Arena` (`arena.h`) - arena allocation, an STL allocator adapter, and arena-backed `unique_ptr` for AST-style ownership.
- `fe::Sym`/`fe::SymPool` (`sym.h`) - interned strings, compared cheaply by pointer.
- `fe::Driver` (`driver.h`) is the shared frontend context: it inherits `SymPool` and owns the `SrcMap` (`Driver::src`), the interned `Dbg`s (`Driver::dbg`), the `fe::Diag` (`Driver::diag`), and the `fe::Error` every building block reports into (`Driver::error`).
  It is not movable: the `Error` - and a `Diag` of your own - point back at it.
- `fe::Diag` (`diag.h`) owns how a diagnostic lays out: the knobs (`gutter`, `max_rows`, `max_errors`, `no_snippet`, `werror`, `loc_style` of type `Loc::Style`) plus one virtual per piece (`loc`, `header`, `snippet`, `note`, `summary`) and the `render` hook each message is formatted through.
  Adjust the knobs for the common cases; derive and `Driver::diag(std::make_unique<MyDiag>())` to lay a diagnostic out from scratch.
  An `Error::Msg` holds citation *markup*, not finished text: `Diag::render` resolves it to plain text and `CodeDiag::render` colors it, so a `render` of your own must handle the markup rather than print it raw.
- `fe::Error` (`error.h`) collects errors and warnings - each owning the notes that hang off it - and renders each with the `Snippet` its `Loc` points at.
  It is a sink, not an exception: `Error::ack`/`Error::bail` render everything and throw the text as an `Error::Bail`, which no longer points into any `Src` and may propagate past the `Driver`.
  Report into `Driver::error`; construct one of your own only for a diagnostic that must not join that sink.
- `fe::Pos`/`fe::Loc` (`loc.h`), `fe::Src`/`fe::SrcMap` (`src.h`), and `fe::Snippet` (`snippet.h`) are positions, the file text behind them, and the underlined excerpt a diagnostic prints; they are threaded through lexers, parsers, and diagnostics.
- `fe::Lexer<K, S>` (`lexer.h`) is a CRTP base handling UTF-8 decoding, character lookahead and `eol` (`\n`, `\r\n`, or EoF, for any `K`), the token's extent in `loc_` and its text via `view`/`lower`/`upper`, the `recover_utf8`/`recover_char` skips below, and default `utf8_err`/`char_err` diagnostics.
- `fe::Parser<Tok, Tag, K, S>` (`parser.h`) is a CRTP base wrapping a lexer with token lookahead, `accept`/`expect`/`eat`, `Tracker` helpers for building node spans, the anchor-based recovery below, and default `syntax_err`/`unanchored_err` diagnostics.
- `fe::Bitset` (`bitset.h`) is a growing set of bit indices; the first 64 bits live inside the `Bitset`, so small sets never allocate.
- `fe::XTrie` (`xtrie.h`) hash-conses sets of pointers - small ones as sorted arrays, large ones as paths in an [IndexedTrie](https://dl.acm.org/doi/10.1145/3808286) built on the intrusive link-cut tree of `lct.h` - so that equal sets are pointer-equal.
  A *key* trait passed as template argument tells it how to read the `gid`/`tid` of an element.
- `fe::Patricia` (`patricia.h`) hash-conses immutable sets of pointers: a *key* trait passed as template argument reads the unsigned id an element carries, and a `Set` iterates `D*` in ascending id order.
  It is a big-endian Patricia tree, except that every subtree of at most `N` elements is one sorted array rather than a chain of branches.
  The flavour follows from the size alone, so one element set has exactly one representation and equal sets are pointer-equal.
  A `Set` is a single tagged word, and an *untagged* one is the element itself, so a singleton needs no node - which is also why a one-element result must collapse back to that `Uniq` form to stay canonical.
- `fe::Ring` (`ring.h`) is the fixed-size lookahead buffer of those blueprints; `fe::Worklist` (`worklist.h`) pushes each element at most once - use it through `BFSWorklist` (over `fe::VectorQueue`) / `DFSWorklist`.

Support headers: `algo.h` (bit casts, padding, small string/range algorithms), `assert.h` (`assert`/`assert_unused`/`breakpoint`), `bimap.h` (`fe::BiMap`, a bijection kept as one `ankerl::unordered_dense::map` per direction, and `fe::BiNodeMap`, which stores each pair once in a `segmented_map` and indexes the right side by pointer), `cast.h` (checked/dynamic casts), `cli.h` (`fe::Cli`, a single-command `argc`/`argv` parser that renders its help for a terminal or as Markdown tables), `container.h` (`pop`/`lookup` helpers, `Stacklike`/`Queuelike` concepts), `dbg.h` (`fe::Dbg`, a `Loc`/`Sym` pair), `enum.h` (bit-flag enum ops), `format.h` (`ostream_formatter`, `std::format` glue), `hash.h` (`constexpr` hash combining; `StrHash` and the `StrMap`/`StrSet` it backs, with `std::string_view` lookup), `log.h` (`fe::Log`, leveled logging; its `e`/`w`/... shorthands capture the call site with `std::source_location` and take a `cite_string` like `fe::Error`), `restore.h` (`fe::Restore`, an RAII guard that restores a reference - or a getter/setter pair - at end of scope), `span.h` (`fe::Span`/`fe::View`), `term.h` (terminal/ANSI color, incl. `fe::term::ScopedMode`; also `fe::throwf`, which lives next to the markup it renders), `uint128.h` (`fe::u128`, the native `unsigned __int128` where `__SIZEOF_INT128__` says there is one and the portable `fe::UInt128` otherwise - e.g. on MSVC, or anywhere with the CMake option `FE_NO_INT128`, a PUBLIC define so that everything linking `fe` agrees, which is how to test that path; `make_u128`, the `<bit>` counterparts, `to_chars`/`from_chars`, the `_u128` literal, and `std::format` support work alike for both, while `hash.h` hashes both halves), `utf8.h` (UTF-8 decode primitives plus the ASCII ctype set below), `vector.h` (`fe::Vector`, small-buffer vector over `ankerl::svector`).

Beyond those, `src/fe/` implements `fe::dl` (`dl.h`, dynamic library loading), `fe::sys` (`sys.h`, locating and running external commands; `headless` keeps a Windows CRT failure from blocking on a dialog), and `fe::Profiler` (`profile.h`, nested wall-clock spans reported as a flat table, a tree, or Chrome Trace JSON).

`tests/lexer.cpp` is the end-to-end example of intended use: define a token type with `tag()` and `loc()`, derive a concrete lexer/parser from the CRTP bases, use `fe::Driver` for identifier interning and diagnostics, and let locations flow through tokens for error reporting.

## Key conventions

- Declare in `include/fe/` and implement in `src/fe/`; only a template, a `constexpr` function, or a one-line accessor belongs in the header. The `.cpp` list is spelled out explicitly in `CMakeLists.txt`; the headers are globbed (`CONFIGURE_DEPENDS`) into the `headers` file set, which is what installs them and puts `include/` on the include path.
- Default-constructed values are meaningful sentinels: `Tok{}` means parse failure, `Sym{}` is the empty symbol, and default `Pos`/`Loc` are invalid. `Parser::accept`/`Parser::expect` rely on this.
  `fe::Parser` is constrained on the `fe::Token` concept, which spells that out: `Tok()` is falsy and tagged `Tag::Nil` - checked at compile time when `Tok` is `constexpr`-constructible, asserted in `Parser::init` otherwise.
- `Loc::end` is **exclusive** (the byte one past the span), just like an STL iterator. `Loc::src` is a borrowed `const Src*`, so the `Src` must outlive the `Loc`; a `SrcMap` owns one for you.
- `Loc` is kept at two machine words (`static_assert` in `loc.h`) so it stays a value passed in registers - do not grow it.
- `SrcMap` interns paths under `SrcMap::key` (absolute, symlink-free, normalized), so one file yields exactly one `Src`. That is what lets `Loc` compare files by pointer - do not hand a `Loc` a `Src` that some other `SrcMap` (or nobody) owns.
- A `Loc` renders itself: `operator<<`/`std::format` spell out `path:row:col-row:col` via `Loc::src`, falling back to `path@begin-end` when it has no `Src` or the offsets do not resolve within it. Diagnostics just pass the `Loc`.
- Create non-empty symbols through `SymPool::sym`/`Driver::sym`, not by constructing `Sym` manually. Use the `SymMap`/`SymSet` aliases rather than concrete hash container types. Hash containers are `ankerl::unordered_dense` directly; a hasher built on `fe::hash_combine` declares `using is_avalanching = void;` so ankerl does not mix it again.
- Classify characters with `fe::utf8`'s `constexpr`, locale-independent ASCII ctype (`isalpha`, `isdigit`, `isspace`, `tolower`, ... plus the `isrange`/`isodigit`/`isbdigit`/`any` predicate factories) - never `<cctype>`, which is locale-dependent and whose MSVC macros are disabled. They take a `char32_t` and are safe on `utf8::EoF`/`utf8::Invalid`.
- Diagnostics go through `fe::Error::{e,w,n}` - an error, a warning, and a note hanging off whichever came last - reached via the `error()` the lexer/parser blueprints provide. Follow that pattern rather than inventing separate reporting helpers.
- Put a `` `citation` `` in backticks: `fe::Diag` colors what they enclose and drops them, or keeps them verbatim without color. Escape a literal one as `` \` `` (and a literal backslash as `\\`).
- Only the *format string* is markup. `fe::Error` escapes the backticks of every argument, so a symbol, path, or token containing one cannot break the highlighting. Markup is a type: `fe::cite_string` is a format string, `fe::Cited` an owning fragment (what `fe::format_cite` yields - pass it straight back in), and `fe::Cite` a borrowed one, which is how a markup *parameter* is spelled. A literal and a `Cited` convert to `Cite` implicitly; runtime text must spell `Cite(s)`.
- That convention lives in `term.h`, not in the diagnostics: `term::render_cite` renders it, `term::escape_cite`/`escape_cite_to` escape data into it, and `term::cite_string`/`term::format_cite`/`term::Cite`/`term::Cited` produce it (`error.h` re-exports those four as `fe::`). Splice data into a message with `format_cite`, never `std::format` - that is how `fe::Cli`, `fe::Log`, and `fe::throwf` stay consistent with `fe::Error`.
- `fe::throwf` takes a `cite_string` and renders it *at the throw*, so its `what()` is finished text like `Error::Bail`'s - never markup a generic `catch` would print raw. It lives in `term.h` rather than `assert.h` because the latter is included by `term.h`.
- `Cli::help` and `Cli::markdown` must read that grammar through the same `term::detail::tick`/`escape` primitives, or the terminal help and the generated manual drift apart.
- A note attaches to the error or warning that precedes it. `Error::note` without a `Loc` renders as a `= note:` continuation; with a `Loc` it points somewhere else and gets a header line and snippet of its own - and is dropped when that `Loc` overlaps the primary one and thus points nowhere new.
- `Error::report` streams and claims everything, `Error::bail` always throws an `Error::Bail`, and `Error::ack` bails on errors and merely reports warnings. Build and throw one diagnostic in a single expression: `Error(driver).error(...).note(...).bail()`.
- Keep `Driver` free of virtual functions; `Driver::diag` is where a consumer plugs in behavior of its own.
- A vtable is a *data* symbol, and Windows resolves one exported from a shared library only through `__declspec(dllimport)` - without it the linker silently binds it to a call thunk and the first virtual dispatch jumps into hyperspace. Hence `FE_API` on `fe::Diag` - `generate_export_header` generates that macro into `fe/api.h` - and hence the `Driver` ctor lives in `src/fe/driver.cpp`: nothing must emit `fe::Diag`'s vtable into a consumer's shared library. Annotate any further polymorphic type on that boundary the same way.
- If a type already has `operator<<`, expose it to `std::format` with `template<> struct std::formatter<T> : fe::ostream_formatter {};`.
- A derived lexer/parser that is itself a template has a dependent base, so it pulls the helpers it uses into scope with `using` declarations, as `tests/lexer.cpp` does; a non-template one (like Let's) needs neither those nor `this->`.

## Lexer contract

The derived class `S` must provide `fe::Driver& driver()` **publicly** - the default diagnostics go to its `Driver::error`.
That is `fe::Diagnosable`: a named concept is checked in its own context, so a private `driver()` plus a `friend` makes it false for everyone but the base - which is an ODR trap, not a supported spelling.
An `S` that "overrides" `next` must still yield the code point it consumed; that one is checked by an inline `requires` in `Lexer::next_`, since `Lexer::next` is protected and no named concept could see it from outside.
`Diagnosable` is `static_assert`ed in the default diagnostics rather than on the class template, because `S` is still incomplete while that base is instantiated; `K >= 1` *is* a constraint on the class.
`accept`/`accept_while` take a `std::predicate<char32_t>`, so a stray integer picks the `char32_t` overload instead of silently deducing one.

Both of those come with a default implementation `S` may replace:

- `fe::Error& utf8_err()` - `Lexer::recover_utf8` discarded the malformed bytes at `loc_`.
- `fe::Error& char_err(char32_t)` - `Lexer::recover_char` discarded that character at `loc_`.

Each yields the `Error` it reported into, so an override - or a caller - can chain a `note` onto it.

`Lexer::start` opens a token, `Lexer::view` is its text (a `string_view` into the buffer, since `loc_` already *is* the token; `lower`/`upper` case-fold it for a case-insensitive language like SQL or FORTRAN).

Recovery is a skip: `recover_utf8` swallows a whole run of malformed UTF-8 and reports it once - check it *before* your token dispatch, since `utf8::Invalid` is no code point and matches no rule of yours - and `recover_char` swallows the one character nothing else matched, so it belongs at the very end of your dispatch (never at `utf8::EoF`, or the lexer spins).
Both want `Lexer::start` to have run, so `loc_` spans exactly what was discarded.

## Parser contract

The derived class `S` must provide, **publicly** (for the reason given under the Lexer contract):

- `Lexer& lexer()` - where `Parser::lex` pulls the next token from; that is `fe::Lexable`.
- `fe::Driver& driver()` - the default diagnostics go to its `Driver::error`; that is `fe::Diagnosable`.

`Lexable` is `static_assert`ed in `Parser::init` and `Diagnosable` in the default diagnostics, not on the class template - `S` is still incomplete while the base is instantiated.
The class template is constrained on what it can see: `fe::Token<Tok, Tag>` and `K >= 1`.
A default diagnostic additionally asserts `fe::Formattable` for the type it prints, and `tag2str_` asks for `Tok::tag2str` or a `std::formatter` for the `Tag`.

Its constructor must call `Parser::init()` to fill the lookahead, *after* its lexer member is constructed.

Both diagnostics come with a default implementation `S` may replace:

- `fe::Error& syntax_err(Parser::Expected what, Cite ctxt, Tok got = {})` - `what` was expected but `got` showed up; an empty `got` means `Parser::ahead`.
  `Expected` converts from a `Tag` as well as from markup and keeps both: `Expected::tag` holds the `Tag` (`Tag::Nil` otherwise), so an override can key off a particular token, and `Expected::what` is the rendered markup either way.
  It notes the opening token by itself when `what` is anchored, so do not hand-roll that note.
  `ctxt` is markup, so an override forwards it as-is - do not wrap or escape it again.
- `fe::Error& unanchored_err(Tok, Loc, size_t n, Cite ctxt)` - `Parser::recover` discarded a run of `n` tokens starting with that one and spanning that `Loc`.

Each yields the `Error` it reported into, so an override - or a caller - can chain a `note` onto it.
The Parser dispatches through `S`, so a declaration there wins.
Both hooks are deliberately one name with one signature: a customization point that is an overload *set* would be hidden wholesale by a declaration in `S`, forcing every consumer to write `using Super::...` - keep it that way when adding one.

Error recovery is anchor-based: an *anchor* is a `Tag` an enclosing context is still waiting for.
`Parser::anchor(l_tok, r_tag)` returns an RAII `ScopedAnchor` that pushes an `Anchor` - `l_tok` opened the context, `r_tag` is what it waits for - for the scope; `expect` `r_tag` yourself at the end of it.
On a missing `r_tag` the default `syntax_err` notes `l_tok`, so a `)` that never came points back at its `(` with no `syntax_err` of your own; `Parser::find_anchor(r_tag)` hands that anchor to an override that wants it.
`Parser::recover` then discards only tokens that are *not* anchored, so a nested parser bails out instead of swallowing a token its caller needs.
It reports one `unanchored_err` per run rather than per token, so the diagnostic that sent it recovering stays the first thing the user reads.
Prefer this over hand-rolled skip loops, and keep `expect` context strings noun phrases ("parenthesized expression"): they end up inside the message `syntax_err` builds.
`expect` has a `cite_string` overload; use it instead of formatting the context yourself - its arguments are escaped as data.

## Comments

Comments are scarce. The default is **no comment**.

Comment only when the code itself cannot reasonably express the information.

- Doxygen comments (`///`, `/** ... */`) on the public API in `include/fe/` are documentation, not commentary: they are expected and exempt from the rules below.
- Comment **why**, not what the code does.
- Prefer a better name, structure, or API over a comment.
- Keep comments to **one short sentence**, normally one line.
- When a comment spans multiple lines, use **one complete sentence per line**. Do not wrap a single sentence across multiple lines merely to fit a line-length limit.
- A comment should convey one fact only: an invariant, non-obvious constraint, algorithmic reason, or important external reference.
- Do not explain the implementation, summarize a function, or provide a narrative of its control flow.
- Match the comment density and brevity of the surrounding code. **Never increase comment density.**
- Do not add documentation-style prose, introductions, conclusions, or motivational/explanatory language.
- Do not use rhetorical contrasts such as `"X" -> "Y"`, `"instead of X"`, or `"from X to Y"` to explain an optimization.
- Do not add comments describing the change itself ("now handles X", "renamed from Y"); that belongs in the commit message.
- Do not add banner or section-header comments.
- Do not add a comment if deleting it would leave the code equally correct and understandable.
- A comment that restates the code is worse than no comment:
  ```cpp
  vec.push_back(x); // BAD: "put x into the vector"
  ```

**Hard limit:** Do not write multi-line comments unless the user explicitly asks for documentation or the comment is required to document a non-obvious invariant that cannot be stated briefly.

Before adding a comment, ask:
1. Is this information necessary?
2. Is it already apparent from the code or names?
3. Can it be expressed in one short sentence?
If the answer to 1 or 3 is no, do not add the comment.
