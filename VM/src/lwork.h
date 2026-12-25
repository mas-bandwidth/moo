// This file is part of moo, a fork of the Luau programming language; moo's changes are licensed under MIT License; see LICENSE-moo.txt for details
//
// The work budget (docs/DESIGN.md "Work budget"). Every coroutine of a state draws on one allowance. Running out is
// sticky: a script's pcall catches the error, and the next charge raises it again. With MOO_WORK_BUDGET 0 nothing
// is charged and these compile away.
#pragma once

#include "ldebug.h"
#include "lstate.h"

inline bool moo_metered(lua_State* L)
{
#if MOO_WORK_BUDGET
    return L->global->cb.workremaining != nullptr;
#else
    (void)L;
    return false;
#endif
}

// takes cost from the allowance; true when it was not there
inline bool moo_workexhausted(lua_State* L, size_t cost)
{
#if MOO_WORK_BUDGET
    int64_t* remaining = L->global->cb.workremaining;
    if (!remaining)
        return false;
    if (*remaining >= 0 && uint64_t(*remaining) >= cost)
    {
        *remaining -= int64_t(cost);
        return false;
    }
    *remaining = -1;
    return true;
#else
    (void)L;
    (void)cost;
    return false;
#endif
}

inline void moo_chargework(lua_State* L, size_t cost)
{
    if (LUAU_UNLIKELY(moo_workexhausted(L, cost)))
        luaG_runerror(L, "script budget exhausted");
}
