// This file is part of moo, a fork of the Luau programming language; moo's changes are licensed under MIT License; see LICENSE-moo.txt for details
//
// The work budget (docs/DESIGN.md "Work budget"), in builds with MOO_WORK_BUDGET: exact refusal and recovery at the
// boundary, sticky through pcall and coroutines, and the library's slow paths charged by what they read.

#include "lua.h"

#if MOO_WORK_BUDGET

#include "lualib.h"
#include "Luau/Compiler.h"
#include "doctest.h"

#include <string>

TEST_SUITE_BEGIN("workbudget");

namespace
{

struct Script
{
    lua_State* L;
    int64_t remaining = 0;

    explicit Script(const char* source)
        : L(luaL_newstate())
    {
        luaL_openlibs(L);
        std::string bytecode = Luau::compile(source);
        REQUIRE(luau_load(L, "=workbudget", bytecode.data(), bytecode.size(), 0) == 0);
        REQUIRE(lua_pcall(L, 0, 0, 0) == 0);
    }

    ~Script()
    {
        lua_close(L);
    }

    // calls the global function with size under an allowance; true if it ran to its end
    bool call(const char* name, int size, int64_t allowance)
    {
        lua_getglobal(L, name);
        lua_pushnumber(L, fixed_t(size) * 65536);
        remaining = allowance;
        lua_callbacks(L)->workremaining = &remaining;
        int status = lua_pcall(L, 1, 0, 0);
        lua_callbacks(L)->workremaining = nullptr;
        if (status != 0)
        {
            CHECK(std::string(lua_tostring(L, -1)).find("script budget exhausted") != std::string::npos);
            CHECK(remaining == -1);
            lua_pop(L, 1);
        }
        return status == 0;
    }

    // the units the call takes, checked to be the exact boundary
    int64_t cost(const char* name, int size)
    {
        const int64_t plenty = 100000000;
        REQUIRE(call(name, size, plenty));
        int64_t used = plenty - remaining;
        CHECK(call(name, size, used));
        CHECK(remaining == 0);
        CHECK_FALSE(call(name, size, used - 1));
        CHECK(call(name, size, used)); // a refusal leaves the state usable
        return used;
    }
};

const char* kWork = R"lua(
    local rep = string.rep
    function loop(n) local x = 0 for i = 1, n do x += i end end
    function plain(n) assert(not string.find(rep("a", n), "ab", 1, true)) end
    function pattern(n) assert(not string.find(rep("a", n), "a*b")) end
    function set(n) assert(string.find(rep("z", n), "[abcdefghz]+$")) end
    function balance(n) assert(string.find("(" .. rep("x", n) .. ")", "%b()")) end
    function back(n) local s = rep("y", n) assert(string.find(s .. s, "^(" .. s .. ")%1$")) end
    function sorted(n) local t = {} for i = 1, n do t[i] = (i * 7919) % 1009 end table.sort(t) end
    function strings(n) local t = {} for i = 1, 16 do t[i] = rep("s", n) .. (17 - i) end table.sort(t) end
    function chain(n)
        local t = {}
        for i = 1, n do t = setmetatable({}, {__index = t}) end
        assert(t.missing == nil)
    end
    function stubborn(n)
        while true do
            pcall(function() while true do end end)
        end
    end
    function yielding(n)
        local co = coroutine.wrap(function() while true do end end)
        co()
    end
)lua";

} // namespace

TEST_CASE("TheAllowanceIsExactAndGrowsWithTheWork")
{
    Script script(kWork);
    for (const char* name : {"loop", "plain", "pattern", "set", "balance", "back", "sorted", "strings", "chain"})
    {
        CAPTURE(name);
        int small = 16;
        int large = 64;
        CHECK(script.cost(name, large) > script.cost(name, small));
    }
}

TEST_CASE("ExhaustionIsNotCaughtAndReachesEveryCoroutine")
{
    Script script(kWork);
    CHECK_FALSE(script.call("stubborn", 0, 10000));
    CHECK_FALSE(script.call("yielding", 0, 10000));
}

TEST_CASE("NoAllowanceMetersNothing")
{
    Script script(kWork);
    lua_getglobal(script.L, "loop");
    lua_pushnumber(script.L, fixed_t(1000000000));
    CHECK(lua_pcall(script.L, 1, 0, 0) == 0);
}

TEST_SUITE_END();

#endif
