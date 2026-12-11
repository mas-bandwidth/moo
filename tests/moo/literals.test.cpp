// This file is part of moo, a fork of the Luau programming language; moo's changes are licensed under MIT License; see LICENSE-moo.txt for details
//
// Number literals: the parser gives the compiler the exact raw Q48.16 value, and an integer literal is
// refused (docs/DESIGN.md "Literals", "integer").

#include "lua.h"
#include "MooHostFloat.h"
#include "lualib.h"
#include "luacode.h"
#include "Luau/Ast.h"
#include "Luau/Common.h"
#include "Luau/Parser.h"
#include "Luau/PrettyPrinter.h"
#include "doctest.h"
#include "MooHost.h"
#include "ScopedFlags.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <type_traits>

TEST_SUITE_BEGIN("literals");

// Number literals reach the compiler as the exact raw Q48.16 value (docs/history/layer3/moo-l3-ast-raw-literals.md;
// docs/DESIGN.md "Layer 3 as built", "Literals"): the parser stores the raw value from moo_numparse in the AST, so a
// literal that needs more than 53 significant bits compiles to exactly that raw constant. A Luau integer literal is
// refused by name (docs/DESIGN.md "integer").
LUAU_FASTFLAG(LuauIntegerType2)


using namespace Luau;

namespace
{

struct MooState
{
    lua_State* L;

    explicit MooState()
        : L(luaL_newstate())
    {
        luaL_openlibs(L);
    }

    ~MooState()
    {
        lua_close(L);
    }

    MooState(const MooState&) = delete;
    MooState& operator=(const MooState&) = delete;
};

// compiles and runs `source`, returning its first result as the raw Q48.16 value
int64_t runRaw(lua_State* L, const char* source)
{
    size_t size = 0;
    char* bytecode = luau_compile(source, strlen(source), nullptr, &size);
    int status = luau_load(L, "=moo", bytecode, size, 0);
    free(bytecode);

    if (status == 0)
        status = lua_pcall(L, 0, 1, 0);
    REQUIRE(status == 0);

    int64_t result = int64_t(lua_tonumber(L, -1));
    lua_pop(L, 1);
    return result;
}

struct ConstantIntegerCounter : AstVisitor
{
    int count = 0;

    bool visit(AstExprConstantInteger*) override
    {
        ++count;
        return false;
    }
};

} // namespace

// The compiler's number constant is the raw value the literal denotes, at every magnitude. The largest value
// (INT64_MAX raw, 2^47 - 2^-16) and 2^46 - 1 + one unit need more than 53 significant bits, so a double cannot hold
// them; below the fix the largest literal compiled to 0 because the AST's double rounded to 2^47.
TEST_CASE("LiteralRawAboveFiftyThreeBits")
{
    MooState s;

    CHECK_EQ(runRaw(s.L, "return 140737488355327.99998474121094"), int64_t(9223372036854775807LL));
    CHECK_EQ(runRaw(s.L, "return -140737488355327.99998474121094"), int64_t(-9223372036854775807LL));
    CHECK_EQ(runRaw(s.L, "return 70368744177663.00001525878906"), int64_t(4611686018427322369LL));

    // the three further literals above 2^37 the conformance script pins: each denotes the largest value
    CHECK_EQ(runRaw(s.L, "return 140737488355327.9999847412109375"), int64_t(9223372036854775807LL));
    CHECK_EQ(runRaw(s.L, "return 140737488355327.99998474121092"), int64_t(9223372036854775807LL));
    CHECK_EQ(runRaw(s.L, "return 140737488355327.9999847412109"), int64_t(9223372036854775807LL));
}

// The parser stores the exact raw value from moo_numparse in the AST (docs/DESIGN.md "Literals"), and the double is
// still the nearest double to it for the analyzer and tools (docs/DESIGN.md "Analyzer").
TEST_CASE("LiteralAstNodeCarriesRawValue")
{
    const char* source = "return 140737488355327.99998474121094, 70368744177663.00001525878906";

    Allocator allocator;
    AstNameTable names(allocator);
    ParseResult result = Parser::parse(source, strlen(source), names, allocator);

    REQUIRE(result.errors.empty());
    AstStatBlock* block = result.root;
    REQUIRE(block != nullptr);
    REQUIRE_EQ(block->body.size, 1);
    AstStatReturn* ret = block->body.data[0]->as<AstStatReturn>();
    REQUIRE(ret != nullptr);
    REQUIRE_EQ(ret->list.size, 2);

    AstExprConstantNumber* largest = ret->list.data[0]->as<AstExprConstantNumber>();
    AstExprConstantNumber* above = ret->list.data[1]->as<AstExprConstantNumber>();
    REQUIRE(largest != nullptr);
    REQUIRE(above != nullptr);

    CHECK_EQ(largest->rawValue, int64_t(9223372036854775807LL));
    CHECK_EQ(above->rawValue, int64_t(4611686018427322369LL));
}

// The AST holds only the exact raw value (Ast.h, docs/DESIGN.md "Literals"): no double beside it. A parsed literal's raw value
// is the nearest Q48.16, ties to even, so a parsed 8.2 holds 537395; a node a tool builds takes the raw value it is given.
TEST_CASE("LiteralAstHoldsOnlyTheRawValue")
{
    const char* source = "return 8.2, 0.1, 1e-5, 140737488355327.99998474121094, -70368744177663.00001525878906";
    const int64_t expectedRaw[] = {537395, 6554, 1, 9223372036854775807LL, -4611686018427322369LL};

    Allocator allocator;
    AstNameTable names(allocator);
    ParseResult result = Parser::parse(source, strlen(source), names, allocator);
    REQUIRE(result.errors.empty());
    AstStatReturn* ret = result.root->body.data[0]->as<AstStatReturn>();
    REQUIRE(ret != nullptr);
    REQUIRE_EQ(ret->list.size, 5);

    for (size_t i = 0; i < ret->list.size; ++i)
    {
        AstExpr* e = ret->list.data[i];
        if (AstExprUnary* neg = e->as<AstExprUnary>())
            e = neg->expr;
        AstExprConstantNumber* n = e->as<AstExprConstantNumber>();
        REQUIRE(n != nullptr);
        int64_t raw = expectedRaw[i] < 0 ? -expectedRaw[i] : expectedRaw[i];
        INFO(i);
        CHECK_EQ(n->rawValue, raw);
        CHECK(n->parseResult == ConstantNumberParseResult::Ok);
    }

    AstExprConstantNumber tool{Location(), 537395};
    CHECK_EQ(tool.rawValue, int64_t(537395));
    CHECK(tool.parseResult == ConstantNumberParseResult::Ok);

    static_assert(sizeof(AstExprConstantNumber::rawValue) == sizeof(int64_t), "the node holds the raw int64");

    // a floating point value does not build a node (the deleted overload in Ast.h); an integer raw value does
    static_assert(!std::is_constructible_v<AstExprConstantNumber, Location, double>, "a double must not build a number node");
    static_assert(!std::is_constructible_v<AstExprConstantNumber, Location, float>, "a float must not build a number node");
    static_assert(!std::is_constructible_v<AstExprConstantNumber, Location, double, ConstantNumberParseResult>, "nor with a result");
    static_assert(std::is_constructible_v<AstExprConstantNumber, Location, int>, "an integer literal is a raw value");
    static_assert(std::is_constructible_v<AstExprConstantNumber, Location, int64_t>, "a raw value builds a node");
}

// With LuauIntegerType2 on, moo has no integer type (docs/DESIGN.md "integer"): `1i` and `0x10i` are the parse error
// "moo has no integer type", and no AstExprConstantInteger is built.
TEST_CASE("LiteralIntegerRefused")
{
    ScopedFastFlag sff{FFlag::LuauIntegerType2, true};

    for (const char* source : {"return 1i", "return 0x10i"})
    {
        Allocator allocator;
        AstNameTable names(allocator);
        ParseResult result = Parser::parse(source, strlen(source), names, allocator);

        INFO(source);
        REQUIRE(!result.errors.empty());
        CHECK_EQ(result.errors.front().getMessage(), "moo has no integer type");

        ConstantIntegerCounter counter;
        result.root->visit(&counter);
        CHECK_EQ(counter.count, 0);
    }
}

// The pretty printer writes a number node by moo's exact formatter: the shortest decimal that reads back to exactly the
// raw value (Ast/src/PrettyPrinter.cpp, moo_format.h). No double is formed, so nothing can print as 8.1999999999999993.
TEST_CASE("PrettyPrinterNumberIsShortestRoundTrip")
{
    const char* source = "return 8.2, 0.1, 1e-5, 3, 0x10, 140737488355327.99998474121094, 2.5e-5, 12345.125";

    Allocator allocator;
    AstNameTable names(allocator);
    ParseResult result = Parser::parse(source, strlen(source), names, allocator);
    REQUIRE(result.errors.empty());

    std::string printed = prettyPrint(*result.root);
    // the printer keeps each node at its source column, so a shorter spelling leaves the gap
    CHECK_EQ(printed, "return 8.2, 0.1, 0.00002,3,16,  140737488355327.99998,          0.00003,12345.125");

    // and what it prints parses back to the same raw values
    Allocator allocator2;
    AstNameTable names2(allocator2);
    ParseResult again = Parser::parse(printed.c_str(), printed.size(), names2, allocator2);
    REQUIRE(again.errors.empty());
    AstStatReturn* a = result.root->body.data[0]->as<AstStatReturn>();
    AstStatReturn* b = again.root->body.data[0]->as<AstStatReturn>();
    REQUIRE(a->list.size == b->list.size);
    for (size_t i = 0; i < a->list.size; ++i)
    {
        INFO(i);
        CHECK_EQ(a->list.data[i]->as<AstExprConstantNumber>()->rawValue, b->list.data[i]->as<AstExprConstantNumber>()->rawValue);
    }
}

TEST_SUITE_END();
