// This file is part of moo, a fork of the Luau programming language; moo's changes are licensed under MIT License; see LICENSE-moo.txt for details
//
// Input that a hostile or broken script can hand the VM, the compiler and the parser. Some cases give the same
// answer without their repair on common machines: those fail under UBSan alone, and say so.

#include "lua.h"
#include "lualib.h"
#include "luacode.h"
#include "doctest.h"
#include "MooHost.h"

#include "Luau/Allocator.h"
#include "Luau/Ast.h"
#include "Luau/Cst.h"
#include "Luau/ParseOptions.h"
#include "Luau/Parser.h"

TEST_SUITE_BEGIN("hostile");

// The calls through a local reach VM/src/lbitlib.cpp, the direct ones the fastcalls in VM/src/lbuiltins.cpp, and the
// constant ones the compiler's fold. Without the repair the 4294967296 field folds to field 0; the rest needs UBSan.
TEST_CASE("Bit32ExtremeArguments")
{
    static const char* source = R"(
        local ls, rs, ars, lr, rr = bit32.lshift, bit32.rshift, bit32.arshift, bit32.lrotate, bit32.rrotate
        local ex, rp = bit32.extract, bit32.replace
        assert(ls(1, -2147483648) == 0)
        assert(rs(1, -2147483648) == 0)
        assert(ars(1, -2147483648) == 0)
        assert(ars(0x80000000, -2147483648) == 0)
        assert(lr(0x12345678, -2147483648) == 0x12345678)
        assert(rr(0x12345678, -2147483648) == 0x12345678)
        assert(rp(0, 1, 31, 1) == 0x80000000)
        assert(rp(0, 0x12345678, 0, 32) == 0x12345678)
        assert(not pcall(ex, 1, 2147483647, 1))
        assert(not pcall(ex, 1, 1073741824, 1073741824))
        assert(not pcall(rp, 1, 1, 2147483647, 1))
        assert(not pcall(rp, 1, 1, 1073741824, 1073741824))

        local function lrot(x) return bit32.lrotate(0x12345678, x) end
        local function rrot(x) return bit32.rrotate(0x12345678, x) end
        local function field(f, w) return bit32.extract(1, f, w) end
        local function put(f, w) return bit32.replace(1, 1, f, w) end
        assert(lrot(-2147483648) == 0x12345678)
        assert(rrot(-2147483648) == 0x12345678)
        assert(not pcall(field, 2147483647, 1))
        assert(not pcall(put, 2147483647, 1))

        assert(not pcall(function() return bit32.extract(1, 2147483647, 1) end))
        assert(not pcall(function() return bit32.extract(1, 4294967296, 1) end))
        assert(bit32.extract(0xABCD, 4, 8) == 0xBC)
        return "OK"
    )";

    for (int level = 0; level <= 2; ++level)
    {
        lua_State* L = luaL_newstate();
        REQUIRE(L != nullptr);
        luaL_openlibs(L);
        luaL_sandbox(L); // the fastcalls need the sandbox's safe environment

        Luau::CompileOptions options;
        options.optimizationLevel = level;
        std::string bytecode = Luau::compile(source, options);
        REQUIRE(luau_load(L, "=hostile", bytecode.data(), bytecode.size(), 0) == 0);
        int status = lua_pcall(L, 0, 1, 0);
        CHECK_MESSAGE(status == 0, "level " << level << ": " << (lua_isstring(L, -1) ? lua_tostring(L, -1) : "?"));

        lua_close(L);
    }
}

static Luau::ParseResult parseDeclaration(const std::string& source, Luau::Allocator& allocator, Luau::AstNameTable& names)
{
    Luau::ParseOptions options;
    options.allowDeclarationSyntax = true;
    options.storeCstData = true;
    return Luau::Parser::parse(source.data(), source.size(), names, allocator, options);
}

// A broken character's token holds its code point where a name's holds a pointer. Without the repair these crash.
TEST_CASE("DeclarationWithABrokenCharacter")
{
    for (const char* source : {"declare \xC3\xA9", "declare extern \xC3\xA9", "declare extern type A \xC3\xA9", "declare extern type A extends B \xC3\xA9"})
    {
        Luau::Allocator allocator;
        Luau::AstNameTable names(allocator);
        Luau::ParseResult result = parseDeclaration(source, allocator, names);
        CHECK_MESSAGE(result.root != nullptr, source);
        CHECK_MESSAGE(!result.errors.empty(), source);
    }
}

// A declaration and a type keep no list of attribute lists for the syntax tree. Without the repair the parser wrote
// to the missing one.
TEST_CASE("AttributeListWithSyntaxTree")
{
    for (const char* source : {
             "declare extern type A with @[checked] function f() end",
             "declare extern type A with @[checked, native] function f() end",
             "declare extern type A with @[] function f() end",
             "declare x: @[checked] () -> ()",
             "declare x: @[deprecated { use = \"y\" }, checked] () -> ()",
             "declare x: @[] () -> ()",
             "@[checked] local function f() end",
         })
    {
        Luau::Allocator allocator;
        Luau::AstNameTable names(allocator);
        Luau::ParseResult result = parseDeclaration(source, allocator, names);
        CHECK_MESSAGE(result.root != nullptr, source);
        CHECK_MESSAGE(result.cstNodeMap.size() > 0, source);
    }
}

// A lead byte of 0xFF asks for seven more bytes, and was shifted by 35 before the count was checked. The answer is
// the same without the repair on common machines; UBSan fails it.
TEST_CASE("Utf8LongLeadByte")
{
    lua_State* L = luaL_newstate();
    REQUIRE(L != nullptr);
    luaL_openlibs(L);

    CHECK(mooRun(L, R"(
        local function refused(s, at)
            local n, pos = utf8.len(s)
            assert(n == nil and pos == at)
        end
        refused("\xFF\x80\x80\x80\x80\x80\x80\x80", 1)
        refused("\xFE\x80\x80\x80\x80\x80\x80", 1)
        refused("\xFC\x80\x80\x80\x80\x80", 1)
        refused("\xF8\x80\x80\x80\x80", 1)
        refused("a\xFF\x80\x80\x80\x80\x80\x80\x80", 2)
        refused("\xED\xA0\x80", 1)
        refused("\xF4\x90\x80\x80", 1)
        assert(not pcall(utf8.codepoint, "\xFF\x80\x80\x80\x80\x80\x80\x80"))
        local good = "\xC2\xA2\xE2\x82\xAC\xF0\x90\x8D\x88\xF4\x8F\xBF\xBF"
        assert(utf8.len(good) == 4)
        local a, b, c, d = utf8.codepoint(good, 1, -1)
        assert(a == 0xA2 and b == 0x20AC and c == 0x10348 and d == 0x10FFFF)
        return "OK"
    )") == "OK");

    lua_close(L);
}

TEST_SUITE_END();
