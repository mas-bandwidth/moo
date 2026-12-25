// This file is part of moo, a fork of the Luau programming language; moo's changes are licensed under MIT License; see LICENSE-moo.txt for details
//
// moo_statedigest (moo.h, docs/DESIGN.md "State digest"): hosts record it, so scheme 1's values are pinned here and
// every platform must give them.

#include "lua.h"
#include "lualib.h"
#include "moo.h"
#include "Luau/Compiler.h"
#include "doctest.h"

#include <stdlib.h>
#include <string.h>
#include <string>

TEST_SUITE_BEGIN("statedigest");

namespace
{

// every kind of state the digest reads: tables with array, hash and deleted entries, closures sharing an upvalue,
// a suspended coroutine, strings, a buffer, value types and the random generator
const char* kWorld = R"(
    local shared = 0
    local function bump() shared += 1 return shared end
    local t = {1, 2, 3, name = "digest", [vec3.create(1, 2, 3)] = true}
    local key, other = {}, {}
    t[key] = bump
    t[other] = function() return shared end
    t.gone = 1
    t.gone = nil
    t[key] = nil
    local co = coroutine.create(function(a) local b = coroutine.yield(a + bump()) return b end)
    coroutine.resume(co, 2.5)
    local b = buffer.create(13)
    buffer.writeu32(b, 0, 12345)
    math.randomseed(7)
    world = {t = t, key = key, co = co, b = b, r = math.random(), s = string.rep("x", 40)}
)";

struct State
{
    lua_State* L;

    explicit State(const char* source)
        : L(luaL_newstate())
    {
        moo_setrandomseed(L, 1);
        luaL_openlibs(L);
        run(source);
    }

    ~State()
    {
        lua_close(L);
    }

    void run(const char* source)
    {
        std::string bytecode = Luau::compile(source);
        REQUIRE(luau_load(L, "=statedigest", bytecode.data(), bytecode.size(), 0) == 0);
        REQUIRE(lua_pcall(L, 0, 0, 0) == 0);
    }

    uint64_t digest()
    {
        uint64_t value = 0;
        int top = lua_gettop(L);
        REQUIRE(moo_statedigest(L, &value) == MOO_STATE_DIGEST_PARTIAL);
        CHECK(lua_gettop(L) == top);
        return value;
    }

    uint64_t deletedKeys()
    {
        uint64_t value = 0;
        REQUIRE(moo_statedigest_deletedkeys(L, &value) == MOO_STATE_DIGEST_PARTIAL);
        return value;
    }
};

uint64_t untouched = 0;

int digestWhileRunning(lua_State* L)
{
    uint64_t value = 17;
    lua_pushboolean(L, moo_statedigest(L, &value) == MOO_STATE_DIGEST_INVALID);
    untouched = value;
    return 1;
}

} // namespace

// the collector's accounting is part of the digest, and the work budget adds to it
TEST_CASE("SchemeOneDigestsArePinned")
{
#if MOO_WORK_BUDGET
    const uint64_t plain = 15849552951679989234ull, keys = 902677478582486178ull;
    const uint64_t collected = 10048089091928579292ull, collectedKeys = 9953727911418285639ull;
#else
    const uint64_t plain = 9520236155965232564ull, keys = 3634194846397918383ull;
    const uint64_t collected = 15217791016800110537ull, collectedKeys = 979833006661379449ull;
#endif
    State world(kWorld);
    CHECK(world.digest() == plain);
    CHECK(world.deletedKeys() == keys);

    lua_gc(world.L, LUA_GCCOLLECT, 0);
    CHECK(world.digest() == collected);
    CHECK(world.deletedKeys() == collectedKeys);
}

TEST_CASE("TheDigestSeesAChangeAndChangesNothing")
{
    State a(kWorld);
    State b(kWorld);
    CHECK(a.digest() == b.digest());
    CHECK(a.digest() == a.digest());

    b.run("world.t[2] = 4");
    a.run("world.t[2] = 2");
    CHECK(a.digest() != b.digest());
}

TEST_CASE("TheDigestRefusesNullAndARunningState")
{
    State world("");
    uint64_t value = 17;
    CHECK(moo_statedigest(nullptr, &value) == MOO_STATE_DIGEST_INVALID);
    CHECK(value == 17);
    CHECK(moo_statedigest(world.L, nullptr) == MOO_STATE_DIGEST_INVALID);

    lua_pushcfunction(world.L, digestWhileRunning, "digestWhileRunning");
    lua_setglobal(world.L, "probe");
    world.run("assert(probe())");
    CHECK(untouched == 17);
}

namespace
{

// new memory is filled with ones, so an unset value reads as a pointer, and no block over 100000 bytes (a page is smaller) can be had
void* junkAlloc(void* ud, void* ptr, size_t osize, size_t nsize)
{
    if (nsize == 0)
    {
        free(ptr);
        return nullptr;
    }
    if (nsize > 100000 && *static_cast<bool*>(ud))
        return nullptr;
    void* fresh = realloc(ptr, nsize);
    if (fresh && nsize > osize)
        memset(static_cast<char*>(fresh) + osize, 1, nsize - osize);
    return fresh;
}

int nothing(lua_State*)
{
    return 0;
}

int pushUnnamable(lua_State* L)
{
    // static: the failure is a longjmp in a LUA_USE_LONGJMP build, which would not destroy a local
    static const std::string name(200000, 'n');
    for (int i = 0; i < 4; ++i)
        lua_pushboolean(L, 1);
    lua_pushcclosurek(L, nothing, name.c_str(), 4, nullptr);
    return 0;
}

} // namespace

// the closure exists before its debug name does: if the name cannot be allocated, its captures are still values
TEST_CASE("ACClosureThatFailsHalfMadeCanBeRead")
{
    bool limit = false;
    lua_State* L = lua_newstate(junkAlloc, &limit);
    REQUIRE(L != nullptr);
    lua_pushcfunction(L, pushUnnamable, "pushUnnamable");
    limit = true;
    CHECK(lua_pcall(L, 0, 0, 0) == LUA_ERRMEM);
    limit = false;
    lua_settop(L, 0);
    uint64_t value = 0;
    CHECK(moo_statedigest(L, &value) == MOO_STATE_DIGEST_PARTIAL);
    lua_close(L);
}

TEST_SUITE_END();
