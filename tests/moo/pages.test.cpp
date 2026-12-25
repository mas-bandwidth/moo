// This file is part of moo, a fork of the Luau programming language; moo's changes are licensed under MIT License; see LICENSE-moo.txt for details
//
// The VM's pages and a host's own allocator. The VM poisons the blocks of a page it has not handed out, for
// AddressSanitizer; a page it gives back must be clean, because an allocator other than free() reuses the bytes as
// they are. Only an AddressSanitizer build can see it (CI's checked job has one).

#include "lua.h"
#include "lualib.h"
#include "Luau/Compiler.h"
#include "doctest.h"

#include <stdlib.h>
#include <string>

#if defined(__SANITIZE_ADDRESS__)
#define MOO_TEST_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define MOO_TEST_ASAN 1
#endif
#endif

#ifdef MOO_TEST_ASAN
#include <sanitizer/asan_interface.h>

TEST_SUITE_BEGIN("pages");

namespace
{

struct Host
{
    int returned = 0;
    int poisoned = 0;
};

void* hostAlloc(void* ud, void* ptr, size_t osize, size_t nsize)
{
    Host* host = static_cast<Host*>(ud);
    if (nsize == 0)
    {
        if (ptr)
        {
            host->returned++;
            if (__asan_region_is_poisoned(ptr, osize))
                host->poisoned++;
        }
        free(ptr);
        return nullptr;
    }
    return realloc(ptr, nsize);
}

} // namespace

TEST_CASE("NoBlockComesBackToTheHostPoisoned")
{
    Host host;
    lua_State* L = lua_newstate(hostAlloc, &host);
    REQUIRE(L != nullptr);
    luaL_openlibs(L);

    // many small objects, then none: pages fill, empty and go back while the state lives, and the rest at lua_close
    std::string bytecode = Luau::compile("local t = {} for i = 1, 20000 do t[i] = {tostring(i)} end");
    REQUIRE(luau_load(L, "=pages", bytecode.data(), bytecode.size(), 0) == 0);
    REQUIRE(lua_pcall(L, 0, 0, 0) == 0);
    lua_gc(L, LUA_GCCOLLECT, 0);
    CHECK(host.returned > 0);

    lua_close(L);
    CHECK(host.poisoned == 0);
}

TEST_SUITE_END();

#endif
