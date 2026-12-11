// This file is part of moo, a fork of the Luau programming language; moo's changes are licensed under MIT License; see LICENSE-moo.txt for details
//
// The boundary: a host double or float converts to Q48.16 by the one rule (nearest, ties to even,
// saturating, NaN to 0), and a number converts back the same way (docs/DESIGN.md "Boundary").

#include "moo_number.h"
#include "MooHostFloat.h"
#include "moo.h"
#include "MooWide.h"
#include "doctest.h"
#include "lualib.h"
#include "lgc.h"

#include <stdint.h>
#include <string.h>
#include <limits>
#include <string>

TEST_SUITE_BEGIN("boundary");

// the golden hash of BoundaryBitsDeterminismHash, the same on every platform
static const uint64_t kBoundaryBitsHash = 671346716736810174ull;

// The boundary out of the VM: moo_numtofloatbits / moo_numtodoublebits (Common/include/moo_number.h)
// and moo_tofloatbits / moo_todoublebits (VM/include/moo.h; the tests reach them through tests/MooHostFloat.h) encode a Q48.16 value to the nearest IEEE-754
// binary32 / binary64 bit pattern, ties to even, in integer arithmetic (docs/DESIGN.md, "Boundary").
// The oracle in this file recomputes the bits from first principles in MooWide 128-bit arithmetic
// (tests/MooWide.h), never __int128 and never the function under test.

namespace
{

int bitlen(uint64_t m)
{
    int b = 0;
    for (uint64_t x = m; x; x >>= 1)
        b += 1;
    return b;
}

// binary32 bits nearest m/2^16, ties to even, from first principles (exact rational comparison of the two
// candidate floats, in MooWide arithmetic)
uint32_t refFloatBits(uint64_t m, bool neg)
{
    if (m == 0)
        return 0;
    int E = bitlen(m) - 17;
    uint64_t S_lo = 7 - E >= 0 ? m << (7 - E) : m >> (E - 7);
    int cmp;
    if (E >= 8)
    {
        uint64_t rhs = (2 * S_lo + 1) << (E - 8);
        cmp = (m > rhs) - (m < rhs);
    }
    else
    {
        MooWide lhs = MooWide::from(int64_t(m)).shl(8 - E);
        MooWide rhs = MooWide::from(int64_t(2 * S_lo + 1));
        cmp = (rhs < lhs) - (lhs < rhs);
    }
    uint64_t S;
    if (cmp > 0)
        S = S_lo + 1;
    else if (cmp < 0)
        S = S_lo;
    else
        S = (S_lo & 1) ? S_lo + 1 : S_lo;
    if (S == (uint64_t(1) << 24))
    {
        S = uint64_t(1) << 23;
        E += 1;
    }
    uint32_t bits = uint32_t(E + 127) << 23 | uint32_t(S - (uint64_t(1) << 23));
    return neg ? bits | 0x80000000u : bits;
}

// binary64 bits nearest m/2^16, ties to even, from first principles
uint64_t refDoubleBits(uint64_t m, bool neg)
{
    if (m == 0)
        return 0;
    int E = bitlen(m) - 17;
    uint64_t S_lo = 36 - E >= 0 ? m << (36 - E) : m >> (E - 36);
    int cmp;
    if (E >= 37)
    {
        uint64_t rhs = (2 * S_lo + 1) << (E - 37);
        cmp = (m > rhs) - (m < rhs);
    }
    else
    {
        MooWide lhs = MooWide::from(int64_t(m)).shl(37 - E);
        MooWide rhs = MooWide::from(int64_t(2 * S_lo + 1));
        cmp = (rhs < lhs) - (lhs < rhs);
    }
    uint64_t S;
    if (cmp > 0)
        S = S_lo + 1;
    else if (cmp < 0)
        S = S_lo;
    else
        S = (S_lo & 1) ? S_lo + 1 : S_lo;
    if (S == (uint64_t(1) << 53))
    {
        S = uint64_t(1) << 52;
        E += 1;
    }
    uint64_t bits = uint64_t(E + 1023) << 52 | (S - (uint64_t(1) << 52));
    return neg ? bits | 0x8000000000000000ull : bits;
}

// the nearest Q48.16 value to the float whose bits are given, ties to even, exact (independent of hostFromFloat)
int64_t refNearestQ(uint32_t bits)
{
    bool neg = bits >> 31;
    int E = int((bits >> 23) & 0xff) - 127;
    uint64_t S = (bits & 0x7fffffu) | 0x800000u;
    uint64_t q;
    if (E - 7 >= 0)
        q = S << (E - 7);
    else
    {
        int drop = 7 - E;
        q = S >> drop;
        uint64_t rest = S & ((uint64_t(1) << drop) - 1);
        uint64_t half = uint64_t(1) << (drop - 1);
        if (rest > half || (rest == half && (q & 1)))
            q += 1;
    }
    return neg ? -int64_t(q) : int64_t(q);
}

uint64_t rngState = 0x123456789abcdef0ull;
uint64_t rng()
{
    rngState = rngState * 6364136223846793005ull + 1442695040888963407ull;
    return rngState;
}

} // namespace

// DESIGN.md "Boundary" and "Layer 3 as built": the boundary rule out of the VM is the nearest float bit
// pattern, ties to even, in integer arithmetic; every Q48.16 value is finite in both formats.
TEST_CASE("BoundaryToFloatIsNearestTiesToEven")
{
    // exact values: 0, 1, -1, the domain ends, 1 raw, and every power of two raw
    struct
    {
        int64_t raw;
        uint32_t bits;
    } exact[] = {
        { 0, 0x00000000u },
        { MOO_NUMBER_ONE, 0x3F800000u }, // 1.0
        { -MOO_NUMBER_ONE, 0xBF800000u }, // -1.0
        { 1, 0x37800000u }, // 2^-16
        { MOO_NUMBER_MAX, 0x57000000u }, // 2^47
        { -MOO_NUMBER_MAX, 0xD7000000u }, // -2^47
    };
    for (const auto& c : exact)
    {
        uint64_t m = c.raw < 0 ? uint64_t(0) - uint64_t(c.raw) : uint64_t(c.raw);
        CHECK(moo_numtofloatbits(c.raw) == c.bits);
        CHECK(moo_numtofloatbits(c.raw) == refFloatBits(m, c.raw < 0));
        CHECK(moo_numtodoublebits(c.raw) == refDoubleBits(m, c.raw < 0));
    }

    for (int k = 0; k <= 62; ++k)
    {
        fixed_t raw = fixed_t(1) << k;
        uint64_t m = uint64_t(raw);
        CHECK(moo_numtofloatbits(raw) == refFloatBits(m, false));
        CHECK(moo_numtodoublebits(raw) == refDoubleBits(m, false));
    }

    // ties: a raw value exactly halfway between two floats rounds to the even mantissa. Construct the
    // midpoint of floats with significands S and S+1 at exponent E (E >= 8 so the midpoint is a raw
    // integer): raw = (2S+1) * 2^(E-8).
    for (int E = 8; E <= 16; ++E)
    {
        for (uint64_t S : {uint64_t(0x800000u), uint64_t(0x800001u), uint64_t(0x900000u),
                            uint64_t(0xFFFFFFu), uint64_t(0xFFFFFEu)})
        {
            fixed_t raw = fixed_t((2 * S + 1) << (E - 8));
            CHECK(moo_numtofloatbits(raw) == refFloatBits(uint64_t(raw < 0 ? -raw : raw), raw < 0));
        }
    }
}

// DESIGN.md "Boundary": for seeded raw values, hostFromFloat(hostToFloat(n)) is the nearest Q48.16 to the
// float and hostToFloat(hostFromFloat-result) is idempotent; the independent oracle agrees on every sample.
TEST_CASE("BoundaryToFloatSeeded")
{
    for (uint64_t i = 0; i < (uint64_t(1) << 20); ++i)
    {
        int64_t n = int64_t(rng() % uint64_t(INT64_MAX)) * (rng() & 1 ? 1 : -1);
        uint32_t bits = moo_numtofloatbits(n);
        uint64_t m = n < 0 ? uint64_t(0) - uint64_t(n) : uint64_t(n);
        CHECK(bits == refFloatBits(m, n < 0));

        float f = hostToFloat(n);
        int64_t q = 0;
        int status = hostFromFloat(f, &q);
        CHECK(status == MOO_NUMBER_OK);
        CHECK(q == refNearestQ(bits));
        CHECK(hostToFloat(q) == f);
    }
}

// Layer 4: the temporary double bridge is deleted (docs/DESIGN.md "Layer 3 as built", "TEMPORARY bridges";
// docs/DETERMINISM.md item 7). The two helpers moo_numbridgefromdouble / moo_numbridgetodouble no longer
// exist; the remaining conversions are the permanent boundary rule (moo_number.h moo_numfromdoublebits,
// moo_numtodoublebits) and these cases pin the values MOO.Test can reach without the bridge.

namespace
{

constexpr int64_t kOne = 65536LL;
constexpr int64_t kMax = INT64_MAX;
constexpr int64_t kMin = -INT64_MAX;

} // namespace

TEST_CASE("BoundaryOutValues")
{
    // hostToDouble is the exact value raw / 2^16; 2^-16 is a power of two, so these are exact
    CHECK(hostToDouble(0) == 0.0);
    CHECK(hostToDouble(1) == 1.0 / 65536.0);
    CHECK(hostToDouble(-1) == -1.0 / 65536.0);
    CHECK(hostToDouble(kOne) == 1.0);
    CHECK(hostToDouble(-98304) == -1.5);
    CHECK(hostToDouble(kMax) == double(kMax) / 65536.0);
    CHECK(hostToDouble(kMin) == double(kMin) / 65536.0);
}

TEST_CASE("BoundaryInValues")
{
    // the boundary rule into the VM: nearest Q48.16, ties to even
    CHECK(hostFromDoubleValue(0.0) == 0);
    CHECK(hostFromDoubleValue(1.0) == kOne);
    CHECK(hostFromDoubleValue(-1.5) == -98304);
    CHECK(hostFromDoubleValue(0.1) == 6554); // 0.1 * 65536 = 6553.6, nearest is 6554
    CHECK(hostFromDoubleValue(-0.1) == -6554);
    CHECK(hostFromDoubleValue(1.5 / 65536.0) == 2);  // a tie, even
    CHECK(hostFromDoubleValue(2.5 / 65536.0) == 2);  // a tie, even
    CHECK(hostFromDoubleValue(3.5 / 65536.0) == 4);  // a tie, even
    CHECK(hostFromDoubleValue(140737488355328.0) == kMax);  // 2^47 is out of range
    CHECK(hostFromDoubleValue(-140737488355328.0) == kMin); // -2^47 is out of range
}

TEST_CASE("BoundaryNonFinite")
{
    // NaN gives 0, an infinity saturates (the boundary contract in moo.h)
    CHECK(hostFromDoubleValue(std::numeric_limits<double>::quiet_NaN()) == 0);
    CHECK(hostFromDoubleValue(std::numeric_limits<double>::infinity()) == kMax);
    CHECK(hostFromDoubleValue(-std::numeric_limits<double>::infinity()) == kMin);
}

TEST_CASE("BoundaryHeapDumpUsesExactFormatter")
{
    // moo: enumerate a live table's collectable values through lgcdebug.cpp's enumtable path.
    // The fractional edge catches a regression to %.14g: that would print 0.10000610351563.
    lua_State* L = luaL_newstate();
    REQUIRE(L != nullptr);
    lua_createtable(L, 0, 2);
    lua_pushnumber(L, lua_Number(-98304));
    lua_pushstring(L, "negative");
    lua_settable(L, -3);
    lua_pushnumber(L, lua_Number(6554));
    lua_pushstring(L, "fractional");
    lua_settable(L, -3);

    struct EdgeNames
    {
        bool negative = false;
        bool fractional = false;
    } names;
    luaC_enumheap(
        L, &names,
        [](void*, void*, uint8_t, uint8_t, size_t, const char*) {},
        [](void* context, void*, void*, const char* name)
        {
            EdgeNames& seen = *static_cast<EdgeNames*>(context);
            if (name && strcmp(name, "-1.5") == 0)
                seen.negative = true;
            if (name && strcmp(name, "0.1") == 0)
                seen.fractional = true;
        });
    CHECK(names.negative);
    CHECK(names.fractional);
    lua_close(L);
}

// The boundary in, as bits (moo.h moo_fromdoublebits / moo_fromfloatbits, moo_number.h moo_numfromieeebits): the host hands
// over an IEEE-754 bit pattern and moo decodes it in integer arithmetic. moo has no floating point type or instruction
// (docs/DESIGN.md "Boundary"), so these cases give the bits, the status and the raw value, exactly.
namespace
{
struct BitsCase
{
    uint64_t bits;
    int status;
    int64_t raw;
};
} // namespace

TEST_CASE("BoundaryBitsDoubleExact")
{
    const BitsCase cases[] = {
        {0x0000000000000000ull, MOO_NUMBER_OK, 0},                         // +0
        {0x8000000000000000ull, MOO_NUMBER_OK, 0},                         // -0 is 0
        {0x3FF0000000000000ull, MOO_NUMBER_OK, 65536},                     // 1
        {0xBFF8000000000000ull, MOO_NUMBER_OK, -98304},                    // -1.5
        {0x3FB999999999999Aull, MOO_NUMBER_OK, 6554},                      // 0.1: 6553.6 units, nearest 6554
        {0x3EF0000000000000ull, MOO_NUMBER_OK, 1},                         // 2^-16, one unit
        {0x3EE0000000000000ull, MOO_NUMBER_OK, 0},                         // 2^-17, half a unit: a tie, to even 0
        {0x3EE0000000000001ull, MOO_NUMBER_OK, 1},                         // just above half a unit
        {0x3EDFFFFFFFFFFFFFull, MOO_NUMBER_OK, 0},                         // just below half a unit
        {0x3EF8000000000000ull, MOO_NUMBER_OK, 2},                         // 1.5 units: a tie, to even 2
        {0x3F04000000000000ull, MOO_NUMBER_OK, 2},                         // 2.5 units: a tie, to even 2
        {0xBEF8000000000000ull, MOO_NUMBER_OK, -2},                        // -1.5 units: ties to even, symmetric
        {0x0000000000000001ull, MOO_NUMBER_OK, 0},                         // the smallest subnormal
        {0x000FFFFFFFFFFFFFull, MOO_NUMBER_OK, 0},                         // the largest subnormal
        {0x42DFFFFFFFFFFFFFull, MOO_NUMBER_OK, 9223372036854774784LL},     // 2^47 - 2^-6, the largest double in range
        {0xC2DFFFFFFFFFFFFFull, MOO_NUMBER_OK, -9223372036854774784LL},    // its negation
        {0x42E0000000000000ull, MOO_NUMBER_OUT_OF_RANGE, 0},               // 2^47: raw 2^63 is out of range
        {0xC2E0000000000000ull, MOO_NUMBER_OUT_OF_RANGE, 0},               // -2^47: raw -2^63 is outside [-INT64_MAX, INT64_MAX]
        {0x7FEFFFFFFFFFFFFFull, MOO_NUMBER_OUT_OF_RANGE, 0},               // the largest double
        {0x7FF0000000000000ull, MOO_NUMBER_INFINITE, 0},                   // +inf
        {0xFFF0000000000000ull, MOO_NUMBER_INFINITE, 0},                   // -inf
        {0x7FF8000000000000ull, MOO_NUMBER_NAN, 0},                        // quiet NaN
        {0xFFF8000000000000ull, MOO_NUMBER_NAN, 0},                        // negative quiet NaN
        {0x7FF0000000000001ull, MOO_NUMBER_NAN, 0},                        // signalling NaN
    };

    for (const BitsCase& c : cases)
    {
        INFO(c.bits);
        int64_t out = 0x5A5A5A5A;
        int status = moo_fromdoublebits(c.bits, &out);
        CHECK_EQ(status, c.status);
        if (c.status == MOO_NUMBER_OK)
            CHECK_EQ(out, c.raw);
        else
            CHECK_EQ(out, 0x5A5A5A5A); // *out is written only on OK
    }
}

TEST_CASE("BoundaryBitsFloatExact")
{
    const BitsCase cases[] = {
        {0x00000000u, MOO_NUMBER_OK, 0},                       // +0
        {0x80000000u, MOO_NUMBER_OK, 0},                       // -0 is 0
        {0x3F800000u, MOO_NUMBER_OK, 65536},                   // 1
        {0xBFC00000u, MOO_NUMBER_OK, -98304},                  // -1.5
        {0x3DCCCCCDu, MOO_NUMBER_OK, 6554},                    // 0.1f is 0.100000001490116..., 6553.6001 units
        {0x37800000u, MOO_NUMBER_OK, 1},                       // 2^-16
        {0x37000000u, MOO_NUMBER_OK, 0},                       // 2^-17: a tie, to even 0
        {0x37000001u, MOO_NUMBER_OK, 1},                       // just above half a unit
        {0x36FFFFFFu, MOO_NUMBER_OK, 0},                       // just below half a unit
        {0x37C00000u, MOO_NUMBER_OK, 2},                       // 1.5 units: a tie, to even 2
        {0x38200000u, MOO_NUMBER_OK, 2},                       // 2.5 units: a tie, to even 2
        {0x00000001u, MOO_NUMBER_OK, 0},                       // the smallest subnormal
        {0x56FFFFFFu, MOO_NUMBER_OK, 9223371487098961920LL},   // 2^47 - 2^23, the largest float in range
        {0xD6FFFFFFu, MOO_NUMBER_OK, -9223371487098961920LL},  // its negation
        {0x57000000u, MOO_NUMBER_OUT_OF_RANGE, 0},             // 2^47
        {0x7F7FFFFFu, MOO_NUMBER_OUT_OF_RANGE, 0},             // the largest float
        {0x7F800000u, MOO_NUMBER_INFINITE, 0},                 // +inf
        {0xFF800000u, MOO_NUMBER_INFINITE, 0},                 // -inf
        {0x7FC00000u, MOO_NUMBER_NAN, 0},                      // quiet NaN
        {0x7F800001u, MOO_NUMBER_NAN, 0},                      // signalling NaN
    };

    for (const BitsCase& c : cases)
    {
        INFO(c.bits);
        int64_t out = 0x5A5A5A5A;
        int status = moo_fromfloatbits(uint32_t(c.bits), &out);
        CHECK_EQ(status, c.status);
        if (c.status == MOO_NUMBER_OK)
            CHECK_EQ(out, c.raw);
        else
            CHECK_EQ(out, 0x5A5A5A5A);
    }
}

// A binary32 decodes exactly as its widening to binary64 does (moo.h). The oracle widens with the host's own float to
// double conversion, which is exact, so it is independent of the integer decoder under test: every exponent, its edge
// mantissas, and seeded patterns.
TEST_CASE("BoundaryBitsFloatEqualsWidenedDouble")
{
    auto check = [](uint32_t bits)
    {
        float f;
        memcpy(&f, &bits, sizeof(f));
        double d = double(f);
        int64_t viaFloat = 0, viaDouble = 0;
        int sf = moo_fromfloatbits(bits, &viaFloat);
        int sd = moo_fromdoublebits(hostDoubleBits(d), &viaDouble);
        if (sf != sd || (sf == MOO_NUMBER_OK && viaFloat != viaDouble))
        {
            INFO(bits);
            CHECK_EQ(sf, sd);
            CHECK_EQ(viaFloat, viaDouble);
            return false;
        }
        return true;
    };

    int failures = 0;
    const uint32_t mantissas[] = {0, 1, 2, 0x3FFFFF, 0x400000, 0x400001, 0x7FFFFE, 0x7FFFFF, 0x2AAAAA, 0x555555};
    for (uint32_t sign = 0; sign < 2; ++sign)
        for (uint32_t exponent = 0; exponent < 256; ++exponent)
            for (uint32_t m : mantissas)
                failures += !check(sign << 31 | exponent << 23 | m);

    uint64_t state = 0x9E3779B97F4A7C15ull;
    for (int i = 0; i < (1 << 20) && failures < 10; ++i)
    {
        state = state * 6364136223846793005ull + 1442695040888963407ull;
        failures += !check(uint32_t(state >> 32));
    }
    CHECK_EQ(failures, 0);
}

// Out and back in: a raw value whose magnitude fits the format's significand is exact both ways.
TEST_CASE("BoundaryBitsRoundTrip")
{
    uint64_t state = 0x2545F4914F6CDD1Dull;
    for (int i = 0; i < (1 << 16); ++i)
    {
        state = state * 6364136223846793005ull + 1442695040888963407ull;
        int64_t raw53 = int64_t(state >> 11) - (int64_t(1) << 52); // |raw| < 2^53: exact in binary64
        int64_t raw24 = int64_t(state >> 40) - (int64_t(1) << 23); // |raw| < 2^24: exact in binary32

        int64_t back = 0;
        REQUIRE_EQ(moo_fromdoublebits(moo_todoublebits(raw53), &back), MOO_NUMBER_OK);
        REQUIRE_EQ(back, raw53);
        REQUIRE_EQ(moo_fromfloatbits(moo_tofloatbits(raw24), &back), MOO_NUMBER_OK);
        REQUIRE_EQ(back, raw24);
    }

    // the ends of the domain round out to +-2^47 as doubles, which is outside the domain, so they come back as
    // MOO_NUMBER_OUT_OF_RANGE (the host decides; hostFromDoubleValue saturates)
    int64_t back = 0;
    CHECK_EQ(moo_fromdoublebits(moo_todoublebits(MOO_NUMBER_MAX), &back), MOO_NUMBER_OUT_OF_RANGE); // rounds up to 2^47
    CHECK_EQ(moo_fromdoublebits(moo_todoublebits(MOO_NUMBER_MIN), &back), MOO_NUMBER_OUT_OF_RANGE);
}

// The same bits on every platform: the status and raw value of a fixed, seeded stream of patterns hash to one constant.
// moo's CI runs it on Linux (gcc and clang), macOS arm64, Windows (MSVC) and wasm32; the nightly adds clang-cl.
TEST_CASE("BoundaryBitsDeterminismHash")
{
    uint64_t hash = 0xCBF29CE484222325ull;
    auto mix = [&hash](uint64_t v)
    {
        for (int i = 0; i < 8; ++i)
        {
            hash ^= (v >> (8 * i)) & 0xFF;
            hash *= 0x100000001B3ull;
        }
    };

    uint64_t state = 0xD1B54A32D192ED03ull;
    for (int i = 0; i < (1 << 16); ++i)
    {
        state = state * 6364136223846793005ull + 1442695040888963407ull;
        // bias the exponent into the interesting band, [2^-20, 2^50], half the time
        uint64_t bits = state;
        if (state & 1)
            bits = (bits & 0x800FFFFFFFFFFFFFull) | (uint64_t(1003 + (state >> 20) % 71) << 52);
        int64_t out = 0;
        int status = moo_fromdoublebits(bits, &out);
        mix(uint64_t(status));
        mix(status == MOO_NUMBER_OK ? uint64_t(out) : 0);

        uint32_t fbits = uint32_t(state >> 32);
        if (state & 2)
            fbits = (fbits & 0x807FFFFFu) | (uint32_t(107 + (state >> 40) % 71) << 23);
        status = moo_fromfloatbits(fbits, &out);
        mix(uint64_t(status));
        mix(status == MOO_NUMBER_OK ? uint64_t(out) : 0);

        int64_t raw = int64_t(state);
        if (raw == INT64_MIN)
            raw = MOO_NUMBER_MIN;
        mix(moo_todoublebits(raw));
        mix(moo_tofloatbits(raw));
    }

    MESSAGE("BoundaryBitsDeterminismHash: " << hash);
    CHECK_EQ(hash, kBoundaryBitsHash);
}

TEST_SUITE_END();
