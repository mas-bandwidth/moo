// This file is part of the Luau programming language and is licensed under MIT License; see LICENSE.txt for details
// This code is based on Lua 5.x implementation licensed under MIT License; see lua_LICENSE.txt for details
#include "luaconf.h"
#include "lnumutils.h"

#include "lcommon.h"

#include <string.h>

// moo: Luau's Schubfach double printer (luai_num2str) is removed: moo has no double, and a number prints by moo's own
// exact formatter (moo_format.h, luai_fixed2str)

char* luai_int2str(char* buf, int64_t l)
{
    uint64_t val = (l < 0) ? ~(uint64_t)l + 1 : (uint64_t)l;

    int numDigits = 1;
    for (uint64_t cap = 10; (numDigits < 19) && (cap <= val); cap *= 10)
        numDigits++;

    int pos = (l < 0) ? numDigits : (numDigits - 1);
    buf[pos + 1] = 0;
    do
    {
        buf[pos--] = '0' + (val % 10);
        val /= 10;
    } while (val != 0);

    if (l < 0)
        buf[pos--] = '-';

    LUAU_ASSERT(pos == -1);

    return &buf[(l < 0) ? (numDigits + 1) : numDigits];
}
