// This file is part of the Luau programming language and is licensed under MIT License; see LICENSE.txt for details
// This code is based on Lua 5.x implementation licensed under MIT License; see lua_LICENSE.txt for details
#pragma once

#include "moo_number.h"
#include "moo_format.h"
#include "moo_parse.h"
#include "moo_pow.h"

#include "fixed/fixed_math.h"

#include <cstdint>

// moo: a number is Q48.16 (moo_number.h). Division, floor division and remainder by zero raise "division by
// zero" in the caller before these run.
#define luai_numadd(a, b) moo_numadd(a, b)
#define luai_numsub(a, b) moo_numsub(a, b)
#define luai_nummul(a, b) moo_nummul(a, b)
#define luai_numdiv(a, b) moo_numdiv(a, b)
#define luai_numunm(a) moo_numunm(a)

// moo: pow, one definition for the ^ operator, math.pow and its fastcall (docs/DESIGN.md "pow and ^"). An integer
// exponent is moo_pow_int, exact, rounded once. A fractional exponent is fixPow = fixExp2(exponent * fixLog2(base));
// 0 ^ negative is division by zero as for an integer, a negative base is an error, and fixPow's MOO_NUMBER_MAX is
// saturation. Returns a MOO_POW_ status, *out the release value.
inline int moo_numpow(fixed_t a, fixed_t b, fixed_t* out)
{
    if (moo_numisinteger(b))
        return moo_pow_int(a, b >> MOO_NUMBER_FRACTION_BITS, out);

    if (a == 0 && b < 0)
    {
        *out = 0;
        return MOO_POW_DIVISION_BY_ZERO;
    }

    if (a < 0)
    {
        *out = 0;
        return MOO_POW_NEGATIVE_BASE;
    }

    *out = fixPow(a, b);
    return *out == MOO_NUMBER_MAX ? MOO_POW_SATURATED : MOO_POW_OK;
}

// moo: the error a MOO_POW_ status raises in this build, or nullptr. Saturation raises only when checked.
inline const char* moo_numpowerror(int status)
{
    switch (status)
    {
    case MOO_POW_DIVISION_BY_ZERO:
        return "division by zero";
    case MOO_POW_NEGATIVE_BASE:
        return "pow of a negative number to a fractional power";
#if MOO_OVERFLOW_ERRORS
    case MOO_POW_SATURATED:
        return "number overflow in '^'";
#endif
    default:
        return nullptr;
    }
}

// moo: with MOO_OVERFLOW_ERRORS an operation that would saturate leaves the fast path (luai_numnosat is false)
// and luaV_doarithimpl raises "number overflow in '<op>'". In release luai_numnosat is true and evaluates
// nothing. ^ leaves the fast path on any moo_numpowerror.
#if MOO_OVERFLOW_ERRORS
#define luai_numaddsat(a, b) moo_numaddsaturates(a, b)
#define luai_numsubsat(a, b) moo_numsubsaturates(a, b)
#define luai_nummulsat(a, b) moo_nummulsaturates(a, b)
#define luai_numdivsat(a, b) moo_numdivsaturates(a, b)
#define luai_numidivsat(a, b) moo_numidivsaturates(a, b)
#define luai_numnosat(op, a, b) (!luai_num##op##sat(a, b))
#else
#define luai_numnosat(op, a, b) (true)
#endif
#define luai_numisnan(a) (false)
#define luai_numeq(a, b) ((a) == (b))
#define luai_numlt(a, b) ((a) < (b))
#define luai_numle(a, b) ((a) <= (b))
#define luai_inteq(a, b) ((a) == (b))

inline fixed_t luai_nummod(fixed_t a, fixed_t b)
{
    return moo_nummod(a, b);
}

inline fixed_t luai_numidiv(fixed_t a, fixed_t b)
{
    return moo_numidiv(a, b);
}

// moo: integer-valued check, and toward zero clamped to the int range (docs/DESIGN.md "Exact integers")
#define luai_numisint(d) moo_numisinteger(d)
#define luai_num2int(i, d) ((i) = (int)moo_numclampint(moo_numtrunc(d)))

#define luai_num2long(i, d) ((i) = moo_numtrunc(d))

// moo: the integer part, toward zero, modulo 2^32: defined for every number. Luau's double helpers (luai_fabs,
// luai_signd, luai_clampd, luai_lerpd and the rest) and its MSVC x87 conversion are removed with every double.
#define luai_num2unsigned(i, n) ((i) = (unsigned)(uint64_t)moo_numtrunc(n))

#define LUAI_MAXNUM2STR 48
#define LUAI_MAXINT2STR 30

// moo: the shortest decimal that reads back to exactly the number (moo_format.h)
inline char* luai_fixed2str(char* buf, fixed_t n)
{
    return moo_numtostr(buf, n);
}
LUAI_FUNC char* luai_int2str(char* buf, int64_t n);

// moo: no luai_str2num (strtod): a string converts by moo_numparse (moo_parse.h)
#define luai_str2long(s, p, base) strtoll((s), (p), base)
