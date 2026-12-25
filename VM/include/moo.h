// This file is part of moo, a fork of the Luau programming language; moo's changes are licensed under MIT License; see LICENSE-moo.txt for details
#pragma once

#include "lua.h"

// moo's additions to the C API: host inputs that replace Luau's machine-dependent behaviour (docs/DETERMINISM.md),
// and the boundary between host floating point and moo's number.

// moo's release version (CHANGELOG.md). Luau's _VERSION global stays "Luau"; this is the version of moo itself,
// which `moo --version` prints with the Luau release it is forked from.
#define MOO_VERSION_MAJOR 1
#define MOO_VERSION_MINOR 4
#define MOO_VERSION_PATCH 0
#define MOO_VERSION "1.4.0"
#define MOO_LUAU_VERSION "0.741"

// The seed math.random starts from when no seed is given (docs/DETERMINISM.md, 10).
#define MOO_DEFAULT_RANDOM_SEED 0

// Sets the math.random seed for the whole VM (every thread of L's global state) and reseeds
// the generator now. luaL_openlibs and luaopen_math seed from the last value set here, so
// the call may come before or after the libraries are opened. math.randomseed in a script
// still reseeds the generator.
LUA_API void moo_setrandomseed(lua_State* L, uint64_t seed);

// The creation number of the collectable value at idx (a table, function, userdata, thread,
// buffer, string, ...): the per-VM sequence number it was given when it was allocated. The main
// thread is 0. Non-collectable values (nil, boolean, number, light userdata) give 0.
// tostring prints it as "table: #123".
LUA_API uint64_t moo_objectseq(lua_State* L, int idx);

// A digest of the VM's whole state, for a host that records a run and checks its replay, or compares two VMs
// (docs/DESIGN.md, "State digest"). Call with the script thread, while no Lua is running. It reads the state without
// allocating, collecting, changing the stack or calling Lua, in time linear in the VM's storage.
typedef enum moo_StateDigestStatus
{
    MOO_STATE_DIGEST_COMPLETE = 0,
    MOO_STATE_DIGEST_PARTIAL = 1,
    MOO_STATE_DIGEST_INVALID = 2,
} moo_StateDigestStatus;

// Scheme 1 writes the digest and returns PARTIAL: it leaves out which C functions are installed and what they hold,
// which keys were deleted from a table, the allocator's layout and some of the VM's own metadata.
// INVALID (a null argument, or called while Lua runs) leaves *digest untouched.
LUA_API moo_StateDigestStatus moo_statedigest(lua_State* thread, uint64_t* digest);

// As moo_statedigest, and also covers the deleted keys that are objects, by creation sequence, before and after they
// are swept: next() can still tell them apart. The two digests of one state differ in general; keep to one.
LUA_API moo_StateDigestStatus moo_statedigest_deletedkeys(lua_State* thread, uint64_t* digest);

// The boundary between host floating point and moo's number (docs/DESIGN.md, "Boundary"). A number
// is the raw signed 64-bit Q48.16 value (fixed's fixed_t); its domain is [-INT64_MAX, INT64_MAX].
#define MOO_NUMBER_OK 0
#define MOO_NUMBER_NAN 1          // the input is a NaN
#define MOO_NUMBER_INFINITE 2     // the input is an infinity
#define MOO_NUMBER_OUT_OF_RANGE 3 // the input rounds to a value outside the domain

// The host hands over and takes back IEEE-754 bit patterns, never a C float or double: moo has no
// floating point type or instruction anywhere in its VM, compiler or C API. A host that holds a double
// copies its bits (memcpy) into a uint64_t, and a float into a uint32_t.
//
// Decodes the IEEE-754 binary64 (or binary32) bit pattern in integer arithmetic and rounds once to the
// nearest Q48.16 value, ties to even. Negative zero gives 0; subnormals and anything below half a unit
// give 0. Writes *out only when it returns MOO_NUMBER_OK. A binary32 decodes exactly as its widening to
// binary64 would.
LUA_API int moo_fromdoublebits(uint64_t bits, int64_t* out);
LUA_API int moo_fromfloatbits(uint32_t bits, int64_t* out);

// The binary64 bit pattern nearest to the number, ties to even: exact for magnitudes below 2^37.
LUA_API uint64_t moo_todoublebits(int64_t n);

// The binary32 bit pattern nearest to the number, ties to even (docs/DESIGN.md, "Boundary"). Every
// number is finite in binary32, so there is no overflow case. buffer.writef32 and string.pack("f")
// encode by the same rule.
LUA_API uint32_t moo_tofloatbits(int64_t n);
