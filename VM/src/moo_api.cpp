// This file is part of moo, a fork of the Luau programming language; moo's changes are licensed under MIT License; see LICENSE-moo.txt for details
#include "moo.h"

#include "lapi.h"
#include "lobject.h"
#include "lstate.h"
#include "moo_number.h"


uint64_t moo_objectseq(lua_State* L, int idx)
{
    const TValue* o = luaA_toobject(L, idx);
    return o && iscollectable(o) ? gcvalue(o)->gch.gcseq : 0;
}

int moo_fromdoublebits(uint64_t bits, int64_t* out)
{
    return moo_numfromdoublebits(bits, out);
}

int moo_fromfloatbits(uint32_t bits, int64_t* out)
{
    return moo_numfromfloatbits(bits, out);
}

uint64_t moo_todoublebits(int64_t n)
{
    return moo_numtodoublebits(n);
}

uint32_t moo_tofloatbits(int64_t n)
{
    return moo_numtofloatbits(n);
}
