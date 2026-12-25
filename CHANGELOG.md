# moo changelog

## Unreleased

Added:

- a work budget, `lua_Callbacks::workremaining`, in builds with `MOO_WORK_BUDGET` (off by default);
- `moo_statedigest` and `moo_statedigest_deletedkeys` (`moo.h`): a 64 bit digest of a VM that is not running, for a
  host that records a run and checks its replay;

Fixes:

- in an AddressSanitizer build with its own allocator, the VM no longer gives back a page with blocks still poisoned,
  which reported a use-after-poison when the host used the bytes again (inherited from Luau);
- in a `LUA_USE_LONGJMP` build, an error part way through a constant table in `luau_load` leaked a temporary array
  (inherited from Luau);
- the vendored `fixed` is v1.7.0, and every build defines `FIX_REQUIRE_CONSTANT`, so `FIX` of a variable does not
  compile; no result changes;
- `moo-analyze` no longer corrupts its heap when it checks on several threads: every check wrote its module's name into
  one shared `InternalErrorReporter` (inherited from Luau), so each now has its own copy;
- `moo_numformat` refuses a precision above 100 instead of writing past its buffers.

Zero floating point (docs/DESIGN.md, "Zero floating point"). Breaking C API changes:

- the boundary takes IEEE-754 bit patterns: `moo_fromdoublebits`, `moo_fromfloatbits`, `moo_todoublebits` and
  `moo_tofloatbits` replace `moo_fromdouble`, `moo_fromfloat`, `moo_todouble` and `moo_tofloat`;
- `lua_clock` is removed, with `VM/src/lperf.cpp` and Luau's GC metrics;
- the float vector is removed: `lua_userdatadirectfield_setvector`, `luau_set_compile_constant_vector(d)` and
  `setCompileConstantVector(d)`; `LUAU_VECTOR_DOUBLE` is a configure error;
- `luau_set_compile_constant_number(double)` and `setCompileConstantNumber(double)` become
  `luau_set_compile_constant_numberraw(int64_t)` and `setCompileConstantNumberRaw(int64_t)`;
- `AstExprConstantNumber` holds only `rawValue`; `BytecodeBuilder::addConstantNumber(double)` and
  `mooNumberFromDouble` are removed;
- `Luau::TimeTrace::getClock()` (double seconds) is `getClockNanoseconds()`; the analyzer's double clock is in
  `Analysis/include/Luau/AnalysisClock.h`.

Text a tool sees changes where it printed a double; each now prints moo's shortest decimal that reads back to the raw
value (`moo_format.h`):

- the pretty printer spells a number node by that formatter (`8.2`, not `8.1999999999999993`; `1e-5` prints as `0.00002`,
  `2.5e-5` as `0.00003`), and never writes `1e500` or `0/0`, since a number has no infinity or NaN;
- the analyzer's AST JSON encoder writes `"value"` by the same formatter: `8.2`, not `8.1999999999999993`, and never
  `Infinity`, `-Infinity` or `NaN`;
- the linter's "For loop ends at %s instead of %s" message prints both numbers by the same formatter (it was `%g`; for
  short values the text is the same, for long ones it is exact where `%g` rounded to six digits);
- `DumpCFG` prints a number constant by the same formatter (it used `std::to_string`, so `1.5` was `1.500000`).

The compiler's output is unchanged.

`extern/fixed` moves to fixed main after #74: the square-root seed is integer, so `FIX_SQRT_SEED`, the last floating
point in moo's built code, is gone. Every result is bit-identical (the frozen determinism hashes hold).

Hostile input:

- `bit32` shifts, rotates and fields take any integer: `bit32.extract(1, 4294967296, 1)` with constant arguments was
  folded to field 0 and is refused now, and -2147483648 and 2147483647 no longer overflow a signed integer;
- a declaration file with a broken character after `declare`, `extern` or `type` is a parse error; it crashed the parser;
- an attribute list in a declaration or a type (`declare x: @[checked] () -> ()`) no longer crashes the parser when it stores
  the concrete syntax tree;
- `utf8` refuses a lead byte that asks for more than three more bytes before it shifts by it.

## v1.4.0 — 2026-11-27

Cut from 9b6b3084f655fd546e13cfca4ffad5f74c2e66b9. 12 pull requests since v1.3.0.

Dogfood gate waived: moo is a language runtime, not a nova tool: it has no nova CLI reference or dogfood receipts, and no sprint spend store or provider spend

Spend gate waived: moo is a language runtime, not a nova tool: it has no nova CLI reference or dogfood receipts, and no sprint spend store or provider spend (window 2026-10-28T00:00:00Z..2026-11-27T17:26:19Z)
- unread: --spend-store <addr> names no sprint store, so the recorded spend cannot be read

- #64 changelog: the v1.3.0 cut record
- #65 ci: ci on every pull request (sprint bases included)
- #66 roadmap: layer 3c, layer 3d and the 32-bit targets, from the Virtual Go plans
- #69 targets-32: moo on wasm32, bit-identical to 64-bit (canonical sizes, 64-bit pacing, node in CI)
- #76 moo_format: size putUint's destination for any uint64_t
- #75 roadmap: record the moo-analyze worker-thread memory corruption
  - members: #76
- #67 layer 3c N1: vec2, mat3, plane, aabb and fix30 values, and the ValueKeys model
- #68 layer 3d W4: exact text for Q112.16 and Q32.32 raws (moo_fixtext.h)
- #70 layer 3c N5: the rest of fixed's functions on number, vec3, quat and transform
  - members: #420, #421, #510, #511
- #71 layer 3d W1: wide, poswide, worldtransformwide, aabbwide and time values
  - members: #67, #68
- #72 layer 3c N2+N3: narrow-type operators, components, libraries and analyzer types
  - members: #510, #511, #570, #571, #67, #68, #70
- #77 release readiness for v1.4.0: version and CHANGELOG

## v1.4.0

New value types for Virtual Go's wide-world and time plan, the rest of fixed's functions, and moo
on wasm32 bit-identical to 64-bit. Ten new value kinds (five narrow, five wide/time), each an
immutable GC leaf with raw-bit equality and pinned key hashes. Determinism hashes are re-cut by
name (new interned type and function names shift creation numbers and `global_State` grows); no
arithmetic result on an existing type moves. `moo --version` prints `moo 1.4.0 (Luau 0.741)`.

### Added

- Layer 3c, narrow types (#67, #72): `vec2`, `mat3`, `plane`, `aabb` and `fix30` values, their
  component reads, mat3 operators, the `vec2`, `mat3`, `plane`, `aabb` and `fix30` libraries and
  `quat.frommatrix`, with analyzer types. `tla/ValueKeys.tla` models table keys for the new kinds.
- Layer 3c, the rest of fixed's functions (#70): 51 functions on number, vec3, quat and
  transform, each one fixed call, checked against fixed's C (92 functions and operators with #72,
  zero mismatches).
- Layer 3d W1 (#71): `wide`, `poswide`, `worldtransformwide`, `aabbwide` and `time` values, with
  `type` names and literal-form `tostring`. Their operators are not in this release.
- Layer 3d W4 (#68): `moo_fixtext.h`, exact shortest round-trip text for Q112.16 and Q32.32 raws.
- 32-bit targets (#69): every allocation size is the 64-bit size and GC pacing is 64-bit on every
  target, so moo on wasm32 (Emscripten, under node) is bit-identical to 64-bit; a wasm32 CI job.
  The host-visible allocation stream is pinned in `tests/determinism/alloc.txt`.

### Fixed

- `moo_format.h`: `putUint`'s destination is sized for any uint64, which GCC 15 refused under
  `-Werror` (#76).

### Other

- CI runs on every pull request, sprint bases included (#65).
- Known defect recorded: `moo-analyze` can corrupt its heap on its default worker threads; `-j1`
  avoids it (#75, `docs/defects/moo-analyze-worker-threads.md`).

## v1.3.0 — 2026-10-28

Cut from f60f0239f41c6c0a827ecee44a7f9539c5798068. 3 pull requests since v1.2.1.

Dogfood gate waived: moo is a language runtime, not a nova tool: it has no nova CLI reference or dogfood receipts, and no sprint spend store or provider spend

Spend gate waived: moo is a language runtime, not a nova tool: it has no nova CLI reference or dogfood receipts, and no sprint spend store or provider spend (window 2026-10-28T00:00:00Z..2026-10-28T02:05:55Z)
- unread: --spend-store <addr> names no sprint store, so the recorded spend cannot be read

- #61 changelog: the v1.2.1 cut record
- #62 layer 3b: expression-temporary reuse for vec3, quat and transform
- #63 release readiness for v1.3.0: version and CHANGELOG

## v1.3.0

Expression-temporary reuse for vec3, quat and transform: the last open row of the roadmap. An
arithmetic op whose operand is a temporary another arithmetic op of the same expression produced
writes its result into that object instead of allocating one, so `acc + a*s - b + b*2` makes two
objects where it made five. Results are bit-identical; only allocation changes. Compiled bytecode
changes: moo bytecode version 2, and every compile pin is re-pinned. Version 1 bytecode still loads.
`moo --version` prints `moo 1.3.0 (Luau 0.741)`. Pull request #62.

### Added

- Eight opcodes after upstream's last, `ADDTB`/`ADDTC`, `SUBTB`/`SUBTC`, `MULTB`/`MULTC`, `MULKTB`
  and `MINUST`: the compiler emits them at `-O1` and `-O2` for `+`, `-`, `*` and unary `-` (and
  `+=`, `-=`, `*=`) when the left (B) or right (C) operand is an expression temporary
  (`Compiler/src/MooTempReuse.h`); `-O0` emits none. Numbers take the same fast path as before.
- The VM writes a vec3, quat or transform result into the temporary's object when it is of the
  result's type and was created after the fence (`global_State::mootempfence`), which moves to the
  creation counter after every metamethod call, interrupt, debug hook, destructor run, allocation
  callback and resume, so nothing the program or the host could have seen is ever written
  (`VM/src/moo_tempreuse.h`). `sizeof(global_State)` is unchanged. A cold review found the
  allocation callback missing from that list, with a host that keeps a temporary from inside it;
  it is in the list and in the tests.
- `tla/TempReuse.tla` models the fence, with three plants that each break `NoVisibleMutation`;
  `tests/moo/tempreuse.test.cpp` and `tests/conformance/moo/spec/tempreuse.luau` pin the counts,
  every opcode, every fence site, every must-not-reuse form and 1024 seeded programs bit-identical
  at `-O0`, `-O1` and `-O2` (51608 objects at `-O0`, 27882 at `-O1`).
- `bench/moo/tempreuse.py`: on the studio (M3 Ultra, an indication), `expr` 0.110 s to 0.066 s,
  particles 0.130 s to 0.093 s, quat and transform chains 0.302 s to 0.249 s, the number control
  unchanged.

### Changed

- moo bytecode version 2 (`LBC_MOO_VERSION_TARGET`); an unknown version is
  `moo bytecode version mismatch (expected [1..2], got N)`.
- `tests/determinism/bytecode.txt` and `bytecode-checked.txt` are re-pinned: every compile's first
  byte is the new version, and chained arithmetic compiles to the marked opcodes. The determinism
  suite's hashes (`tests/determinism/expected.txt`) hold.

## v1.2.1 — 2026-10-28

Cut from 7c0ff3e83d8e7f4a71f4b06c9530862197271d41. 3 pull requests since v1.2.0.

Dogfood gate waived: moo is a language runtime, not a nova tool: it has no nova CLI reference or dogfood receipts, and no sprint spend store or provider spend

Spend gate waived: moo is a language runtime, not a nova tool: it has no nova CLI reference or dogfood receipts, and no sprint spend store or provider spend (window 2026-10-27T00:00:00Z..2026-10-28T01:10:17Z)
- unread: --spend-store <addr> names no sprint store, so the recorded spend cannot be read

- #58 changelog: the v1.2.0 cut record
- #59 Re-vendor fixed 8dda4fc; Windows -Werror; TableShape on raw values; error-text pins
- #60 release readiness for v1.2.1: version and CHANGELOG

## v1.2.1

A point release on the stable v1.2 line: every build on every platform compiles with warnings as
errors, including Windows MSVC and clang-cl; fixed moves to v1.5.0 and fixed3d with it; the
determinism gates also pin the text of compile errors. Compiled bytecode is unchanged from v1.2.0.
`moo --version` prints `moo 1.2.1 (Luau 0.741)`. Pull request #59.

### Fixed

- clang-cl builds with floating-point contraction off: it ignored a bare `-ffp-contract=off`
  (`-Wunknown-argument`) and CMake gave it no flag at all outside `Moo.Fixed`; it takes
  `/clang:-ffp-contract=off` for every target.
- `extern/fixed` moves to fixed v1.5.0 (`8dda4fc`, fixed #66): every unsigned negation is spelled
  `(T)0 - x`, so MSVC builds it without C4146, and the Windows `INT128_MIN / 1` divide is defined.
  The arithmetic is unchanged everywhere else: the math oracle and the determinism pins hold.
  `tools/moo-fixed3d-compare.sh` pins fixed3d `ae0e52d` (fixed3d #111), which vendors the same
  fixed.
- The compiler's table-size hint (`TableShape.cpp`) reads constant indices and `for` bounds as raw
  Q48.16 values; the compiler has no double on a moo number path. The bytecode is unchanged: every
  compile-determinism pin holds, release and checked.

### CI

- The per-PR Windows job builds with `-DLUAU_WERROR=ON` (MSVC `/WX`), and so do the nightly's
  `windows-msvc` and `windows-clang-cl` jobs. `LUAU_MAYBE_UNUSED` is `__attribute__((unused))` under
  clang-cl, and six type tests in `CostModel.cpp` and `Types.cpp` no longer bind unused variables.
- The compile-determinism pins hash a failing compile's error text (`error-<hash>`, not `error`),
  and the corpus has a script the compiler, not the parser, refuses. `moo-check-compile.py` fails on
  a pin file with no pins. DESIGN.md and DETERMINISM.md say bytecode is identical within one build
  mode: a checked build does not fold saturating constants.

## v1.2.0 — 2026-10-27

Cut from 31ce1d4d9b6ce663fc109c6ba4ff61dce8db3b7f. 4 pull requests since v1.0.2.

Dogfood gate waived: moo is a language runtime, not a nova tool: it has no nova CLI reference or dogfood receipts, and no sprint spend store or provider spend

Spend gate waived: moo is a language runtime, not a nova tool: it has no nova CLI reference or dogfood receipts, and no sprint spend store or provider spend (window 2026-10-27T00:00:00Z..2026-10-27T23:02:46Z)
- unread: --spend-store <addr> names no sprint store, so the recorded spend cannot be read

- #54 changelog: the v1.0.2 cut record
- #55 No double reaches a moo number; one link per library on macOS; cache outages non-fatal
- #56 The compiler is deterministic: export order, and a determinism gate on every check-in
- #57 release readiness for v1.2.0: version and CHANGELOG

## v1.2.0

**This is the stable release: use v1.2.0, not v1.0.x.** The compiler is deterministic: the same
source compiles to the same bytecode on every machine and every run, within one build mode, and
every CI job and every nightly checks it. v1.0.x could compile a module that exports more than one
function or class differently from run to run. Modules that
export more than one function or class compile to different bytecode than in v1.0.x, once; it is
stable from here. `moo --version` prints `moo 1.2.0 (Luau 0.741)`. Pull requests #54 to #56.

### Fixed

- The compiler is deterministic again for modules that export functions or classes: the export
  table's stores followed the addresses of the AST nodes (a pointer-keyed hash set), so one
  module could compile to different bytecode from run to run. They follow source order
  (docs/DETERMINISM.md, 25). Upstream Luau 0.744 has the same loop.
- The compiler's loop unroller computes the trip count and each unrolled index with `moo_number.h` on
  the raw Q48.16 value; no double reaches a moo number in the compiler or the bytecode passes. The
  unrolled code is unchanged: the bounds it admits are integers within 32767, where the double path
  was exact. SCCP's unreachable `asNumber` fallback returns raw 0, not `0.0` (MSVC C4244).
- The determinism suite hashes a number as its raw Q48.16 bits, not that integer converted to a
  double (MSVC C4244); the seven state hashes are re-pinned and every effects hash held.

### CI

- Every CI job checks that the compiler is deterministic: Moo.Test compiles each conformance,
  spec and determinism script at `-O0..2` x `-g0..2` ten times with the heap disturbed between
  compiles, and reproduces the pins in `tests/determinism/bytecode.txt`;
  `tools/moo-check-compile.py` runs `moo-compile` against the same pins in separate processes,
  directories and locales. The nightly adds 4000 generated programs per platform, a cross-platform
  hash comparison, Valgrind memcheck, `MALLOC_PERTURB_` and `MallocScribble`.
- Each static library is on a macOS link line once (CMake policy CMP0156; the test targets link
  `Luau.Bytecode` through `Luau.Compiler`), and the macOS job fails on any linker warning
  (`-Wl,-fatal_warnings`).
- A compiler cache outage no longer fails a job: `tools/moo-ci-sccache.sh` builds without sccache
  when its server cannot start (as when the GitHub Actions cache answered HTTP 503), and
  `SCCACHE_IGNORE_SERVER_IO_ERROR=1` covers a server lost mid-build. Compile and test failures
  still fail the job.

## v1.0.2 — 2026-10-27

Cut from c562d2e574fe4de1a647a8e4a719ab319f969749. 3 pull requests since v1.0.1.

Dogfood gate waived: moo is a language runtime, not a nova tool: it has no nova CLI reference or dogfood receipts, and no sprint spend store or provider spend

Spend gate waived: moo is a language runtime, not a nova tool: it has no nova CLI reference or dogfood receipts, and no sprint spend store or provider spend (window 2026-10-27T00:00:00Z..2026-10-27T18:58:28Z)
- unread: --spend-store <addr> names no sprint store, so the recorded spend cannot be read

- #51 changelog: the v1.0.1 cut record
- #52 conformance asserts the overflow edge per build; CI on macOS and Windows
- #53 release readiness for v1.0.2: version and CHANGELOG

## v1.0.2

A point release: the conformance suite asserts the overflow edge in both builds again, and pull
requests build and test on macOS and Windows as well as Linux. No change to the VM, compiler or
libraries. `moo --version` prints `moo 1.0.2 (Luau 0.741)`. Pull requests #51 and #52.

### Fixed

- Four upstream conformance scripts assert the overflow edge again instead of avoiding it: the
  `10^33` table key (`attrib.luau`), `math.huge * 2` (`math.luau`), the `math.pow(2, i)` loop to
  50 (`tables.luau`) and the depth-2000 sums (`pcall.luau`). Release asserts the saturated
  `math.huge`; a checked build asserts the named `number overflow in '<op>'`. The conformance
  runner gives every script the test-only global `moocheckedbuild`; there is no new API.

### CI

- Pull requests run Moo.Test and Luau.Conformance on macOS (`macos-latest`, clang,
  `-DLUAU_WERROR=ON`) and Windows (`windows-latest`, MSVC), built with sccache like the Linux
  jobs. The nightly is unchanged.

## v1.0.1 — 2026-10-27

Cut from f34ee8a0093a40292379a00af0f4347056909b06. 8 pull requests since v1.0.0.

Dogfood gate waived: moo is a language runtime, not a nova tool: it has no nova CLI reference or dogfood receipts, and no sprint spend store or provider spend

Spend gate waived: moo is a language runtime, not a nova tool: it has no nova CLI reference or dogfood receipts, and no sprint spend store or provider spend (window 2026-10-25T00:00:00Z..2026-10-27T17:50:56Z)
- unread: --spend-store <addr> names no sprint store, so the recorded spend cannot be read

- #43 changelog: the v1.0.0 cut record
- #44 docs: replace the logo with the terminal cow
- #45 Clean up moo's own source: one definition per rule, terse current-state comments
- #46 tests, docs: organise moo's tests and design records by subject
- #47 ^ raises the same errors as math.pow
- #48 Every build configuration green; CI runs checked and gcc -Werror
- #49 Sccp: refuse a saturating fold in a checked build, as mooFold does
- #50 release readiness for v1.0.1: version and CHANGELOG

## v1.0.1

A point release of fixes after v1.0.0: `^` raises the same errors as `math.pow`, every build
configuration is green, and the bytecode-graph constant propagation never folds a value a checked
build raises for. moo's own source and tests are reorganised with no change in behaviour.
`moo --version` prints `moo 1.0.1 (Luau 0.741)`. Pull requests #44 to #49.

### Fixed

- `^` now raises the same errors as `math.pow`. `0 ^ n` for any `n < 0`, integer or fractional, is
  `division by zero` (before, `0 ^ -0.5` and `math.pow(0, -0.5)` were 0); a negative base with a fractional exponent is `pow of a negative number to a fractional
  power`; a power that saturates is `number overflow in '^'` in a checked build and saturates in
  release. Before, the operator returned 0 or the saturated value with no error. The operator,
  `math.pow` and its fastcall share one definition (`moo_numpow`) and one error helper
  (`moo_numpowerror`), so a fractional power that saturates now raises in a checked
  `math.pow` too (#47).
- Every build configuration is green: a checked build (`MOO_OVERFLOW_ERRORS=ON`) passes Moo.Test
  and the conformance suite, whose tests now assert the release value in release and the named
  overflow error in a checked build; gcc builds with `-DLUAU_WERROR=ON`; and
  `tools/moo-check-skips.sh` passes, every upstream `#if 0` case naming its reason. Pull requests
  run a checked job and a gcc `-Werror` job, and the nightly gcc build uses `-Werror` (#48).
- The bytecode-graph constant propagation (`Sccp.h` `evaluateNumberBinaryOp`) no longer folds
  `+ - * / //` to a saturated value in a checked build; it refuses the fold, as the compiler's
  constant folding does, so the VM raises `number overflow`. Only the JIT inliner calls it, and
  moo compiles that out, so no released program was affected (#49).

### Source cleanup

- moo's own source has one definition per rule and terse comments that state the current
  behaviour; behaviour is bit-identical. `moo_numfloorquot` is the one floor quotient,
  `moo_nummulwide` the one rounded 128-bit product, and `moo_numfromfloat` the one float
  conversion; `vec3`, `quat` and `transform` share their check, push and payload helpers and call
  fixed's transform functions directly (#45).

### Tests and design records by subject

- moo's own tests are organised by subject instead of by the work card that added them:
  `tests/moo/<subject>.test.cpp` (doctest suite `<subject>`) and
  `tests/conformance/moo/spec/<subject>.luau`, for `number`, `literals`, `boundary`, `buffer`,
  `bytecode`, `compiler`, `removed`, `format`, `math`, `math_oracle`, `pow`, `oracle`,
  `differential`, `vec3`, `quat`, `transform`, `gc`, `geometry_oracle`, `coroutines`, `errors`
  and `upstream`. 50 test files become 21 and 42 scripts become 20; test case names say the
  behaviour (`PowIntCertainEverywhere`, `BytecodeRefusesLuauByName`), never the card. Every check
  still runs; three cases that repeated another case are gone (docs/DESIGN.md "Tests" lists the subjects and how to
  run the wider checks).
- The per-card design notes of layers 3 to 5 move to `docs/history/`. `docs/DESIGN.md` now
  states the current behaviour they specified: the bytecode refusals, the compiler's folding
  limits, the exact-integer and boundary error texts, the math library's definitions, constants
  and asserted error bounds, `moo_pow_int`'s proof, the vec3/quat/transform key hash, and how the
  `^` operator behaves today (#46).

### Docs

- The README's logo is the terminal cow (#44).

## v1.0.0 — 2026-10-25

Cut from 93bf57c8fee1e213df6c28ac2df29a9985178119. 0 pull requests since this repository's first commit.

Dogfood gate waived: moo is a language runtime, not a nova tool: it has no nova CLI reference or dogfood receipts, and no sprint spend store or provider spend

Spend gate waived: moo is a language runtime, not a nova tool: it has no nova CLI reference or dogfood receipts, and no sprint spend store or provider spend (window 2026-10-17T00:00:00Z..2026-10-25T16:05:17Z)
- unread: --spend-store <addr> names no sprint store, so the recorded spend cannot be read

- no pull request merged since the previous tag

## v1.0.0

The first release of moo: Luau 0.741 made deterministic, with `number` as Q48.16 fixed point.
`moo --version` prints `moo 1.0.0 (Luau 0.741)`; the C API has `MOO_VERSION` in
`VM/include/moo.h`. The release tool's record of this cut lists pull requests between tags, so
for this first tag it lists none; the pull requests are named below.

### Determinism without numbers (layers 1 and 2)

- Objects hash by a per-VM creation number, not their address; `tostring` of a table, function,
  userdata or thread prints its type and that number, such as `table: #123` (#2).
- The GC is paced by allocated bytes and reads no clock; `tools/moo-check-no-clock.sh` refuses a
  clock, `getenv` or the C random generator in the VM archive (#3).
- Userdata destructors run in creation order at the end of the GC step that found them dead,
  modelled in `tla/DestructorQueue.tla` (#4).
- The `os` library is removed; `math.random` starts from a constant seed unless the host calls
  `moo_setrandomseed`; native code generation and the JIT bytecode inliner are excluded from the
  build (#1, #9, #15).
- The determinism suite (`tests/Determinism.test.cpp`) runs adversarial programs and compares
  pinned state and effect hashes (#5).

### `number` is Q48.16 fixed point (layer 3)

- `number` is the raw `fixed_t` of [fixed](https://github.com/mas-bandwidth/fixed), vendored
  under `extern/fixed` at `4a70c64` and checked against its pin in CI (#7, #11, #40).
- Overflow saturates; checked builds raise `number overflow in '<op>'` (#8, #21). Division by
  zero is an error; there is no NaN or infinity.
- Decimal literals round once to the nearest value, ties to even, and a literal out of range is
  a compile error; the compiler and the bytecode carry raw Q48.16 constants in a moo bytecode
  version, and Luau bytecode is refused (#12, #19).
- Numeric `for` trip counts are exact (#13); `tostring`, `tonumber` and `string.format` are
  exact and use no libc (#14).
- Integer arguments must be integer-valued; floats exist only at the C API boundary and in
  `buffer` and `string.pack` float formats, converted by one exact rule (#8, #31).
- Luau's float `vector` type is removed (#31). The experimental `integer` library is not
  opened and the analyzer has no `integer`; the type tag and its C API functions stay in
  `lua.h` to keep upstream merges small.
- The layer 3 oracle checks every number operator bit for bit against fixed's C (#17).

### The math library on fixed point (layer 4)

- Every `math` function and `^` are computed in fixed point with no libm (#23, #25, #31). The
  compiler never folds a `math` call; `^` with an integer exponent folds through the same
  `moo_pow_int` the VM runs.
- The CORE-MATH oracle measures each function's error against the correctly rounded result
  (#24, #31).

### Conformance (layer 5)

- Luau's own suites (`Luau.Conformance`, `Luau.UnitTest`, `Luau.CLI.Test`) run with every case
  moo skips or moves giving its `moo:` reason (`tools/moo-check-skips.sh`); the determinism suite's hashes match on Linux gcc and clang,
  macOS arm64 and Windows MSVC and clang-cl in the nightly (#10, #31).
- Error messages and tracebacks are pinned byte for byte; adversarial coroutine programs, and the
  coroutine TLA+ model `tla/Coroutines.tla` (#31, #39).

### vec3, quat and transform (layer 3b)

- `vec3`, `quat` and `transform` are immutable fixed-point value types with operators,
  libraries (`vec3.dot`, `cross`, `length`, `normalize`; `quat.conjugate`, `nlerp`;
  `transform.inverse`, `point`, `direction`, `invpoint`, `invdirection`), C API functions
  (`moo_pushvec3`/`moo_tovec3` and the quat and transform pairs) and analyzer types
  (#33, #34, #35, #36).
- The 3b oracle checks all 22 operations bit for bit against fixed's C, with a reversed witness
  that plants wrong operations and must go red (#37, #41); `tools/moo-fixed3d-compare.sh`
  compares them with fixed3d's own functions built with `BOX3D_FIXED_SATURATE`, 0 differences,
  in CI (#41).

### Known limitations / next

- **Every `vec3`, `quat` and `transform` operation allocates a new object.** Expression-temporary
  reuse in the compiler is proposed in `docs/DESIGN.md` ("Representations costed") but its design
  and build are open (roadmap row "Expression-temporary reuse for vec3, quat and transform").
- **`quat.slerp`** raises `quat.slerp waits for fixed's slerp` until `fixed` has one.
- The representation benchmarks in `docs/DESIGN.md` have not been rerun on the built value types.
- Layers 3 and 3b are built and tested and await their lock review; layer 6 (an existing Luau
  consumer switching to moo) has not started. Virtual Go runs its determinism checks against
  moo's `main` nightly in its own repository.
- The sanitizer configuration of the determinism suite is not in the nightly matrix.
- Windows is checked in the nightly only, not on every pull request.
- moo runs the interpreter only: no native code generation.
