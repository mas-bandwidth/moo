// This file is part of moo, a fork of the Luau programming language; moo's changes are licensed under MIT License; see LICENSE-moo.txt for details
//
// moo: the tests are hosts, and a host may hold doubles. moo itself has no floating point type or instruction: its
// boundary takes and gives IEEE-754 bit patterns (moo.h, moo_number.h). These helpers are the host's side of that:
// they copy a double's or a float's bits and call the bits API, so every test of the boundary rule runs the integer
// code the VM runs. They exist only in the tests.
#pragma once

#include "moo_number.h"

#include <stdint.h>
#include <string.h>

inline uint64_t hostDoubleBits(double x)
{
    uint64_t bits;
    memcpy(&bits, &x, sizeof(bits));
    return bits;
}

inline uint32_t hostFloatBits(float x)
{
    uint32_t bits;
    memcpy(&bits, &x, sizeof(bits));
    return bits;
}

// the boundary rule in: MOO_NUMBER_OK, _NAN, _INFINITE or _OUT_OF_RANGE (moo.h; 0 to 3); writes *out only on OK
inline int hostFromDouble(double x, int64_t* out)
{
    return moo_numfromdoublebits(hostDoubleBits(x), out); // what moo_fromdoublebits (moo.h) returns
}

inline int hostFromFloat(float x, int64_t* out)
{
    return moo_numfromfloatbits(hostFloatBits(x), out);
}

// the boundary rule in, saturating: NaN gives 0, an infinity or out-of-range value the nearest end of the domain
inline int64_t hostFromDoubleValue(double x)
{
    int64_t out = 0;
    int status = hostFromDouble(x, &out);
    if (status == 0) // MOO_NUMBER_OK
        return out;
    if (status == 1) // MOO_NUMBER_NAN
        return 0;
    return (hostDoubleBits(x) >> 63) ? MOO_NUMBER_MIN : MOO_NUMBER_MAX;
}

// the boundary rule out
inline double hostToDouble(int64_t n)
{
    uint64_t bits = moo_numtodoublebits(n);
    double d;
    memcpy(&d, &bits, sizeof(d));
    return d;
}

inline float hostToFloat(int64_t n)
{
    uint32_t bits = moo_numtofloatbits(n);
    float f;
    memcpy(&f, &bits, sizeof(f));
    return f;
}
