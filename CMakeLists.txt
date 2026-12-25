# This file is part of the Luau programming language and is licensed under MIT License; see LICENSE.txt for details
if(EXT_PLATFORM_STRING)
    include(EXTLuau.cmake)
    return()
endif()

cmake_minimum_required(VERSION 3.10)

# moo: each static library is on a link line once where the linker searches every archive (Apple, Windows), so ld
# does not warn "ignoring duplicate libraries"; GNU ld keeps the repeats it needs (CMake 3.29+)
if(POLICY CMP0156)
    cmake_policy(SET CMP0156 NEW)
endif()

option(LUAU_BUILD_CLI "Build CLI" ON)
option(LUAU_BUILD_TESTS "Build tests" ON)
option(LUAU_BUILD_WEB "Build Web module" OFF)
option(LUAU_WERROR "Warnings as errors" OFF)
option(LUAU_STATIC_CRT "Link with the static CRT (/MT)" OFF)
option(LUAU_EXTERN_C "Use extern C for all APIs" OFF)
option(LUAU_BUILD_SHARED "Build as a shared library" OFF)

# Compile time options for Luau features
# moo: native code generation computes on doubles, and moo's number is fixed point, so it is excluded
# from the build (docs/DESIGN.md, "Native codegen").
option(MOO_CODEGEN "Build native code generation (excluded from moo)" OFF)
if(MOO_CODEGEN)
    message(FATAL_ERROR "MOO_CODEGEN: native code generation computes on doubles and is excluded from moo (docs/DESIGN.md, \"Native codegen\")")
endif()

# moo: the JIT bytecode inliner folds numbers as doubles at run time, so it is excluded the same way
option(MOO_JIT_INLINER "Build the JIT bytecode inliner (excluded from moo)" OFF)
if(MOO_JIT_INLINER)
    message(FATAL_ERROR "MOO_JIT_INLINER: the JIT inliner folds numbers as doubles and is excluded from moo (docs/DESIGN.md, \"Native codegen\")")
endif()

option(LUAU_VECTOR_DOUBLE "Use 64-bit doubles for vector components (excluded from moo; on is a configure error)" OFF)
option(LUAU_VECTOR_FOUR_WIDE "Enable 4-wide mode for vectors, adding a 'w' component" OFF)

if(LUAU_BUILD_SHARED AND NOT LUAU_EXTERN_C)
    message(FATAL_ERROR "LUAU_BUILD_SHARED requires LUAU_EXTERN_C to be ON")
endif()

cmake_policy(SET CMP0054 NEW)
cmake_policy(SET CMP0091 NEW)

if(LUAU_STATIC_CRT)
    cmake_minimum_required(VERSION 3.15)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

project(Luau LANGUAGES CXX C)

# moo: no floating-point contraction (FMA) anywhere, so every platform rounds the same way. clang-cl sets MSVC and
# ignores a bare -ffp-contract=off, so it takes the flag through /clang:. MSVC itself contracts only under /fp:fast.
if(NOT MSVC)
    add_compile_options(-ffp-contract=off)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    add_compile_options(/clang:-ffp-contract=off)
endif()

# moo: wasm32 (Emscripten) is a supported target, bit-identical to the 64-bit ones (docs/DETERMINISM.md, "Supported
# platforms"). Errors are C++ exceptions there as everywhere, as native wasm exception handling on every object, so a
# moo error takes the same path as on 64-bit; upstream's Luau.Web module uses Emscripten's JavaScript exceptions
# instead, so the two are not built together. The C stack is 8 MiB, so recursion stops at LUAI_MAXCCALLS with moo's
# error, never at a wasm stack trap.
if(EMSCRIPTEN)
    if(LUAU_BUILD_WEB)
        message(FATAL_ERROR "moo on wasm32 builds with -fwasm-exceptions; LUAU_BUILD_WEB (upstream's Luau.Web, -fexceptions) stays OFF")
    endif()
    add_compile_options(-fwasm-exceptions)
    add_link_options(-fwasm-exceptions -sSTACK_SIZE=8388608 -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=4GB)
endif()

if (LUAU_BUILD_SHARED)
    add_library(Luau.Common SHARED)
    add_library(Luau.CLI.lib SHARED)
    add_library(Luau.Ast SHARED)
    add_library(Luau.Bytecode SHARED)
    add_library(Luau.Inliner SHARED)
    add_library(Luau.Compiler SHARED)
    add_library(Luau.Config SHARED)
    add_library(Luau.Analysis SHARED)
    add_library(Luau.CodeGen SHARED)
    add_library(Luau.VM SHARED)
    add_library(Luau.Require SHARED)
    add_library(isocline SHARED)
else()
    add_library(Luau.Common STATIC)
    add_library(Luau.CLI.lib STATIC)
    add_library(Luau.Ast STATIC)
    add_library(Luau.Bytecode STATIC)
    add_library(Luau.Inliner STATIC)
    add_library(Luau.Compiler STATIC)
    add_library(Luau.Config STATIC)
    add_library(Luau.Analysis STATIC)
    add_library(Luau.CodeGen STATIC)
    add_library(Luau.VM STATIC)
    add_library(Luau.Require STATIC)
    add_library(isocline STATIC)
endif()

if(LUAU_BUILD_CLI)
    add_executable(Luau.Repl.CLI)
    add_executable(Luau.Analyze.CLI)
    add_executable(Luau.Ast.CLI)
    add_executable(Luau.Reduce.CLI)
    add_executable(Luau.Compile.CLI)
    add_executable(Luau.Bytecode.CLI)

    # This also adds target `name` on Linux/macOS and `name.exe` on Windows
    set_target_properties(Luau.Repl.CLI PROPERTIES OUTPUT_NAME moo)
    set_target_properties(Luau.Analyze.CLI PROPERTIES OUTPUT_NAME moo-analyze)
    set_target_properties(Luau.Ast.CLI PROPERTIES OUTPUT_NAME moo-ast)
    set_target_properties(Luau.Reduce.CLI PROPERTIES OUTPUT_NAME moo-reduce)
    set_target_properties(Luau.Compile.CLI PROPERTIES OUTPUT_NAME moo-compile)
    set_target_properties(Luau.Bytecode.CLI PROPERTIES OUTPUT_NAME moo-bytecode)
endif()

if(LUAU_BUILD_TESTS)
    add_executable(Luau.UnitTest)
    add_executable(Luau.Conformance)
    add_executable(Luau.CLI.Test)
    add_executable(Moo.Test)
endif()

if(LUAU_BUILD_WEB)
    add_executable(Luau.Web)
endif()

# moo: the vendored fixed library (extern/fixed, generated by tools/revendor-fixed.sh), with saturating
# multiplication, which moo's number is built on (docs/DESIGN.md, "Semantics")
add_library(Moo.Fixed STATIC extern/fixed/src/fixed_math.c extern/fixed/src/fixed_vec.c)
target_include_directories(Moo.Fixed PUBLIC extern/fixed/include)
# FIX_REQUIRE_CONSTANT: FIX( x ) of a variable does not compile, so none of it can run floating point
target_compile_definitions(Moo.Fixed PUBLIC FIX_SATURATE FIX_REQUIRE_CONSTANT)
set_target_properties(Moo.Fixed PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND NOT CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    target_compile_options(Moo.Fixed PRIVATE -ffp-contract=off)
elseif(CMAKE_C_COMPILER_ID STREQUAL "Clang")
    target_compile_options(Moo.Fixed PRIVATE /clang:-ffp-contract=off) # moo: clang-cl
endif()

# Proxy target to make it possible to depend on private VM headers
add_library(Luau.VM.Internals INTERFACE)

include(Sources.cmake)

# moo: Common/include/moo_number.h is moo's number on fixed, shared by the VM and the compiler's constant folding
target_link_libraries(Luau.Common INTERFACE Moo.Fixed)

# moo: the work budget, off by default: it adds to the VM's charged size (docs/DESIGN.md, "Work budget")
option(MOO_WORK_BUDGET "Build lua_Callbacks::workremaining, the work budget" OFF)
if(MOO_WORK_BUDGET)
    target_compile_definitions(Luau.Common INTERFACE MOO_WORK_BUDGET=1)
endif()

# moo: checked arithmetic (docs/DESIGN.md, "Overflow"): ON raises "number overflow in <op>" where release
# saturates; AUTO follows assertions (on in Debug or with LUAU_ENABLE_ASSERT defined, off with NDEBUG); OFF never
set(MOO_OVERFLOW_ERRORS AUTO CACHE STRING "Raise number overflow instead of saturating: AUTO (with assertions), ON or OFF")
set_property(CACHE MOO_OVERFLOW_ERRORS PROPERTY STRINGS AUTO ON OFF)
if(MOO_OVERFLOW_ERRORS STREQUAL "ON")
    target_compile_definitions(Luau.Common INTERFACE MOO_OVERFLOW_ERRORS=1)
elseif(MOO_OVERFLOW_ERRORS STREQUAL "OFF")
    target_compile_definitions(Luau.Common INTERFACE MOO_OVERFLOW_ERRORS=0)
elseif(NOT MOO_OVERFLOW_ERRORS STREQUAL "AUTO")
    message(FATAL_ERROR "MOO_OVERFLOW_ERRORS must be AUTO, ON or OFF")
endif()
target_compile_features(Luau.Common PUBLIC cxx_std_17)
target_include_directories(Luau.Common PUBLIC Common/include)

target_compile_features(Luau.CLI.lib PUBLIC cxx_std_17)
target_include_directories(Luau.CLI.lib PUBLIC CLI/include)
target_link_libraries(Luau.CLI.lib PRIVATE Luau.Common Luau.Config)

target_compile_features(Luau.Ast PUBLIC cxx_std_17)
target_include_directories(Luau.Ast PUBLIC Ast/include)
target_link_libraries(Luau.Ast PUBLIC Luau.Common)

target_compile_features(Luau.Bytecode PUBLIC cxx_std_17)
target_include_directories(Luau.Bytecode PUBLIC Bytecode/include)
target_link_libraries(Luau.Bytecode PUBLIC Luau.Common)

target_compile_features(Luau.Inliner PUBLIC cxx_std_17)
target_include_directories(Luau.Inliner PUBLIC Inliner/include)
target_include_directories(Luau.Inliner PRIVATE Bytecode/src)
target_link_libraries(Luau.Inliner PRIVATE Luau.VM Luau.VM.Internals)
target_link_libraries(Luau.Inliner PUBLIC Luau.Bytecode)

target_compile_features(Luau.Compiler PUBLIC cxx_std_17)
target_include_directories(Luau.Compiler PUBLIC Compiler/include)
target_link_libraries(Luau.Compiler PUBLIC Luau.Ast Luau.Bytecode)

target_compile_features(Luau.Config PUBLIC cxx_std_17)
target_include_directories(Luau.Config PUBLIC Config/include)
target_link_libraries(Luau.Config PUBLIC Luau.Ast)
target_link_libraries(Luau.Config PRIVATE Luau.Compiler Luau.VM)

target_compile_features(Luau.Analysis PUBLIC cxx_std_17)
target_include_directories(Luau.Analysis PUBLIC Analysis/include)
target_link_libraries(Luau.Analysis PUBLIC Luau.Ast Luau.Config)
target_link_libraries(Luau.Analysis PRIVATE Luau.Compiler Luau.VM)

target_compile_features(Luau.CodeGen PRIVATE cxx_std_17)
target_include_directories(Luau.CodeGen PUBLIC CodeGen/include)
target_link_libraries(Luau.CodeGen PRIVATE Luau.VM Luau.VM.Internals) # Code generation needs VM internals
target_link_libraries(Luau.CodeGen PUBLIC Luau.Common)

target_compile_features(Luau.VM PRIVATE cxx_std_11)
target_include_directories(Luau.VM PUBLIC VM/include)
target_link_libraries(Luau.VM PUBLIC Luau.Common)

target_compile_features(Luau.Require PUBLIC cxx_std_17)
target_include_directories(Luau.Require PUBLIC Require/include)
target_link_libraries(Luau.Require PUBLIC Luau.Config Luau.VM)

target_include_directories(isocline PUBLIC extern/isocline/include)

target_include_directories(Luau.VM.Internals INTERFACE VM/src)

set(LUAU_OPTIONS)

if(MSVC)
    list(APPEND LUAU_OPTIONS /D_CRT_SECURE_NO_WARNINGS) # We need to use the portable CRT functions.
    list(APPEND LUAU_OPTIONS "/we4018") # Signed/unsigned mismatch
    list(APPEND LUAU_OPTIONS "/we4388") # Also signed/unsigned mismatch
else()
    list(APPEND LUAU_OPTIONS -Wall) # All warnings
    list(APPEND LUAU_OPTIONS -Wimplicit-fallthrough)
    list(APPEND LUAU_OPTIONS -Wsign-compare) # This looks to be included in -Wall for GCC but not clang
endif()

if (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    list(APPEND LUAU_OPTIONS /MP) # Distribute single project compilation across multiple cores
endif()

if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # Some gcc versions treat var in `if (type var = val)` as unused
    # Some gcc versions treat variables used in constexpr if blocks as unused
    list(APPEND LUAU_OPTIONS -Wno-unused)
    # some gcc versions warn maybe uninitialized on optional<string> members on structs
    list(APPEND LUAU_OPTIONS -Wno-maybe-uninitialized)
endif()

# Enabled in CI; we should be warning free on our main compiler versions but don't guarantee being warning free everywhere
if(LUAU_WERROR)
    if(MSVC)
        list(APPEND LUAU_OPTIONS /WX) # Warnings are errors
    else()
        list(APPEND LUAU_OPTIONS -Werror) # Warnings are errors
    endif()
endif()

if(LUAU_BUILD_WEB)
    # add -fexceptions for emscripten to allow exceptions to be caught in C++
    list(APPEND LUAU_OPTIONS -fexceptions)
endif()

set(ISOCLINE_OPTIONS)

if (NOT CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    list(APPEND ISOCLINE_OPTIONS -Wno-unused-function)
endif()

target_compile_options(Luau.Ast PRIVATE ${LUAU_OPTIONS})
target_compile_options(Luau.Analysis PRIVATE ${LUAU_OPTIONS})
target_compile_options(Luau.CLI.lib PRIVATE ${LUAU_OPTIONS})
target_compile_options(Luau.CodeGen PRIVATE ${LUAU_OPTIONS})
target_compile_options(Luau.VM PRIVATE ${LUAU_OPTIONS})
target_compile_options(isocline PRIVATE ${LUAU_OPTIONS} ${ISOCLINE_OPTIONS})

# moo: no floating point instruction in the runtime (docs/DESIGN.md, "Zero floating point"). clang's loop and SLP
# vectorizers lower moo's integer code with floating point bit tricks: an int64 lane constant made by `movi` + `fneg.2d`
# (table.maxn's max reduction, fixed's saturating normalize) and sign flips with `xorpd` on x86. They are exact, but they
# are floating point instructions, so the runtime's targets are built without them. moo's code is scalar; nothing
# measurable is lost. gcc does not do this (checked with gcc 15 at -O3).
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
        set(MOO_NO_VECTORIZE /clang:-fno-vectorize /clang:-fno-slp-vectorize) # clang-cl
    else()
        set(MOO_NO_VECTORIZE -fno-vectorize -fno-slp-vectorize)
    endif()
    foreach(target Luau.Common Luau.Ast Luau.Bytecode Luau.Compiler Luau.VM Moo.Fixed)
        target_compile_options(${target} PRIVATE ${MOO_NO_VECTORIZE})
    endforeach()
endif()

if(LUAU_EXTERN_C)
    # enable extern "C" for VM (lua.h, lualib.h) and Compiler (luacode.h) to make Luau friendlier to use from non-C++ languages
    # note that we enable LUA_USE_LONGJMP=1 as well; otherwise functions like luaL_error will throw C++ exceptions, which can't be done from extern "C" functions
    target_compile_definitions(Luau.VM PUBLIC LUA_USE_LONGJMP=1)

    if(LUAU_BUILD_SHARED)
        if(MSVC)
            target_compile_definitions(Luau.VM PUBLIC "LUA_API=extern \"C\" __declspec(dllexport)")
            target_compile_definitions(Luau.Compiler PUBLIC "LUACODE_API=extern \"C\" __declspec(dllexport)")
            target_compile_definitions(Luau.CodeGen PUBLIC "LUACODEGEN_API=extern \"C\" __declspec(dllexport)")
        else()
            # GCC/Clang
            target_compile_definitions(Luau.VM PUBLIC "LUA_API=extern \"C\" __attribute__((visibility(\"default\")))")
            target_compile_definitions(Luau.Compiler PUBLIC "LUACODE_API=extern \"C\" __attribute__((visibility(\"default\")))")
            target_compile_definitions(Luau.CodeGen PUBLIC "LUACODEGEN_API=extern \"C\" __attribute__((visibility(\"default\")))")
        endif()
    else()
        # For static builds (or if not exporting) just use extern "C"
        target_compile_definitions(Luau.VM PUBLIC "LUA_API=extern \"C\"")
        target_compile_definitions(Luau.Compiler PUBLIC "LUACODE_API=extern \"C\"")
        target_compile_definitions(Luau.CodeGen PUBLIC "LUACODEGEN_API=extern \"C\"")
    endif()
endif()

if(LUAU_VECTOR_DOUBLE)
    # moo: Luau's double vector is a float vector, and moo has no floating point (docs/DESIGN.md, "Boundary")
    message(FATAL_ERROR "LUAU_VECTOR_DOUBLE is not supported: moo has no floating point")
endif()

if(LUAU_VECTOR_FOUR_WIDE)
    target_compile_definitions(Luau.VM PUBLIC "LUA_VECTOR_SIZE=4")
endif()

if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # moo: gcc only, one file each, so -Werror holds everywhere else. Confusables.cpp's bidi characters are its
    # confusable data, on purpose (gcc 12+ -Wbidi-chars). gcc 13 reports a false -Wfree-nonheap-object on a
    # std::vector inlined into BuiltinTypeFunctions.cpp's tryDistributeTypeFunctionApp.
    set_source_files_properties(Ast/src/Confusables.cpp PROPERTIES COMPILE_OPTIONS -Wno-bidi-chars)
    set_source_files_properties(Analysis/src/BuiltinTypeFunctions.cpp PROPERTIES COMPILE_OPTIONS -Wno-free-nonheap-object)
endif()

if (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" AND MSVC_VERSION GREATER_EQUAL 1924)
    # disable partial redundancy elimination which regresses interpreter codegen substantially in VS2022:
    # https://developercommunity.visualstudio.com/t/performance-regression-on-a-complex-interpreter-lo/1631863
    set_source_files_properties(VM/src/lvmexecute.cpp PROPERTIES COMPILE_FLAGS /d2ssa-pre-)
endif()

if (NOT MSVC)
    # disable support for math_errno which allows compilers to lower sqrt() into a single CPU instruction
    target_compile_options(Luau.VM PRIVATE -fno-math-errno)
endif()

if(MSVC AND LUAU_BUILD_CLI)
    # the default stack size that MSVC linker uses is 1 MB; we need more stack space in Debug because stack frames are larger
    set_target_properties(Luau.Analyze.CLI PROPERTIES LINK_FLAGS_DEBUG /STACK:2097152)
    set_target_properties(Luau.Repl.CLI PROPERTIES LINK_FLAGS_DEBUG /STACK:2097152)
endif()

if(MSVC AND LUAU_BUILD_TESTS)
    # the default stack size that MSVC linker uses is 1 MB; we need more stack space in Debug because stack frames are larger
    set_target_properties(Luau.CLI.Test PROPERTIES LINK_FLAGS_DEBUG /STACK:2097152)
    set_target_properties(Luau.Conformance PROPERTIES LINK_FLAGS_DEBUG /STACK:2097152)
    set_target_properties(Luau.UnitTest PROPERTIES LINK_FLAGS_DEBUG /STACK:2097152)
    set_target_properties(Luau.CLI.Test PROPERTIES LINK_FLAGS_OPTIMIZED /STACK:2097152)
    set_target_properties(Luau.Conformance PROPERTIES LINK_FLAGS_OPTIMIZED /STACK:2097152)
    # moo: LINK_FLAGS_OPTIMIZED names no CMake configuration, so the two lines above never applied, and Luau.UnitTest
    # had no optimized line at all. clang-cls RelWithDebInfo frames overflow the 1 MB default inside the parsers
    # recursion-limit cases (Compiler.test.cpp RecursionParseFunctionStatement, 1000 nested function statements
    # before the limit refuses). Every non-Debug configuration of the three test binaries gets the same 2 MB.
    foreach(moo_test_target Luau.CLI.Test Luau.Conformance Luau.UnitTest)
        target_link_options(${moo_test_target} PRIVATE $<$<NOT:$<CONFIG:Debug>>:/STACK:2097152>)
    endforeach()
endif()

# embed .natvis inside the library debug information
if(MSVC)
    target_link_options(Luau.Ast INTERFACE /NATVIS:${CMAKE_CURRENT_SOURCE_DIR}/tools/natvis/Ast.natvis)
    target_link_options(Luau.Analysis INTERFACE /NATVIS:${CMAKE_CURRENT_SOURCE_DIR}/tools/natvis/Analysis.natvis)
    target_link_options(Luau.CodeGen INTERFACE /NATVIS:${CMAKE_CURRENT_SOURCE_DIR}/tools/natvis/CodeGen.natvis)
    target_link_options(Luau.VM INTERFACE /NATVIS:${CMAKE_CURRENT_SOURCE_DIR}/tools/natvis/VM.natvis)
endif()

# make .natvis visible inside the solution
if(MSVC_IDE)
    target_sources(Luau.Ast PRIVATE tools/natvis/Ast.natvis)
    target_sources(Luau.Analysis PRIVATE tools/natvis/Analysis.natvis)
    target_sources(Luau.CodeGen PRIVATE tools/natvis/CodeGen.natvis)
    target_sources(Luau.VM PRIVATE tools/natvis/VM.natvis)
endif()

# On Windows and Android threads are provided, on Linux/Mac/iOS we use pthreads
add_library(osthreads INTERFACE)
if(CMAKE_SYSTEM_NAME MATCHES "Linux|Darwin|iOS")
    target_link_libraries(osthreads INTERFACE "-lpthread")
endif ()

if(LUAU_BUILD_CLI)
    target_compile_options(Luau.Repl.CLI PRIVATE ${LUAU_OPTIONS})
    target_compile_options(Luau.Reduce.CLI PRIVATE ${LUAU_OPTIONS})
    target_compile_options(Luau.Analyze.CLI PRIVATE ${LUAU_OPTIONS})
    target_compile_options(Luau.Ast.CLI PRIVATE ${LUAU_OPTIONS})
    target_compile_options(Luau.Compile.CLI PRIVATE ${LUAU_OPTIONS})
    target_compile_options(Luau.Bytecode.CLI PRIVATE ${LUAU_OPTIONS})

    target_include_directories(Luau.Repl.CLI PRIVATE extern extern/isocline/include)

    target_link_libraries(Luau.Repl.CLI PRIVATE Luau.Compiler Luau.Inliner Luau.Config Luau.CodeGen Luau.VM Luau.Require Luau.CLI.lib isocline)

    target_link_libraries(Luau.Repl.CLI PRIVATE osthreads)
    target_link_libraries(Luau.Reduce.CLI PRIVATE osthreads)
    target_link_libraries(Luau.Analyze.CLI PRIVATE osthreads)
    target_link_libraries(Luau.Ast.CLI PRIVATE osthreads)
    target_link_libraries(Luau.Compile.CLI PRIVATE osthreads)
    target_link_libraries(Luau.Bytecode.CLI PRIVATE osthreads)

    target_link_libraries(Luau.Analyze.CLI PRIVATE Luau.Analysis Luau.CLI.lib Luau.Require)

    target_link_libraries(Luau.Ast.CLI PRIVATE Luau.Ast Luau.Analysis Luau.CLI.lib)

    target_compile_features(Luau.Reduce.CLI PRIVATE cxx_std_17)
    target_include_directories(Luau.Reduce.CLI PUBLIC Reduce/include)
    target_link_libraries(Luau.Reduce.CLI PRIVATE Luau.Common Luau.Ast Luau.Analysis Luau.CLI.lib)

    target_link_libraries(Luau.Compile.CLI PRIVATE Luau.Compiler Luau.VM Luau.CodeGen Luau.CLI.lib)

    target_link_libraries(Luau.Bytecode.CLI PRIVATE Luau.Compiler Luau.VM Luau.CodeGen Luau.CLI.lib)
endif()

if(LUAU_BUILD_TESTS)
    target_compile_options(Luau.UnitTest PRIVATE ${LUAU_OPTIONS})
    target_compile_definitions(Luau.UnitTest PRIVATE DOCTEST_CONFIG_DOUBLE_STRINGIFY DOCTEST_CONFIG_USE_STD_HEADERS)
    target_include_directories(Luau.UnitTest PRIVATE extern)
    target_link_libraries(Luau.UnitTest PRIVATE Luau.Analysis Luau.CodeGen Luau.Compiler) # moo: Luau.Bytecode comes PUBLIC through Luau.Compiler
    target_sources(Luau.UnitTest PRIVATE tests/MooAnalyzeThreads.test.cpp) # moo: the analyzer on several threads

    target_compile_options(Luau.Conformance PRIVATE ${LUAU_OPTIONS})
    target_compile_definitions(Luau.Conformance PRIVATE DOCTEST_CONFIG_DOUBLE_STRINGIFY DOCTEST_CONFIG_USE_STD_HEADERS)
    target_include_directories(Luau.Conformance PRIVATE extern VM/src)
    target_link_libraries(Luau.Conformance PRIVATE Luau.Analysis Luau.Inliner Luau.CodeGen Luau.Compiler Luau.VM) # moo: Luau.Bytecode comes PUBLIC through Luau.Compiler
    if(CMAKE_SYSTEM_NAME MATCHES "Android|iOS")
        set(LUAU_CONFORMANCE_SOURCE_DIR "Client/Luau/tests/conformance")
    else ()
        file(REAL_PATH "tests/conformance" LUAU_CONFORMANCE_SOURCE_DIR)
    endif ()
    target_compile_definitions(Luau.Conformance PRIVATE LUAU_CONFORMANCE_SOURCE_DIR="${LUAU_CONFORMANCE_SOURCE_DIR}")

    # moo: its own tests and the determinism suite, on the VM and the compiler alone (the push gate)
    # moo: one tests/moo/<subject>.test.cpp per subject, and the oracle in tests/moo/*.c, compiled as C, which calls
    # extern/fixed's C
    file(GLOB MOO_TEST_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/moo/*.test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/moo/*.c")
    target_sources(Moo.Test PRIVATE tests/Moo.test.cpp tests/MooNumber.test.cpp tests/Determinism.test.cpp tests/moo_main.cpp ${MOO_TEST_SOURCES})
    target_compile_options(Moo.Test PRIVATE ${LUAU_OPTIONS})
    target_compile_definitions(Moo.Test PRIVATE DOCTEST_CONFIG_USE_STD_HEADERS LUAU_CONFORMANCE_SOURCE_DIR="${LUAU_CONFORMANCE_SOURCE_DIR}")
    target_include_directories(Moo.Test PRIVATE tests extern extern/fixed/include VM/src)
    target_link_libraries(Moo.Test PRIVATE Luau.Compiler Luau.VM)
    if(EMSCRIPTEN)
        # moo: under node the suite reads tests/ from the host file system and returns doctest's exit status
        target_link_options(Moo.Test PRIVATE -sNODERAWFS=1 -sEXIT_RUNTIME=1)
    endif()

    target_compile_options(Luau.CLI.Test PRIVATE ${LUAU_OPTIONS})
    target_compile_definitions(Luau.CLI.Test PRIVATE DOCTEST_CONFIG_USE_STD_HEADERS)
    target_include_directories(Luau.CLI.Test PRIVATE extern CLI)
    target_link_libraries(Luau.CLI.Test PRIVATE Luau.Compiler Luau.Inliner Luau.Config Luau.CodeGen Luau.VM Luau.Require Luau.CLI.lib isocline)
    target_link_libraries(Luau.CLI.Test PRIVATE osthreads)

    add_subdirectory(fuzz)
endif()

if(LUAU_BUILD_CLI AND LUAU_BUILD_TESTS)
    if(CMAKE_VERSION VERSION_LESS 3.12)
        find_package(PythonInterp 3 REQUIRED)
        set(LUAU_PYTHON_EXECUTABLE "${PYTHON_EXECUTABLE}")
    else()
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
        set(LUAU_PYTHON_EXECUTABLE "${Python3_EXECUTABLE}")
    endif()
    add_custom_target(Luau.GoldenTest
        COMMAND ${LUAU_PYTHON_EXECUTABLE} -m tools.golden.selftest
            --luau "$<TARGET_FILE:Luau.Repl.CLI>"
            --luau-analyze "$<TARGET_FILE:Luau.Analyze.CLI>"
        COMMAND ${LUAU_PYTHON_EXECUTABLE} -m tools.golden
            --luau "$<TARGET_FILE:Luau.Repl.CLI>"
            --luau-analyze "$<TARGET_FILE:Luau.Analyze.CLI>"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        USES_TERMINAL
        VERBATIM
    )
    add_dependencies(Luau.GoldenTest Luau.Repl.CLI Luau.Analyze.CLI)
endif()

if(LUAU_BUILD_WEB)
    target_compile_options(Luau.Web PRIVATE ${LUAU_OPTIONS})
    target_link_libraries(Luau.Web PRIVATE Luau.Compiler Luau.VM Luau.Analysis)

    # declare exported functions to emscripten
    target_link_options(Luau.Web PRIVATE -sEXPORTED_FUNCTIONS=["_executeScript","_checkScript"] -sEXPORTED_RUNTIME_METHODS=["ccall","cwrap"])

    # add -fexceptions for emscripten to allow exceptions to be caught in C++
    target_link_options(Luau.Web PRIVATE -fexceptions)

    # the output is a single .js file with an embedded wasm blob
    target_link_options(Luau.Web PRIVATE -sSINGLE_FILE=1)
endif()

# validate dependencies for internal libraries
foreach(LIB Luau.Ast Luau.Compiler Luau.Config Luau.Analysis Luau.CodeGen Luau.VM)
    if(TARGET ${LIB})
        get_target_property(DEPENDS ${LIB} LINK_LIBRARIES)
        if(LIB MATCHES "CodeGen|VM" AND DEPENDS MATCHES "Ast|Analysis|Config|Compiler")
            message(FATAL_ERROR ${LIB} " is a runtime component but it depends on one of the offline components")
        endif()
        if(LIB MATCHES "Ast|Compiler" AND DEPENDS MATCHES "CodeGen|VM")
            message(FATAL_ERROR ${LIB} " is an offline component but it depends on one of the runtime components")
        endif()
        if(LIB MATCHES "Ast|Compiler" AND DEPENDS MATCHES "Analysis|Config")
            message(FATAL_ERROR ${LIB} " is a compiler component but it depends on one of the analysis components")
        endif()
    endif()
endforeach()
