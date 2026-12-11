// This file is part of moo, a fork of the Luau programming language; moo's changes are licensed under MIT License; see LICENSE-moo.txt for details
#pragma once

#include "Luau/TimeTrace.h"

namespace Luau
{
namespace TimeTrace
{
// moo: the analyzer's time limits (FrontendOptions::moduleTimeLimitSec and the rest) are double seconds. moo's Common,
// built into every host of the VM, keeps its clock in integer nanoseconds (getClockNanoseconds) and has no floating
// point, so the analyzer, a tool outside the runtime, converts here.
inline double getClock()
{
    return double(getClockNanoseconds()) * 1e-9;
}
} // namespace TimeTrace
} // namespace Luau
