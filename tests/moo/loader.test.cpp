// This file is part of moo, a fork of the Luau programming language; moo's changes are licensed under MIT License; see LICENSE-moo.txt for details
//
// The bytecode loader under an allocator that runs out. A VM allocation failure leaves luau_load by longjmp in a
// LUA_USE_LONGJMP build, which runs no destructor, so nothing in that region may own memory.

#include "lua.h"
#include "lualib.h"
#include "Luau/Bytecode.h"
#include "Luau/BytecodeBuilder.h"
#include "Luau/Compiler.h"
#include "doctest.h"

#include <stdlib.h>
#include <string>

TEST_SUITE_BEGIN("loader");

namespace
{

// fails every allocation from the failAt-th on, and counts the blocks the VM still holds
struct FailingHeap
{
    int allocations = 0;
    int failAt = 0; // 0: never
    int live = 0;
};

void* failingAlloc(void* ud, void* ptr, size_t osize, size_t nsize)
{
    FailingHeap* heap = static_cast<FailingHeap*>(ud);
    if (nsize == 0)
    {
        if (ptr)
            heap->live--;
        free(ptr);
        return nullptr;
    }
    if (nsize > osize && heap->failAt != 0 && ++heap->allocations >= heap->failAt)
        return nullptr;
    void* fresh = realloc(ptr, nsize);
    if (fresh && !ptr)
        heap->live++;
    return fresh;
}

} // namespace

// a constant table with nil values is the shape the loader replays
TEST_CASE("LoadThatRunsOutOfMemoryHoldsNothing")
{
    std::string bytecode = Luau::compile("local t = {a = 1, b = nil, c = 2, d = nil, e = 3} local order = '' "
                                         "for k, v in pairs(t) do order ..= k end assert(t.b == nil and t.d == nil) return order");

    bool loaded = false;
    for (int failAt = 1; !loaded; ++failAt)
    {
        REQUIRE(failAt < 1000);
        FailingHeap heap;
        lua_State* L = lua_newstate(failingAlloc, &heap);
        REQUIRE(L != nullptr);
        luaL_openlibs(L);
        heap.allocations = 0;
        heap.failAt = failAt;
        loaded = luau_load(L, "=loader", bytecode.data(), bytecode.size(), 0) == 0;
        heap.failAt = 0;
        if (loaded)
        {
            REQUIRE(lua_pcall(L, 0, 1, 0) == 0);
            CHECK(std::string(lua_tostring(L, -1)) == "ace");
        }
        lua_close(L);
        CAPTURE(failAt);
        CHECK(heap.live == 0);
    }
}

#ifdef NDEBUG
// A malformed chunk: the loader raises in the middle of a constant table, which in a LUA_USE_LONGJMP build is a jump.
// Bytecode is trusted, so luau_load's answer is not checked here (an assert build stops on it), only what is left.
TEST_CASE("ATableConstantWithANilKeyHoldsNothing")
{
    Luau::BytecodeBuilder builder;
    uint32_t function = builder.beginFunction(0, true);

    int32_t nil = builder.addConstantNil();
    Luau::BytecodeBuilder::TableShape shape;
    shape.keys[0] = nil;
    shape.constants[0] = nil;
    shape.length = 1;
    shape.hasConstants = true;
    REQUIRE(builder.addConstantTable(shape) >= 0);

    builder.emitABC(LOP_RETURN, 0, 1, 0);
    builder.endFunction(1, 0);
    builder.setMainFunction(function);
    builder.finalize();
    const std::string& bytecode = builder.getBytecode();

    FailingHeap heap;
    lua_State* L = lua_newstate(failingAlloc, &heap);
    REQUIRE(L != nullptr);
    luau_load(L, "=loader", bytecode.data(), bytecode.size(), 0);
    lua_close(L);
    CHECK(heap.live == 0);
}
#endif

TEST_SUITE_END();
